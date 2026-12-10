#!/usr/bin/env python3
"""Posing an IW8 model: the local pose, and the composition into model space as TU67 does it.

The rules and their evidence are in docs/assets/animations.md (section 5). A DObjAnimMat is
[quat x, y, z, w, trans x, y, z, transWeight] in float32.

- base_pose(model): DObjCalcBaseAnim (1440A7CE0) for one model, every part bit set.
- normalize_rot_trans(mats): XAnimNormalizeRotTrans (144106640), with an exact 1/sqrt where the game uses rsqrtss
  (an approximation whose low bits depend on the CPU), so equal to the game's only to that precision.
- calc_root_bones(model, mats, min_bone): CalcSkelRootBonesNoParentOrDuplicate (Xbox 1418C7DE0; inlined in TU67's
  callers, so not checked on its own): the same exact normalisation as below, transWeight 2, translation as it is.
- calc_non_root_bones(model, mats, ...): CalcSkelNonRootBones (1440A6AC0) for one model, in TU67's float32 operation
  order; checked bit for bit against the game's function in the emulator (tests/assets/skin_check.py).
"""
import struct
from dataclasses import dataclass

import numpy as np

F32 = np.float32
QUAT_SCALE = F32(3.051851e-05)
ONE, TWO = F32(1.0), F32(2.0)


@dataclass
class Model:
    num_bones: int
    num_roots: int
    scale: np.float32
    no_scale_bits: bytes            # +0x58, 8 x u32 (bit 0x80000000 >> (bone & 31) of word bone >> 5)
    parent_list: bytes              # +0xA0, a byte per non-root bone: distance back to its parent
    quats: np.ndarray               # +0xA8, non-root bones x 4 s16
    trans: np.ndarray               # +0xB0, non-root bones x 3 f32


def read_model(read, header):
    """The xmodel fields posing reads, from a loaded zone (`read(address, n)`)."""
    h = read(header, 0xB8)
    nb, nr = h[0x14], h[0x15]
    n = nb - nr
    q = lambda o: struct.unpack_from("<Q", h, o)[0]
    get = lambda p, k: read(p, k) if p and k else b""
    return Model(nb, nr, F32(struct.unpack_from("<f", h, 0x24)[0]), h[0x58:0x78], get(q(0xA0), n),
                 np.frombuffer(get(q(0xA8), 8 * n), dtype="<i2").reshape(-1, 4),
                 np.frombuffer(get(q(0xB0), 12 * n), dtype="<f4").reshape(-1, 3))


def bit(bits, i):
    return (struct.unpack_from("<I", bits, 4 * (i >> 5))[0] >> (31 - (i & 31))) & 1


def base_pose(model):
    """Roots [0, 0, 0, 1, 0, 0, 0] (transWeight untouched, 0 here); other bones their packed rotation x 1/32767."""
    m = np.zeros((model.num_bones, 8), F32)
    m[: model.num_roots, 3] = ONE
    m[model.num_roots:, :4] = model.quats.astype(F32) * QUAT_SCALE
    return m


def normalize_rot_trans(mats, weight=ONE):
    """Rotation x (1/sqrt(|q|^2) x weight), |q|^2 as (w^2 + z^2) + (x^2 + y^2); translation x weight / transWeight,
    transWeight = weight; each skipped at 0. The game's 1/sqrt is rsqrtss (see the module notes)."""
    for m in mats:
        d = (m[3] * m[3] + m[2] * m[2]) + (m[0] * m[0] + m[1] * m[1])
        if d != 0:
            m[:4] = m[:4] * (F32(1.0 / np.sqrt(np.float64(d))) * weight)
        if m[7] != 0:
            s = weight / m[7]
            m[4:7] = s * m[4:7]
            m[7] = weight
    return mats


def _mul(p, l):
    """parent x local, as 1440A6AC0 orders it."""
    px, py, pz, pw = p[0], p[1], p[2], p[3]
    lx, ly, lz, lw = l[0], l[1], l[2], l[3]
    x = (lx * pw + px * lw + lz * py) - ly * pz
    y = (ly * pw - lz * px) + py * lw + pz * lx
    z = ((lz * pw + ly * px) - py * lx) + pz * lw
    w = ((pw * lw - lx * px) - ly * py) - pz * lz
    return x, y, z, w


def _normalize(c):
    sq = c[:4] * c[:4]
    d = (sq[0] + sq[1]) + (sq[2] + sq[3])
    c[:4] = c[:4] / np.sqrt(d)
    c[7] = TWO


def calc_root_bones(model, mats, min_bone):
    """Roots of a model without a parent DObj (min_bone is its first bone)."""
    for b in range(min_bone, min_bone + model.num_roots):
        _normalize(mats[b])
    return mats


def calc_non_root_bones(model, mats, min_bone, calc_bits, world_bits=None):
    """CalcSkelNonRootBones (1440A6AC0) for the model whose first non-root bone is mats[min_bone]: in bone order,
    for each bone whose calc bit is set, rotation = parent x local (left as it is where its worldCtrl bit is set),
    normalised exactly ((x^2 + y^2) + (z^2 + w^2), sqrt, divide), transWeight 2; translation = scale x offset + base
    translation (scale 1 where the model's noScale bit is set), carried into the parent's space. `calc_bits` and
    `world_bits` are part-bit arrays (bytes of u32 words). The control path (controlPartBits) is not covered."""
    n = model.num_bones - model.num_roots
    for k in range(n):
        b = min_bone + k
        if not bit(calc_bits, b):
            continue
        p = mats[b - model.parent_list[k]]
        c = mats[b]
        if not (world_bits and bit(world_bits, b)):
            c[0], c[1], c[2], c[3] = _mul(p, c)
        _normalize(c)
        s = ONE if bit(model.no_scale_bits, b) else model.scale
        tx = s * c[4] + model.trans[k, 0]
        ty = s * c[5] + model.trans[k, 1]
        tz = s * c[6] + model.trans[k, 2]
        px, py, pz, pw, tw = p[0], p[1], p[2], p[3], p[7]
        a = py * tw                     # fVar29
        bq = px * tw                    # fVar24
        e = pz * tw * pw                # fVar21
        f = bq * px                     # fVar23
        g = pz * tw * pz                # fVar16
        # paired as the machine code adds them (1440A6FD6..1440A7151), not left to right
        c[4] = ((ONE - (g + a * py)) * tx + (py * bq - e) * ty) + ((a * pw + pz * bq) * tz + p[4])
        c[5] = ((ONE - (g + f)) * ty + (e + py * bq) * tx) + ((pz * a - bq * pw) * tz + p[5])
        c[6] = ((pz * a + bq * pw) * ty + (pz * bq - a * pw) * tx) + ((ONE - (a * py + f)) * tz + p[6])
    return mats
