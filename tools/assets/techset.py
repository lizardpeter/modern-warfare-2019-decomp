#!/usr/bin/env python3
"""Read techsets (type 18), their techniques and shaders. Rules: docs/assets/materials.md.

A material's techset (+0x40) names, per render pass, the technique to draw it with. A technique holds one shader per
stage (DXBC bytecode) and the list of arguments that bind material textures, code textures, samplers and constants
to shader registers.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass, field

# technique slot -> name, measured from the technique names in techsets_mp_aniyah.ff (the names carry a hash
# suffix). The slot is the bit index in the techset's 256-bit mask.
SLOTS = {0: "DEPTH_PREPASS", 3: "DEPTH_PREPASS_VELRGD", 6: "DEPTH_PREPASS_VELSKN", 9: "DEPTH_PREPASS_STENCIL",
         12: "DEPTH_PREPASS_STENCIL_VELRGD", 15: "DEPTH_PREPASS_STENCIL_VELSKN", 18: "DEPTH_PREPASS_OBJECTID",
         21: "DEPTH_PREPASS_OBJECTID_VELRGD", 24: "DEPTH_PREPASS_OBJECTID_VELSKN", 27: "BUILD_SHADOWMAP_DEPTH",
         28: "BUILD_SHADOWMAP_DEPTH_BACK_FACE", 29: "BUILD_TRANS_SHADOWMAP", 30: "EMISSIVE",
         34: "LIT_FORWARDPLUS_BITMASK", 35: "LIT_FORWARDPLUS_BITMASK_VRS_1X1", 36: "LIT_FORWARDPLUS_BITMASK_VRS_2X2",
         39: "SUBDIV_DEPTH_PREPASS", 66: "SUBDIV_BUILD_SHADOWMAP_DEPTH", 73: "SUBDIV_LIT_FORWARDPLUS_BITMASK",
         78: "SUBDIV_PATCH_DEPTH_PREPASS", 105: "SUBDIV_PATCH_BUILD_SHADOWMAP_DEPTH",
         112: "SUBDIV_PATCH_LIT_FORWARDPLUS_BITMASK", 117: "WORLDTESS_DEPTH_PREPASS",
         144: "WORLDTESS_BUILD_SHADOWMAP_DEPTH", 145: "WORLDTESS_BUILD_SHADOWMAP_DEPTH_BACK_FACE",
         151: "WORLDTESS_LIT_FORWARDPLUS_BITMASK"}
LIT = 34

# argument kind (byte 0) -> meaning, measured over the lit techniques of techsets_mp_aniyah.ff:
# 5: source = material texture slot, register = t# the shader declares (all bindings).
# 9: source = a material constant id (all 51,343 bindings name one of the material's own constants; the count of
#    kind-9 arguments equals the material's constant count in 5,197 of 5,206 materials); register = its float4
#    index in the material constant buffer (*unverified*).
# 8: the material constant buffer itself, register cb7 in every lit technique.
# 1, 3: code textures (register is always a declared t#); two id spaces, ids not named.
# 0: code constants (*unverified*).
ARG_KINDS = {0: "code constant", 1: "code texture", 3: "code texture", 5: "material texture",
             8: "material constant buffer", 9: "material constant"}
STAGES = {1: "vertex", 2: "pixel"}      # byte 1; 3 also occurs, *unverified*


@dataclass
class Shader:
    name: str            # hash
    source: str          # e.g. "lit.hlsl"
    bytecode: bytes      # DXBC; empty when not in this zone


@dataclass
class Argument:
    kind: int            # ARG_KINDS
    stage: int           # STAGES
    register: int        # destination register (t# for a texture)
    source: int          # material texture slot for kind 5


@dataclass
class Technique:
    name: str
    shaders: dict = field(default_factory=dict)      # stage name -> Shader
    arguments: list = field(default_factory=list)    # [Argument]


@dataclass
class Techset:
    name: str
    techniques: dict     # slot -> Technique


def _string(read, p: int) -> str:
    b = read(p, 256)
    return b[:b.find(b"\0")].decode("latin1")


def read_shader(read, a: int) -> Shader:
    """Shader header 0x28 bytes (Load_Pixelshader 142E84F40 and its siblings): +0x00 name, +0x08 source file,
    +0x18 bytecode pointer, +0x20 u32 size (142E82F30)."""
    h = read(a, 0x28)
    q = lambda o: struct.unpack_from("<Q", h, o)[0]
    p, n = q(0x18), struct.unpack_from("<I", h, 0x20)[0]
    return Shader(_string(read, q(0)), _string(read, q(8)) if q(8) else "", read(p, n) if p and n else b"")


def read_technique(read, a: int) -> Technique:
    """Technique 0xB0 bytes (142E85150): +0x00 name, +0x50/+0x58/+0x60/+0x68 vertex/hull/domain/pixel shader,
    +0x70..+0x73 four u8 counts whose sum is the number of 6-byte arguments at +0xA8
    `{u8 kind, u8 stage, u8 register, u8, u16 source}`."""
    h = read(a, 0xB0)
    q = lambda o: struct.unpack_from("<Q", h, o)[0]
    t = Technique(_string(read, q(0)))
    for stage, o in (("vertex", 0x50), ("hull", 0x58), ("domain", 0x60), ("pixel", 0x68)):
        if q(o):
            t.shaders[stage] = read_shader(read, q(o))
    n = sum(h[0x70:0x74])
    if n and q(0xA8):
        b = read(q(0xA8), 6 * n)
        t.arguments = [Argument(b[6 * i], b[6 * i + 1], b[6 * i + 2], struct.unpack_from("<H", b, 6 * i + 4)[0])
                       for i in range(n)]
    return t


def read_techset(read, a: int) -> Techset:
    """Techset 0x40 bytes (Load_Techset 142E85510): +0x00 name, +0x18 4 x u64 mask of present technique slots,
    +0x38 array of one technique pointer per set bit, in slot order."""
    h = read(a, 0x40)
    mask = struct.unpack_from("<4Q", h, 0x18)
    arr = struct.unpack_from("<Q", h, 0x38)[0]
    techniques, i = {}, 0
    for slot in range(256):
        if mask[slot >> 6] >> (slot & 63) & 1:
            p = struct.unpack("<Q", read(arr + 8 * i, 8))[0]
            i += 1
            if p:
                techniques[slot] = read_technique(read, p)
    return Techset(_string(read, struct.unpack_from("<Q", h, 0)[0]), techniques)


def dxbc_chunks(b: bytes) -> dict:
    """The chunks of a DXBC container by fourcc (the shaders here carry ISGN, OSGN and SHEX; no reflection)."""
    n = struct.unpack_from("<I", b, 0x1C)[0]
    out = {}
    for o in struct.unpack_from(f"<{n}I", b, 0x20):
        out[b[o:o + 4].decode()] = b[o + 8:o + 8 + struct.unpack_from("<I", b, o + 4)[0]]
    return out
