# Animations (xanim, asset type 7)

What TU67 loads for an animation (XAnimParts). Every rule names the function it comes from or says "measured on
<file>"; anything else is marked *unverified*. Field names are ours; where one is a guess from the earlier games'
layout (ghosts-decomp docs/assets/animations.md, IW6 PDB) it says so.

Status: **decoded and checked bit for bit against the game.** `tools/assets/xanim.py` reads an animation and
evaluates it (bones and root motion) exactly as TU67's own evaluators do; `tests/assets/xanim_check.py` calls the
game's functions in the emulator on every animation of a zone at 7 times and compares the result byte for byte
(section 4), in all three of the dispatcher's modes. Not done: the streamed (`.xpak`) case.

## 1. How it is loaded

`Load_XAnimPartsPtr` 142E544F0 (asset header pointer rules: docs/assets/zones.md 8), then `Load_XAnimParts`
142E53F80, then the wrapper 14311AE60 (`DB_AddXAsset(7, …)`). The header is 0xA8 bytes; everything it points to is
read in block 5, in this order:

| Off | Field | How it is read (142E53F80) |
|---|---|---|
| +0x00 | name | XString (142E45CC0) |
| +0x08 | bone names | −1/−2/offset; 4-aligned array of **script strings**, count = u8 +0x8A (142E46280) |
| +0x48 | notifies | any non-zero: 4-aligned, u8 +0x8B entries of 8 bytes (142E53DD0); each entry's first 4 bytes are a script string (142E46250); the other 4 are *unverified* (a time, by the earlier games) |
| +0x50 | second notify list | as +0x48, count u8 +0x8C |
| +0x58 | delta part | any non-zero: 8-aligned 0x18 bytes (142E53740): three pointers, each non-zero one 8-aligned and loaded by 142E53E70, 142E53840 and 142E538E0 (*not yet read*) |
| +0x10 | byte data | −1/−2/offset; bytes, count u32 +0x74 |
| +0x18 | short data | −1/−2/offset; 2-aligned u16, count u16 +0x78 |
| +0x20 | int data | −1/−2/offset; 4-aligned u32, count u16 +0x7A |
| +0x28 | random short data | −1/−2/offset; 2-aligned u16, count u32 +0x60 |
| +0x30 | random byte data | −1/−2/offset; bytes, count u32 +0x64 |
| +0x38 | random int data | −1/−2/offset; 4-aligned u32, count u16 +0x7C |
| +0x40 | frame indices | any non-zero: count u32 +0x68; **bytes when the frame count (u16 +0x7E) is below 0x100, else 2-aligned u16** |
| +0x98 | a second script-string list | any non-zero: 4-aligned, count u16 +0x90 |
| +0xA0 | u16 table | any non-zero: 2-aligned u16, count `(frames + 1) × u16 +0x90` |

The data names (byte/short/int, "random") follow the earlier games, whose XAnimParts had the same six arrays; that
they mean the same here is *unverified* until the evaluation code is read.

## 2. Other header fields (measured)

Names in `code font` are from the Xbox One symbol build's PDB (`XAnimParts`, 0xA0 bytes in 2020). 1.63 inserted a
second notify list at +0x50 (with its u8 count at +0x8C), so from the delta part on every field sits 8 bytes later
than in the PDB (the delta part at +0x58 is the PDB's `deltaPart` at +0x50, the counts at +0x60..+0x80 its
+0x58..+0x78), and after +0x8C 9 bytes later; +0x90 `blendShapeWeightCount`, +0x98 `blendShapeWeightNames`, +0xA0
`blendShapeWeights` (facial blend-shape curves, the "second script-string list" and "u16 table" of section 1).

Measured on the 25 animations of the patched `mp_t_gun_course` after the game's own load (tests/assets/zone_emu.py):

| Off | Size | Value |
|---|---|---|
| +0x6C | f32 | 30.0 in every one: **frame rate** (`framerate`) |
| +0x70 | f32 | `frequency`, `frame rate / (frames − 1)`: 0.789 for 38 frames (`veh8_common_hatchback_explode`), 1.0714 for 29, 1.7647 for 18 — the reciprocal of the duration in seconds |
| +0x7E | u16 | frame count (`numframes`; also decides the index width above) |
| +0x80 | u8 | **flags**: 1 loops (the time wraps, 1440EF0C0), 2 root motion with a 2D (yaw) rotation, 4 with a 3D rotation (1440E9950) |
| +0x81..+0x85 | 5 × u8 | **bones by rotation class** (section 3), summing to the bone count |
| +0x86..+0x89 | 4 × u8 | **bones by translation class**, also summing to the bone count |
| +0x8A | u8 | bone count (the length of the bone-name list); +0x81..+0x8A are the PDB's `boneCount[10]` |
| +0x8B | u8 | notify count (`notifyCount`; 1 on every animation measured) |
| +0x8C | u8 | count of the second notify list (+0x50): new in 1.63 |
| +0x8D | u8 | `assetType`: 6 on every animation with data, 2 on `veh8_common_preload` (values' meaning *unknown*); +0x8E `ikType`, +0x8F `fingerPoseType` |

`veh8_common_preload` is the exception: 0 frames, 0 bones, flags 2 (a 2D root motion) and a delta part (+0x58).

The time of an animation is normalised: `t = time / (frames / frame rate)` (1440EF0C0: `+0x7E / +0x6C` is the
length in seconds; with flag 1 the time is wrapped by fmod, otherwise anything past the end is t = 1).

## 3. Bone classes and their data

The format is the earlier games' (ghosts-decomp docs/assets/animations.md 3), with the counts at +0x81..+0x89. The
bone names list the bones in class order; rotation classes take bones in that order, translation classes name
their bone with a byte of the byte data.

| Count | Class | Data (read in this order through the arrays) |
|---|---|---|
| +0x81 | no rotation | identity: adds ±weight to w (negative when the accumulated w is negative) |
| +0x82 | 2D rotation, keyed | (z, w): u16 key count − 1 in the short data, the frame index table, 2 × s16 per key in the random short data |
| +0x83 | rotation, keyed | (x, y, z, w): as above, 4 × s16 per key |
| +0x84 | 2D rotation, one key | (z, w): 2 × s16 in the short data |
| +0x85 | rotation, one key | 4 × s16 in the short data |
| +0x86 | small translation, keyed | bone byte; key count − 1 (short data); frame index table; mins and size (6 × f32 in the int data); 3 × u8 per key in the random byte data |
| +0x87 | translation, keyed | as above, 3 × u16 per key in the random short data (after the rotation keys) |
| +0x88 | translation, one key | bone byte, 3 × f32 in the int data |
| +0x89 | no translation | bone byte (adds weight to the translation weight) |

Rotations are s16 / 32767 (constant 3.051851e-05); a translation is `key × size + mins` per axis and is an offset
added to the bone's base local translation. Frame index tables: under 256 frame intervals, bytes of the byte data
after the key count (translations: after the bone byte); from 256, u16 in the short data when a part has fewer than
0x40 keys, else a coarse table of every 256th entry (`((n − 1) >> 8) + 2` u16 in the short data) with the full table
in the index array (+0x40) — the same as the Store build of Ghosts.

## 4. Evaluation (checked against the game)

The dispatcher 144104C00 picks, for an ordinary animation, 1440FA240 (under 256 frame intervals) or 1440FEC20
(256 or more), or 1440F6600 at t = 1 or with no frames (the last key of every part). Modes 1 and 2 of the
dispatcher are other evaluators (section 4.1). Arguments: (parts, u16 bone map, t, weight, rotTransArray, ignore mask) — the map's high
bit selects mask bit 1 of the eighth word instead of the bone's own bit. Per bone the rotTransArray holds 0x20
bytes: quaternion (4 × f32), translation (3 × f32), translation weight.

For time t, `frame = intervals × t` in float32; a keyed part takes the key i whose table entry holds the frame
(`table[i] <= frame < table[i + 1]`) and interpolates `(k[i+1] − k[i]) × f + k[i]` with
`f = (frame − table[i]) / (table[i+1] − table[i])`. A rotation is then **flipped into the accumulator's hemisphere**
before the weighted add: if `(x·ax + y·ay) + (z·az + w·aw)` (float32, in that order) has its sign bit set, the
rotation is negated — so on a zeroed accumulator, where that sum is +0 or −0 depending on the operands' signs, a
rotation can be stored negated. This differs from Ghosts, which added without flipping. Then
`acc = q × weight + acc` per component; translations `acc = weight × value + acc` and the translation weight
`+= weight`.

Root motion (flags 2 or 4; 1440E9950, arguments (parts, weight, t, out)): the delta part's rotation keys are
interpolated as integers' difference (`(k1 − k0) × f + k0` in float32), then `out = key × weight / 32767 + out`
((z, w) only for 2D; a missing part is the identity (0, 32767)); `out[4] += weight`; the translation as the bones'
(`key × size + mins`), `out[5..7] = weight × value + out`. Layout of the delta part: tools/assets/xanim.py
`read_delta`.

### 4.1 Blend and additive modes (checked)

The dispatcher's fifth argument picks the mode; each has a last-key, a short and a long evaluator:

- **Mode 1, blend** (1440F4320 / 1440F7890 / 1440FBA80): every part moves the accumulator toward this animation's
  value, `acc = (value − acc) × weight + acc`, per component. Rotations take the sign of
  `(x·ax + y·ay) + (z·az + w·aw)` first; bones with no rotation blend toward the identity; translations blend
  `(x, y, z, 1)` (no translation: `(0, 0, 0, 1)`).
- **Mode 2, additive** (1440F57D0 / 1440F8F20 / 1440FD4B0): the key is put into the w ≥ 0 hemisphere, blended from
  the identity `s·weight·key + (1 − weight)·identity`, normalised, and **multiplied onto** the accumulator,
  `acc = acc ⊗ n` (an accumulator component that is exactly 0 counts as the identity's). Bones with no rotation are
  untouched; translations add as in mode 0.

These evaluators read math constants (the vector 1.0 at 159B81B10, the sign mask at 159B82100) that C++ static
initializers store at startup; the emulator runs those initializers first (`ZoneEmu.run_constant_initializers`:
every entry of the CRT table 1475DB5E0 whose code only stores constants), or the constants read as 0.

**Checked** (tests/assets/xanim_check.py, every animation at t = 0, 0.1, 0.25, 0.5, 0.731, 0.999 and 1, bit for
bit): `mp_wa_iw8_ar_akilo47_animpackage_tr` (205 animations, 1,435 evaluations) and `mp_wa_iw8_ar_mike4_animpackage_tr`
(167, 1,169) — together every class, 4 animations of 256+ intervals and 2 with split index tables;
`mp_ea_s4_execution_leprechaun_01_tr` and `mp_wa_iw8_fists_mp_ls_package_tr` (301 evaluations and 91 root-motion
evaluations: 2D rotations keyed and single, keyed and single translations). Modes 1 and 2 are checked on every
animation of the same zones at the same times, weight 0.75, on top of the animation's own pose at t = 0.4: 8,715
evaluations in all three modes, all equal. 3D root rotations and small
(byte) root translations did not occur in these zones and are unchecked.

## 5. Posing a model (TU67; model space checked against the game)

The game poses a model in three steps, as Ghosts does, with two IW8 differences in how rotations are normalised.
Function names are the Xbox One PDB's (XB1_game_test, xanim/dobj_skel.cpp and xanim/xanim_calc.cpp); TU67 addresses
are found from them (matcher pairs and callers) and confirmed by reading the code. DObjAnimMat is 0x20 bytes:
quaternion x, y, z, w, translation x, y, z, transWeight.

1. **Local pose.** DObjCalcBaseAnim (TU67 1440A7CE0) fills the array per model of the DObj (count +0x0F, models
   +0xF0): root bones (model +0x15) get the identity `[0, 0, 0, 1, 0, 0, 0]`, the others their packed base rotation
   (model +0xA8, 4 × s16) × 3.051851e-05 where their part bit is set, translation 0; transWeight is not written.
   The animations are added on top (section 4, through XAnimCalc 144104360), and each bone is then normalised by
   XAnimNormalizeRotTrans (TU67 144106640): `q × (rsqrtss(|q|²) × weight)` with |q|² summed as (w² + z²) + (x² + y²),
   skipped when |q|² = 0; translation × (weight / transWeight) and transWeight = weight, skipped when transWeight = 0.
   **`rsqrtss` is the CPU's approximate inverse square root (relative error up to 1.5 × 2⁻¹², and its low bits
   differ between Intel and AMD) with no Newton step**, so the game's local rotations are not exactly unit and no
   reimplementation reproduces them bit for bit; Ghosts used the 0x5F3759DF approximation with a Newton step, which
   is deterministic. The per-bone accumulate that blends a normalised child into its parent with a hemisphere flip
   (XAnimAccumulateBuffer) is 144100A60; both are called from 144103530.
2. **Model space** (checked). DObjCalcSkelNoAnim (1440A8890) and DObjCalcBaseSkel (1440A7F20) call
   CalcSkelNonRootBones (1440A6AC0), CalcSkelRootBonesWithParent (1440A72C0, roots attached to a parent DObj's
   bone), CalcSkelDuplicateBones (1440A6640, bones taken from another model of the same DObj) and probably
   CalcSkelClientBones (1440A68E0); the no-parent root step (CalcSkelRootBonesNoParentOrDuplicate on Xbox) is
   inlined in those two and out of line (1440A71F0) in DObjCalcSkel. CalcSkelNonRootBones(model, skel, minBoneIndex, calcPartBits, controlPartBits, worldControlPartBits)
   takes the model's first non-root bone as minBoneIndex and walks the set calc bits (most significant first, bit
   `0x80000000 >> (bone & 31)` of word `bone >> 5`, cleared as it goes) of bones minBoneIndex to minBoneIndex +
   numBones − numRootBones; k = bone − minBoneIndex indexes the parent list (+0xA0, distance back) and the base
   translations (+0xB0). For each bone:
   - rotation = parent × local, in this order: x = (lx·pw + px·lw + lz·py) − ly·pz, y = (ly·pw − lz·px) + py·lw +
     pz·lx, z = ((lz·pw + ly·px) − py·lx) + pz·lw, w = ((pw·lw − lx·px) − ly·py) − pz·lz. Left as it is where the
     bone's worldControl bit is set; composed through the DObj's first matrix where its control bit is set (IK and
     procedural bones; not covered).
   - **normalised exactly**: divided by sqrt((x² + y²) + (z² + w²)) (two `haddps`, `sqrtps`, `divps`), and
     transWeight = 2 (Ghosts: 2 / |q|², unnormalised).
   - translation t = s × offset + base, s = 1 where the bone's bit in noScalePartBits (+0x58) is set, else the
     model's scale (+0x24); then carried into the parent's space with a = py·tw, b = px·tw, e = pz·tw·pw, f = b·px,
     g = pz·tw·pz (tw the parent's transWeight), each component the sum of two pairs:
     x = ((1 − (g + a·py))·tx + (py·b − e)·ty) + ((a·pw + pz·b)·tz + ptx),
     y = ((1 − (g + f))·ty + (e + py·b)·tx) + ((pz·a − b·pw)·tz + pty),
     z = ((pz·a + b·pw)·ty + (pz·b − a·pw)·tx) + ((1 − (a·py + f))·tz + ptz).
     (Ghidra's pseudocode shows these sums left to right; the machine code at 1440A6FD6–1440A7151 pairs them.)

   tools/assets/skin.py `calc_non_root_bones` follows this; tests/assets/skin_check.py runs the game's function in
   the emulator on every model of the patched `mp_t_gun_course` (115 models, each with random local rotations and
   offsets, with and without a tenth of the worldControl bits and with and without control bits set, below): **all
   460 poses identical bit for bit**. Zones with the older surface layouts (most character and attachment zones) cannot be loaded by TU67's
   own loaders, so they are not in the emulator check.
3. **Skinning is dual-quaternion blending, up to 8 bones per vertex** (from the Xbox PDB's names; TU67's own code for
   it is not yet read). gfx_d3d/r_model_skin.cpp has one CPU skinner per influence count,
   R_SkinXSurfaceWeight0DQB … Weight7DQB (1 to 8 bones, matching the 8 influence groups of a surface, models.md),
   dispatched by R_SkinXSurfaceWeightDQB, each taking `DObjSkelDQ *boneDQ` (0x20 bytes per bone: a real and a dual
   quaternion, `tmat22_t<vec4_t>`) and transforming GfxPackedVertex position and tangent frame. The renderer receives
   each object's posed DObjAnimMat array and each model's bind pose (XModel.baseMat, +0xC0) as modelBasePoseMat
   (R_SkinSceneDObjModels), and skinning runs as compute work (R_AddSkinningComputeCmds, R_ExecuteSkinningComputeCmds,
   R_GenerateGPArgsForSkinnedBatch): on PC the bone dual quaternions are built and blended in a compute shader, which
   is not yet decoded. The expected construction is the usual one, skin = posed × bind⁻¹ (q = q_pose · q̄_base,
   t = t_pose − q t_base, dual = ½ (t, 0) q), *unverified*. Linear blending of matrices differs visibly from this at
   twisting joints (wrists, forearms, neck); Forge's engine has both (a mesh's `SkinningMethod`) and up to 8
   influences per vertex.

**Roots attached to a parent** (checked). CalcSkelRootBonesWithParent (1440A72C0)(model, skel, minBoneIndex,
parentBone, attached, offset, rotation, calcPartBits, controlPartBits, worldControlPartBits) poses the model's
numRoots bones from minBoneIndex (calc bits walked as above) under bone `parentBone` of the same DSkel:
- rotation = parent × local, the same product as the non-root step (left as it is where the worldControl bit is
  set; the control path below where the control bit is set), normalised exactly, transWeight 2;
- translation t = s × local translation (s as above; roots have no base translation), or (offset + local) × s when
  `attached` is set; carried into the parent's space with a = tw·px, f17 = tw·py, f20 = pw·f17, f21 = f17·py,
  g = (tw·pz)·pz, e = pw·(tw·pz), paired as the machine code adds them (1440A7805.., 1440A7AB4..):
  x = ((1 − (g + f21))·tx + (py·a − e)·ty) + ((pz·a + f20)·tz + ptx),
  y = ((1 − (a·px + g))·ty + (py·a + e)·tx) + ((f17·pz − pw·a)·tz + pty),
  z = ((pz·a − f20)·tx + (f17·pz + pw·a)·ty) + ((1 − (a·px + f21))·tz + ptz);
- when attached, the rotation r is then turned by `rotation` a: x = ((aw·rx + ax·rw) + az·ry) − ay·rz,
  y = ((ay·rw − az·rx) + aw·ry) + ax·rz, z = ((ay·rx + az·rw) − ax·ry) + aw·rz, w = ((aw·rw − ax·rx) − ay·ry) − az·rz,
  and normalised exactly again (transWeight 2). The translation is not turned by a.

skin.py `calc_root_bones_with_parent` follows this; skin_check.py runs the game's function on every model's roots
of the gun course under a random parent bone, with and without the attachment and the worldControl and control bits:
**all 5,768 poses identical bit for bit**.

**The control path** (checked). In both steps, where a bone's controlPartBits bit is set and its worldControl bit is
not, the rotation is m × (local × (m⁻¹ × parent)), m the rotation of the DSkel's first matrix: the local rotation is
applied in the frame of the DObj's first bone. With q = m⁻¹ × parent:
qx = ((px·mw − mx·pw) − pz·my) + py·mz, qy = ((pz·mx + py·mw) − my·pw) − mz·px,
qz = ((pz·mw − py·mx) + my·px) − mz·pw, qw = (mz·pz + py·my) + (mx·px + pw·mw) (paired as 1440A6DE8..1440A6E16
adds them); local × q: x = ((lw·qx + lx·qw) + ly·qz) − lz·qy, y = ((lw·qy − lx·qz) + ly·qw) + lz·qx,
z = ((lw·qz + lx·qy) − ly·qx) + lz·qw, w = ((lw·qw − lx·qx) − ly·qy) − lz·qz; then m × that with the non-root product.
The translation is unchanged. skin_check.py sets random control bits in both steps (460 non-root poses, half of
them with control bits): all identical.

The no-parent root step (CalcSkelRootBonesNoParentOrDuplicate, 1440A71F0; Xbox 1418C7DE0) normalises each root's
rotation the same exact way, sets transWeight 2 and keeps the translation (skin.py `calc_root_bones`; skin_check.py
runs 1440A71F0 on the roots of all 721 models: all identical).

**The whole base skeleton is checked**: skin_check.py also builds real DObjs in the emulator (one model, and each
model with the next: two models, neither attached; every part bit set; DObj.duplicateParts a script string whose
entry is empty, as DObjGetDuplicateParts (1440A4140 -> 143BC0E60) returns NULL for string 0 and DObjCalcBaseSkel
reads it unconditionally) and runs DObjCalcBaseSkel (1440A7F20). It equals skin.py's base_pose, calc_root_bones and
calc_non_root_bones model by model on all 1,441 DObjs of the gun course: base pose, root step, composition and the
per-model bone offsets.

Forge's importer (src/skin.rs) is a port of skin.py: tests/assets/skin_dump.py and its `mw2019_xmodel --pose-dump`
pose a fixed, integer-derived local pose, on its own and attached under a parent bone with an offset and rotation
(calc_root_bones_with_parent) with the control bit on every even bone, and are identical on all 799 models of the
15 test zones that load.

**The animated chain** (DObjCalcSkel, 1440A83B0; Xbox 1418C9CF0), read from the code: when parts are left to
calculate it runs DObjCalcAnimUseStack (1440A7C90: a 0xCEF0-byte XAnimCalcAnimInfo on the stack, then DObjCalcAnim
144102B70, which evaluates the DObj's XAnimTree into the local matrices), then for each model in order: the
duplicate bones (1440A68E0), the roots (1440A71F0 where the model's parent slot is 0xFF, else 1440A72C0 with the
slot as the parent bone, DObj.offsets[i] and DObj.quats[i] as the attachment, attached when DObj.flags bit 5 is
set), CalcSkelNonRootBones from the model's first non-root bone, and the client bones (1440A6530) when the DObj has
any. Its calc bits are the requested parts not yet calculated; control and worldControl come from the DObj.

**DObjCalcAnim** (144102B70) (checked). It zeroes the DObj's local matrices for the parts to calculate, runs
XAnimCalc (144104360) on the tree's root XAnimInfo with weight 1, and only then gives every part XAnimCalc did not
write (its bit in the calc info's +0xBE80 unset) the base pose: roots rotation (0, 0, 0, 1), other bones their packed
rotation × 1/32767 (+0xA8), translation and transWeight 0, the same values as DObjCalcBaseAnim. The layout it reads:
- XAnimTree: +0 the XAnim_s, +8 u16 the root XAnimInfo's index, +0xC a flag (1 from XAnimCreateTree 1440EC0F0: the
  first evaluation clears per-entry flags, 14410E5C0), +0xE the owner (1: LODs apply), +0x18 0x18-byte entries.
- XAnimInfo: 0x50-byte entries at the pointer in 1558B05A0 (indexes with the top bit set: 0x20-byte entries at
  1558B0598; 1440E90B0). +6 u16 the animation's index in the XAnim_s, +0xA next sibling, +0xC first child,
  +0xE parent, +0x10 subtree, +0x18 the XAnimToXModel (non-zero: a leaf), +0x20 the XAnimParts (a parent: flags),
  +0x28 time, +0x3C weight.
- XAnimToXModel: +0 the DObj part bits the animation drives, +0x20 a flag, +0x24 **u16** per animation bone: the
  DObj bone, 0xFF where there is none.
- XAnim_s: +0x40 + 0x10·index the node type (0 and 1 plain; others go through the table at 1558B0AD8, 14410DAF0).

A leaf (144104C00) evaluates its parts at its weight straight into the buffer it is given (the calculators of
section 4, 1440FA240 under 256 frames). A parent (1441050D0) walks its children whose weight is not 0:
- it **normalises** their weights unless its flags (+0x20) have bit 0x20, or bit 0x8000 and the children's weights,
  summed in order, stay under 0.999;
- **one child**: evaluated straight into the buffer, at the parent's weight when it normalises (so a lone child at
  0.3 counts as 1), else at the parent's weight × its own; nothing more;
- **several**: each at its own weight into the buffer, then **every row whose transWeight is not 0 is divided by its
  transWeight** (144104A60: rotation and translation × 1/transWeight, transWeight 1), whether it normalises or not.
Children that are parents may be flagged 0x100 (blended) or 0x10 / 0x200 (additive): see below.

**Nested parents** (checked). Each buffer carries a "not yet written" flag and a use count (the record at
XAnimCalc's +0x30 argument: pointer, count, flag at +0xC). A parent with several children evaluates them into its
caller's buffer while that is still unwritten, else into a fresh one taken from the calc info's scratch (+0xBEC8
counts the rows in use); children are always called as part of a sum. 144104A60 then finishes it:
- at the top (not part of a sum): divide every row by its transWeight, as above;
- part of a sum, own buffer the caller's: normalising, XAnimNormalizeRotTrans (144106640) on every row at the
  parent's weight; else every row × the parent's weight (unless it is 1) (144103750);
- part of a sum, a fresh buffer: added into the caller's row by row at the parent's weight, normalising with
  144100A60 (rotation to unit length × weight, flipped into the destination's hemisphere; translation × weight /
  transWeight; transWeight + weight), else with 144100B40 (rotation flipped, everything × weight).
The hemisphere test is the sign bit of (d0·s0 + d1·s1) + (d2·s2 + d3·s3). Both normalisations use rsqrtss, which a
real CPU computes as a ~12-bit approximation that differs between CPUs; the emulator computes 1/sqrt in float32
(xanim.py `rsqrt`). xanim.py `evaluate` follows all of this for trees of plain parents and leaves;
xanim_tree_check.py runs five nested shapes (a lone parent, a parent before or after a leaf, two parents, three
levels), its inner parent normalising or not, for every animation: all identical bit for bit. Nothing normalises the rotations: XAnimNormalizeRotTrans (144106640) and the accumulate with rsqrtss (144100A60)
are for other node kinds, and the skeleton step normalises exactly. xanim.py `calc_parent` and
`divide_by_trans_weight` follow this.

tests/assets/xanim_tree_check.py builds such a tree in the emulator for every animation of the gun course with the
model that shares most of its bone names: a parent with one leaf at weight 1, then with parent flags 0, 0x20 and
0x8000, one leaf at 0.3 and two leaves whose weights add up to 1, to less than 0.999 and to more. It runs
DObjCalcAnimUseStack and compares with calc_parent and the base pose: **all 384 trees identical bit for bit** (24 animations; the other test zones don't load in
TU67's emulated loaders, so only the gun course's vehicle animations are covered).

**DObjCalcSkel end to end** (checked). The same check then gives a fresh DObj the tree and runs DObjCalcSkel
(1440A83B0) itself: it evaluates the tree into the DSkel that sits in the DObj at +0x38 (its matrices are the DObj's
local matrices, +0xC0) and poses it there in place; for every tree above it equals calc_parent, the base pose,
calc_root_bones and calc_non_root_bones: **all 384 skeletons identical bit for bit**. skin.py `pose` (one animation
at weight 1) is that chain. Forge's
`skin::pose` prints the same digests as `skin_dump.py --anims` (`mw2019_xmodel --anim-pose-dump`): identical on
all 24 animations of the gun course. The same dumps carry a second digest over 45 trees of two animations each
(`fixed_trees`: nested, blended and additive), posed by skin.py `pose_tree` and Forge's `skin::pose_tree`
(`src/tree.rs`): identical too.

Two models in one DObj go through DObjCalcSkel the same way (checked): the name map spans both, so one animation
drives bones of either; each model's bones follow the previous model's; the second model's roots are posed free
(parent slot 0xFF), under a bone of the first (the slot, an absolute bone index), or attached (DObj +0x11 bit 5: the
model's offset at +0xF8 + 0xC·i and rotation at +0x100 + 0x10·i). The DObj's control bits are at +0x58, worldCtrl
at +0x78, parts already calculated at +0x98. xanim_tree_check.py runs each animation on a DObj of its model plus a
random other model in all three ways, with random control and worldCtrl bits: **all 72 identical bit for bit**.

**Animation bones to model bones** (checked). The tree holds, per animation, an XAnimToXModel built by
XAnimGetAnimMap (1440ECE40) from the DObj's XModelNameMap (1440EE990). The name map is a 1,024-slot open-address
table on the bone names' script-string ids (slot (−7·id) & 0x3FF, then the next), filled with every model's bones in
order and numbered across the DObj; an insert stops at the entry it finds, so **a duplicate name keeps its first
bone**. Each animation bone takes the bone of the same name, or 0xFF where the DObj has none. skin.py `name_map` /
`anim_to_model` follow this; skin_check.py builds the game's table for every DObj above and looks up each of their
3,772 bone names: all as ours.

**Blended and additive children** (checked). The flags (+0x20) of a child that is a parent say how the node above it
takes it in; a leaf has none. Children of weight 0 are skipped throughout.
- **Additive, 0x10 or 0x200**: the first such child ends the ordinary children, and every sibling from it on belongs
  to the additive groups. Once the ordinary ones are done, 1441049A0 runs 144104710 twice: the 0x200 children, then
  all the others. Each group goes into a fresh buffer, a 0x200 child multiplied on (mode 2), the others summed (mode
  0); the bones the group is the first to write get the base pose (144106EA0); then 144103A80 applies the buffer at
  the node's weight w: rotation s, whose length is its weight, becomes n = s/|s| with xyz × k and w moved from ±1
  (n.w's sign) by k = w·|s|, and is multiplied on (acc × it, no normalising); translation + w·s, transWeight kept.
- **A node with no ordinary child of weight plays none of its additive ones**: 1441050D0 then returns 0 (1441053F8)
  and they are never evaluated (records/bugs.tsv B0003).
- **Blended, 0x100**: the ordinary children are summed without them; then, from the first 0x100 child on, *every*
  later ordinary child is blended in (mode 1), so an unflagged child after a blended one counts twice. The first
  child is summed whatever its flags.
The mode goes down with a lone child, and a node of several children in a fresh buffer adds it by mode (normalising /
not): 144101290 / 144101800 blend (by w; else by |s|·w and transWeight·w; their 1/sqrt is exact), 1441008A0 /
1441011E0 multiply on (components that are exactly 0 count as the identity's; 1441008A0 uses rsqrtss). xanim.py
`evaluate` covers it; xanim_tree_check.py adds six shapes for each of 0x100, 0x10, 0x210 and 0x200, mixtures, an
additive child below the root, and trees of two animations that drive different bones: **all 1,728 trees identical
bit for bit** (the plain nested ones included). The meaning of 0x10 against 0x200 alone in the game's scripts is not
known; only their handling here is.

Still to do: other node types (XAnim_s +0x40 other than 0 and 1), LODs, and skinning.

## 6. Forge

Forge's importer (lizardpeter/Rust-test, asset_import/importers/mw2019/src/xanim.rs) is a port of
tools/assets/xanim.py: `mw2019_xanim <zone.ff> --dump` there and tests/assets/xanim_dump.py here print a digest of
every evaluation the game check above uses, and they are identical on all 440 animations of the five zones above
(the four named and the patched `mp_t_gun_course`).

Animations are **not streamed**: the PDB's XAnimParts (section 2) has no stream fields, and TU67's header is that
struct plus the second notify list, so every animation is whole in its zone.

Still to do:

1. The animation trees that drive the modes and weights.
2. Applying an animation to a model: checked end to end through DObjCalcSkel for a plain parent with leaves
   (section 5); Forge's `skin::pose` matches the reference bit for bit.
