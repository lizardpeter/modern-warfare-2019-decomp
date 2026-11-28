# Materials (type 0x0B)

Measured on `techsets_mp_cave` (2,144 materials, 2,132 with textures); read by `tools/assets/material.py`.
Status: texture table and slot meanings (from image names) decoded; techsets, techniques and shaders decoded, with
the binding of material textures to shader registers (below; `tools/assets/techset.py`); constants located, their
ids not yet named.

**Where the full materials are.** In map zones (`mp_t_gun_course`) every one of the 1,654 materials is a reference
(name starting with `,`, the rest of the header zero). The full materials of a map are in its `techsets_<map>` zone,
whose images are in turn references by name (`,name`, usage 0, no streams): the image headers with their stream keys
are in the map zone. So a material's texture is found by **name**: material → slot → image name → the image header
of that name → its streams (docs/assets/images.md). `techsets_mp_t_gun_course` is in archive data.065, not uploaded
yet.

## Header (0x78 bytes; loader 142E84320)

| Off | Size | Field | Source |
|---|---|---|---|
| +0x00 | ptr | name | XString |
| +0x1C | u8 | **texture count** | 142E84320 (count of +0x48) |
| +0x1D | u8 | **constant count** | measured: +0x50 holds this many 0x14-byte entries |
| +0x40 | asset | techset | layouts |
| +0x48 | ptr | **textures**, 0x10 each: u8 slot at +0x00, image at +0x08 | layouts; measured |
| +0x50 | ptr | **constants**, 0x14 each: u32 id, 4 × f32 | layouts (0x14 elements); measured: 53 distinct ids |
| +0x58 | asset | decalvolumematerial | layouts |

## Texture slots (measured from the names of the images in each slot)

| Slot | Meaning | Names seen (count) |
|---|---|---|
| 0x00–0x06 | colour, layers 0–6 | `_c` (1,804 in layer 0) |
| 0x09–0x0F | normal, layers 0–6 | `_n` (2,035), `identitynormal` |
| 0x12–0x14 | emissive | `_e` |
| 0x1B–0x21 | a per-layer map whose default is white | `white` (974 in layer 1), `_c`, `$white`, `_sdf` |
| 0x2D | thermal | `thermalmap` |
| 0x3B–0x41 | a per-layer map whose default is black | `$black` (2,037 in layer 0) |
| 0x5F–0x65 | displacement / height, layers 0–6 | `_d`, `_h` |
| 0x7E, 0x80 | `_m`, `_r`, `sheen` | *unverified* |

Image names combine channels: `x_c&x_s~<hash>` is one texture made from a colour map and another map (`&`), with a
hash suffix (`~`).

Layers 5 and 6 are rare: measured on `techsets_mp_aniyah` (5,358 materials), slot 0 is used 5,289 times, slot 4
275, slot 5 14 and slot 6 4, with the same counts in the normal, white-default and height ranges.

## Constants

Measured on `techsets_mp_aniyah`: the constant ids come in per-layer runs of seven, like the texture slots: 0–6,
9–15 and 54–60 (each run used as often as the matching layer), plus single ids (18, 36, 45–49, 72, 79–82, 91–135).
The 16 bytes are **not plain floats**: most are packed integers and half floats, e.g. id 0 is usually
`07000000 003c0080 003c003c 00000000` (u32 7, then halves −0, 1.0, 1.0, 1.0) and id 72
`00004040 01000000 4e36d93f 4e36d93f` (f32 3.0, u32 1, f32 1.697 twice). Read them as raw bytes; their fields are
not named yet (they need the pixel shaders read). A technique binds each constant by id (argument kind 9 below).

## Techsets (type 18; loader 142E85510)

0x40 bytes: +0x00 name; +0x18 four u64, a 256-bit mask of the technique slots present; +0x38 an array with one
technique pointer per set bit, in slot order. Measured on `techsets_mp_aniyah`: 1,076 techsets, 4,616 techniques.
The slot's meaning comes from the technique names (which end in a hash):

| Slot | Technique | Slot | Technique |
|---|---|---|---|
| 0 | DEPTH_PREPASS | 27 / 28 | BUILD_SHADOWMAP_DEPTH (/ _BACK_FACE) |
| 3 / 6 | DEPTH_PREPASS_VELRGD / _VELSKN (motion vectors, rigid / skinned) | 29 | BUILD_TRANS_SHADOWMAP |
| 9–15 | DEPTH_PREPASS_STENCIL (+ VELRGD, VELSKN) | 30 | EMISSIVE |
| 18–24 | DEPTH_PREPASS_OBJECTID (+ VELRGD, VELSKN) | **34** | **LIT_FORWARDPLUS_BITMASK**, the main colour pass (1,015 techsets) |
| 35 / 36 | LIT_FORWARDPLUS_BITMASK_VRS_1X1 / _2X2 | 39–73 | SUBDIV_* (the same passes for subdivision surfaces) |
| 78–112 | SUBDIV_PATCH_* | 117–151 | WORLDTESS_* (tessellated world) |

## Techniques (0xB0 bytes; loader 142E85150)

| Off | Field | Source |
|---|---|---|
| +0x00 | name | XString |
| +0x20 | 0x10-byte entries, count u8 +0x0E × u8 +0x7B | 142E85150 |
| +0x50, +0x58, +0x60, +0x68 | vertex, hull, domain, pixel shader | Load_Vertexshader 142E85920 … Load_PixelshaderPtr 142E85030 |
| +0x70..+0x73 | four u8 counts; their sum is the argument count | 142E85150 |
| +0x80 | 5-byte entries, count u8 +0x7B | 142E85150 |
| +0xA8 | **arguments**, 6 bytes each: u8 kind, u8 stage, u8 register, u8, u16 source | 142E85150; measured |

Arguments measured over the 1,003 lit techniques used by Aniyah's materials (967 with bytecode in the zone), counted
once per material that uses them:

- **Kind 5 is a material texture**: the source is the material's texture slot and the register is the shader's
  texture register `t#`. All 5,206 materials using these techniques have every kind-5 source among their own
  slots, and all 55,558 pixel-stage bindings are `t` registers the pixel shader declares (all 222
  vertex-stage ones are declared by the vertex shader).
- **Stage** (byte 1): 1 vertex, 2 pixel (from the check above); 3 also occurs (6,176 times, kinds 0, 3 and 8),
  *unverified*.
- **Kind 9 is a material constant**: the source is one of the material's constant ids (all 51,343 bindings), and
  the number of kind-9 arguments equals the material's constant count (+0x1D) in 5,197 of 5,206 materials. The
  register is most likely the constant's float4 index in the material constant buffer: 964 of 1,015 lit
  techniques use exactly 0..n−1, the rest leave gaps (*unverified*).
- **Kind 8 is the material constant buffer**: register 7, source 0, in every lit technique (the pixel shaders
  declare `cb7`).
- **Kinds 1 and 3 are code textures** (textures the engine supplies, such as shadow and lighting buffers): every
  destination is a texture register the shader declares, and no source is a material slot. They use two separate
  id spaces (kind 1 mostly 0x50, kind 3 0x1B–0x2D); the ids are not named yet.
- **Kind 0** is likely a code constant (*unverified*): its registers match no single register type.

## Shaders (vertex, hull, domain, pixel; 0x28 bytes, e.g. Load_Pixelshader 142E84F40)

+0x00 name (a hash), +0x08 source file (`lit.hlsl`, `prepass.hlsl`, `effect.hlsl`, `lib\sky.hlsl`), +0x18 bytecode,
+0x20 u32 size (142E82F30; the renderer creates the shader object from it, stand-in 1467247D0). The bytecode is
**DXBC** (shader model 5) with only ISGN, OSGN and SHEX chunks, no reflection, so register names come from the
technique arguments, not the shader. As with materials, a name starting with `,` is a reference to a shader in
another zone: on Aniyah 4,520 shaders carry bytecode and 5,378 are references.

## For Forge

A material is drawn with its techset's slot 34 technique. Its kind-5 arguments say which material texture goes in
which pixel shader register, which is enough to rebuild the material for Forge's own shaders (colour from slot 0,
normal from 9, layers from 1–6 / 10–15). Material constants (kind 9) map each constant id to a slot in cb7. Running the original
DXBC would also need the code textures and constants (kinds 0, 1, 3) named, and the constant ids' meanings.
