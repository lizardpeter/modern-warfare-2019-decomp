# Models (xmodel, type 9) and their surfaces (xmodelsurfs, type 0x0C)

Names in `code font` are from the Xbox One symbol build's PDB (XB1_game_test, 2020: `XModel`, `XModelSurfs`,
`XSurface`, `XModelLodInfo`, `XBoneInfo`), applied where the 1.63 layout lines up with it field for field
(analysis/ModernWarfare_TU67/assets/pdb_layouts.md). `XModel` and `XModelSurfs` agree up to 1.63's 8 extra bytes at the
end of XModel; 1.63's surface is 0x10 bytes longer than the PDB's `XSurface` (a u32 at +0x0C and three more
stream offsets after the positions), and lines up with it again after them.

Characters are xmodels: bodies, heads, arms and gear come from the transient zones (`mp_bd_*`, `mp_hd_*`, `mp_vh_*`),
which load as they are (docs/assets/layouts.md). Structure (sizes, pointers, counts) is in the generated layout pages
`analysis/ModernWarfare_TU67/assets/layouts/xmodel.md` and `xmodelsurfs.md`; this page decodes what the fields
mean. Every rule names the function it comes from or says "measured on <zone>"; the rest is *unverified*.

Status (measured): vertex and triangle counts, positions and their scale, triangle indices, UVs, vertex colours,
the tangent frame (normal, tangent, bitangent sign), skin weights (blended and rigid) and the skeleton. The reader is
`tools/assets/xmodel.py` (meshes, skeletons, OBJ export); it decodes all 2,512 surfaces of 257 zones sampled
(characters, heads, view hands, attachments, map props) with every vertex's weights summing to 1 and every index in
range. Still open: +0x2C (a second direction, below), +0x3C, and the meaning of several header fields. Forge's importer
(lizardpeter/Rust-test, asset_import/importers/mw2019/src/xmodel.rs) is a port of the reader: `mw2019_xmodel --dump`
there and tests/assets/xmodel_dump.py here print a digest of every array, identical on all 470 surface sets and 846
skeletons of the 15 test zones that load.

## How rendering uses them

TU67 uploads mesh data into one **unified vertex buffer** ("Unified Vertex Physical Buffer", "Unified Vertex Page
Table", "Unif Vert Buffer": decrypted strings, tools/strings_encrypted.py) and its shaders read the raw streams at
the surfaces' offsets, so the CPU code mostly never unpacks vertices; formats are decoded from the data and from the
few CPU users (below). Surfaces can also carry **subdivision-surface** data (OpenSubdiv-style patches).

## xmodelsurfs (0x60 bytes)

| Off | Field | Source |
|---|---|---|
| +0x00 | name | XString (layouts) |
| +0x08 | surfaces: `count` × 0xD0 | 142EA58B0: read `u16 +0x38 × 0xD0`, then 142EA5CF0 per surface |
| +0x10 | u64 **stream key** of the shared data when it is streamed: the key of its `.xpak` item | measured (docs/assets/streaming.md) |
| +0x30 | shared data: 0x10 bytes `{u64 data, u32 size, u32 flags}` | 142EA58B0 → 142EA60F0: reads `size` bytes at `data`; when `flags & 1` the data is streamed instead and 142EB0430 reads an 8-byte stream key |
| +0x38 | u16 surface count | 142EA58B0 |
| +0x3C | `partBits`: a 0x20-byte bone mask (`DObjPartBits`), the bones the LOD's surfaces use. The "f32 1.53125" measured at +0x48 (and in each LOD entry and surface) is a word of it, 0x3FC40000, not a float | Xbox One PDB (`XModelSurfs`, same 0x60 size); *unverified* on 1.63 beyond the size |

The shared data is one blob holding every vertex stream of every surface of the LOD (0xF2390 bytes for the body
measured); each surface points into it with offsets.

## Surface (0xD0 bytes)

Measured on `body_mp_western_t9esports_1_12_1_lod1_pc` (`mp_bd_body_mp_western_t9esports_1_10_1_lod1_l15_tr`, 6 surfaces):

| Off | Size | Field | Evidence |
|---|---|---|---|
| +0x00 | u16 | flags (`flags`): 0x43 on the body's surfaces, 0x02 / 0x12 / 0x00 on head surfaces | values' meaning *unknown* (the PDB has no enum for them) |
| +0x02 | u16 | **vertex count** (21,953 for surface 0) | equals the blended plus rigid vertices; every per-vertex stream's size divided by it is a whole number |
| +0x04 | u16 | **triangle count** (34,454) | measured: indices of exactly this many triangles cover every vertex |
| +0x06 | u16 | **blend-shape target count** (`blendShapeTargetCount`): 0 on the body, 617 on one head surface (facial shapes) | Xbox One PDB |
| +0x08 | u8 | **rigid vertex list count** (`rigidVertListCount`; the +0x68 and +0xB8 arrays); +0x09 u8 subdivision level count (`subdivLevelCount`), +0x0A u16 `ugbID` | layouts; names from the Xbox One PDB |
| +0x0C | u32 | new in 1.63: the Xbox One build's XSurface has none here, and is 0x10 bytes shorter (this, and +0x2C..+0x34 below) | Xbox One PDB; *meaning unknown* |
| +0x10 | u32 | `hash` | Xbox One PDB (at +0x0C there) |
| +0x14 | 8 × u16 | **blended vertex counts by influence count**, 1 to 8 bones (body surface 0: 6,935 + 7,144 + 4,073 + 3,801; a head surface uses 6 groups) | measured: the +0x70 size is Σ (k × count_k) × 4 on every surface |
| +0x24 | u32 | **byte size of the +0x70 influence array** (194,584 on surface 0; `blendVertSize`) | layouts (count field of +0x70); measured |
| +0x28..+0x50 | u32 each | offsets into the shared data, 0xFFFFFFFF = absent | measured |
| +0x28 | u32 | **positions**: 8 bytes per vertex (below); the Xbox One build's `sharedVertDataOffset`, which 1.63 splits into this and the next three | measured |
| +0x2C | u32 | 4 bytes per vertex: a second direction (octahedral, 9 + 9 bits) and two 7-bit values | measured, below; *meaning unverified* |
| +0x30 | u32 | **UVs**: 2 × half-float per vertex, all within 0–1 on surface 0 | measured |
| +0x34 | u32 | **tangent frame**: one quaternion per vertex | measured, below |
| +0x38 | u32 | **triangle indices**: u16, 3 per triangle, clockwise front faces. The region reserves 12 bytes per triangle on the body; the second half is all zero there | measured: the largest index is vertex count − 1; geometric normals from clockwise winding agree with the decoded normals (median dot 0.997) |
| +0x3C | u32 | **triangle clusters** (`sharedTriClusterDataOffset`): not per vertex, 12,944 bytes on body surface 0, 56–312 on the small ones; 24-byte records whose last 12 bytes are often `0xE0080200, 0, 0xFF7FFFFF` | name from the Xbox One PDB; the record layout *unknown* |
| +0x40 | u32 | **vertex colour** (`sharedColorDataOffset`): RGBA8 per vertex (255, 255, 255 and alpha varying on surface 0) | measured |
| +0x44..+0x50 | u32 | second UV set, normal transform, tension accumulation table, tension data (`sharedSecondUVDataOffset` … `sharedTensionDataOffset`); absent (0xFFFFFFFF) on every surface measured | names from the Xbox One PDB, in its order |
| +0x58 | ptr | 0x10-byte struct with a byte array | layouts |
| +0x58 | ptr | 0x10 bytes: the shared-data descriptor again (`{data, size}`) | measured |
| +0x60 | ptr | u32 per vertex (count +0x02): packed lightmap coordinates (`lmapCoords`) | layouts; name from the Xbox One PDB; absent on the surfaces measured |
| +0x68 | ptr | **rigid vertex lists**, 8 bytes each (count +0x08) | below |
| +0x70 | ptr | **blended influences** (byte size +0x24) | below |
| +0x78 | ptr | subdivision info (0x80 bytes, 142EA61D0) → levels of 0x238 bytes (142EA6280) | below |
| +0x80 | 0x20 | `partBits`: the bones the surface uses (`DObjPartBits`); the "f32 1.53125" at +0x8C is a word of it | Xbox One PDB |
| +0xA0 | 3 × f32 | **bounds centre** (`surfBounds.midPoint`): the position offset (0, 0, 0 on the body) | Xbox One PDB |
| +0xAC | 3 × f32 | **bounds half size** (`surfBounds.halfSize`): the position scale per axis (95.6441 × 3 on the body; the xmodel header's bounds repeat it) | measured; name from the Xbox One PDB |
| +0xB8 | ptr | **bounds per rigid list** (`childBounds`; count +0x08): centre and half size | layouts; Xbox One PDB |
| +0xC0 | ptr | blend-shape data per vertex (`blendShapesPerVert`, 0x20-byte struct); +0xC8 `blendShapesRecalcTangentFrameData` | layouts; Xbox One PDB |

### Positions

The packed value is over the **largest** of the three half sizes on every axis, not each axis's own: a body's bounds
are a cube, which hides it, but on the M4's barrel (half sizes 6.278 × 1.189 × 1.164) only this makes the decoded
extents equal the record's on all three axes.

**Checked visually**: unpacking every surface of `body_mp_western_t9esports_1_12_1_lod1_pc` with these rules
(positions at +0x28 with the scale at +0xAC and offset at +0xA0, triangles from +0x38) and rendering the result gives
the character's body (hooded top, gloves, knee pads, holster, boots; the head is a separate model): 22,854 vertices,
35,840 triangles, extent −7.0…16.5 × −20.6…20.5 × 0…63.6.

Each vertex is a u64 with 21 bits per axis: x = bits 0–20, y = bits 21–41, z = bits 42–62 (bit 63 clear on every
vertex measured), each biased by 2^20: `position = (packed − 2^20) / 2^20 × scale + offset`.

Measured on surface 0 of the body: the vertical axis starts exactly at 2^20 − 1 (the feet) and reaches 63.6 units;
x spans −6.9 to +16.5 and y ±20.5; consecutive vertices are close together (median step 0.4% of the range). The
same 21-bit unpacking, `(float)(int)field × scale + offset`, is in the CPU function 14718C480 (fields of its struct:
offset at +0x10, scale at +0x20, positions at +0x78, u16 indices at +0x80); which struct that is, is *unverified*.

### Tangent frame (+0x34)

Measured on every surface of the body and 2,512 surfaces in all: a 32-bit "smallest three" quaternion.

- bits 30–31: which of x, y, z, w was dropped (it is the largest and is rebuilt as √(1 − a² − b² − c²));
- bits 0–9 and 10–19: the first two stored components, `(v / 511.5 − 1) / √2`;
- bits 20–28: the third, 9 bits, `(v / 255.5 − 1) / √2`;
- bit 29: the **bitangent sign**.

The stored components fill the remaining slots in x, y, z, w order. Of the rotation the quaternion describes, the
**Z axis is the normal** (median |dot| with the geometric normal 0.997 on body surface 0) and the **X axis the
tangent** (median dot 0.976 with dP/du from the UVs); `bitangent = cross(normal, tangent)`, negated when bit 29 is
set (bit 29 = 0 agrees with dP/dv on 99.3% of triangles, bit 29 = 1 disagrees on 99.4%). Reading bits 20–29 as a
10-bit component instead gives component sums above the 0.75 a smallest-three encoding allows (0.861), which is how
bit 29 was found.

### The second direction (+0x2C)

Bits 0–8 and 9–17 are an octahedral direction (`x = v / 511 × 2 − 1`, the usual wrap for the lower hemisphere);
bits 18–24 and 25–31 are two 7-bit values. The direction is close to the normal (median dot 0.87 on body surface 0,
0.96–0.998 on small surfaces) but not equal to it, and it departs from the normal exactly where the two 7-bit values
say so: where bits 18–24 are 112–127 (body surface 0, 7,283 vertices) the median dot is 0.965, falling steadily to
0.31 at 16–31; where bits 25–31 are 0–15 it is 0.973, falling to 0.19 at 112–127. It is not the normal averaged over
split vertices (checked). A bent normal with an occlusion amount and a cone width (baked ambient occlusion) fits
these measurements, but that reading is *unverified* until a shader or the CPU code that reads it is found.

### Skinning

Vertices are stored blended first, grouped by influence count, then rigid.

**Blended** (+0x70, byte size +0x24, counts at +0x14): for each group k = 1..8 with `count_k` vertices, first
`count_k` u32 holding each vertex's first bone (low 16 bits; the high 16 are 0), then for each further influence
j = 2..k another `count_k` u32 `{u16 bone, u16 weight}` (structure of arrays: all vertices' second bone, then all
third bones, …). Weights are `/ 65536`; the first bone's weight is `1 − Σ others`. Measured on the body: the stored
weights descend within every vertex (array-of-structures order does not: 51% / 20% for 3 and 4 bones), the largest
two-bone sum is exactly 32768 (½), neighbouring vertices share their first bone 93% of the time (5% for random
pairs), and vertices lie a median 5.3 units from their dominant bone's bind position against 29.7 for a random bone.

**Rigid** (+0x68, count +0x08): 8-byte lists `{u16 bone, u16 vertex count, u16 first triangle, u16 triangle count}`;
the lists' vertices follow each other with weight 1. Measured on head surfaces: a surface with no blended vertices
has lists `(29, 145, 0, 276)`, `(28, 145, 276, 276)`, covering its 290 vertices and 552 triangles. Surfaces with both
kinds were not found in the zones sampled, so their order (blended before rigid) is *unverified*.

## Compact surfaces (0xC0 records)

Zones left from an older build store surfaces as 0xC0 records in two layouts (docs/assets/layouts.md, with how they
are told apart and loaded). Their vertex data differs from the 0xD0 form, measured on all 16,251 compact surfaces of
the 1,148 zones (`xmodel.compact_surface_mesh`):

- Each record's data follows it in its own buffer (pointer at 0xD0-form +0x58, `{pointer, u32 size}`), not the
  xmodelsurfs's shared one; offsets are into that buffer.
- **Vertices** (first offset, +0x24 or +0x28 by layout): **20 bytes per vertex, interleaving the 0xD0 form's streams
  in their order**: position (u64, same packing, scale +0x9C / offset +0x90 of the record = the 0xD0 form's +0xAC /
  +0xA0), second direction (u32), UV (2 × f16), tangent frame (u32, same packing). Region length = 20 × vertex count
  in every surface; the decoded normals face the same way as the triangles (mean normal · face normal −0.87 with the
  game's clockwise winding; 96 % of surfaces below −0.5, 0.1 % above 0); UVs lie in 0..1 on the surfaces checked by
  hand.
- **Triangles** (next offset): u16 × 3, in a region of 12 bytes per triangle whose second half was zero in every
  surface checked by hand (*unverified* what it is for). Every index is below the vertex count in all surfaces.
- **Third offset**: about 0.38 bytes per triangle, not decoded (*unknown*). **Fourth**: colours, 4 bytes per vertex,
  present on some surfaces (absent = 0xFFFFFFFF), *unverified* as colour beyond its size.
- Skinning: the four influence counts are the 0xD0 form's first four groups, with the same weight layout (bones and
  weights sum to 1 on every vertex).

## xmodel (0x2B0 bytes; loader 142EA4830)

| Off | Size | Field | Source |
|---|---|---|---|
| +0x08 | u16 | **surface count over all LODs** (42 = 6 × 7 on the body): size of +0xD8 and +0x268 | 142EA4830 (count of both arrays) |
| +0x0A | u8 | **LOD count** (6 on the body; `numLods`), +0x0B u8 collision LOD (`collLod`) | measured; Xbox One PDB |
| +0x11 | u8 | **aim-assist bone count** (`numAimAssistBones`): count of the u32 array at +0x90 (`aimAssistBones`, script strings) | 142EA4830; Xbox One PDB |
| +0x14 | u8 | **bone count** of the classified bones (`numBones`, 98 on the body) | 142EA4830: size of +0xB8 |
| +0x15 | u8 | **root bone count** (1) | 142EA4830 |
| +0x16 | u16 | **client-only bones** (`numClientBones`, 77); **bone count = +0x14 + +0x16** (175) | 142EA4830; Xbox One PDB |
| +0x18 | u8 | **cloth asset count** (`numClothAssets`): count of +0x288 | 142EA4830; Xbox One PDB |
| +0x1C, +0x20, +0x24 | u32, s32, f32 | `flags`, `contents` (collision contents), `scale` | Xbox One PDB |
| +0x28 | f32 | **radius** (63.76 on the body; `radius`) | Xbox One PDB |
| +0x2C | 6 × f32 | **bounds** (`bounds`: centre, then half size at +0x38; the half size is the surfaces' position scale) | measured; Xbox One PDB |
| +0x98 | ptr | **bone names**: u32 script-string index per bone | 142EA4830 (142E46280, count = bones); measured: `tag_origin`, `tag_sync`, `j_mainroot`, `j_spinelower`, … |
| +0xA0 | ptr | **parents**: u8 per non-root bone, how far back the parent is (`parent = index − value`) | 142EA4830 (count bones − roots); measured |
| +0xA8 | ptr | **local rotations**: 4 × s16 per non-root bone, quaternion x, y, z, w `/ 32767` | count (bones − roots) × 4; measured |
| +0xB0 | ptr | **local translations**: 3 × f32 per non-root bone, in the parent's space | count (bones − roots) × 3; measured |
| +0xB8 | ptr | u8 per classified bone (+0x14): part classification (`partClassification`): `hitLocation_t` of the PDB (1 helmet, 2 head, 3 neck, 4 and 5 upper and lower torso, 6 to 11 arms and hands, 12 to 17 legs and feet, 18 gun, 19 shield; even right, odd left from 6 on), which fits the names of the 90 of a multiplayer body's 97 classified bones that are not 0 (none) | 142EA4830; Xbox One PDB |
| +0xC0 | ptr | **bind pose**: 0x20 bytes per bone, world quaternion (4 × f32), world translation (3 × f32), f32 2.0 | 142EA4830 (element 0x20, count = bones); measured: composing the local values down the hierarchy reproduces every bone's world rotation and translation exactly (175 bones) |
| +0xD8 | ptr | **materials**, one `Material*` per surface (+0x08; `materialHandles`) | 142EA4830; Xbox One PDB |
| +0xE0 + 0x40 × lod | 0x40 | **LOD entries** (6) | layouts: an xmodelsurfs asset at +0x00 and its surfaces at +0x08 |
| +0x260 | ptr | **per-bone bounds** (`boneInfo`, `XBoneInfo` 0x1C: centre, half size, f32 radius squared) | 142EA4830; Xbox One PDB |
| +0x268 | ptr | f32 per surface (`himipRadiusInvSq`: inverse squared radius for texture mip selection) | 142EA4830; Xbox One PDB |
| +0x270, +0x280 | asset | physicsasset, xmodeldetailcollision | layouts |

LOD entry (0x40), measured on the body: +0x00 xmodelsurfs, +0x08 its surfaces, +0x10 f32 **LOD distance**
(96.8, 185.4, 267.1, …), +0x14 u16 7 and +0x16 u16 0 / 7 / 14 (surfaces per LOD and the first surface's index into
+0xD8), +0x18 the LOD's part bits (`partBits`, 0x20 bytes; the "f32 1.53125" at +0x24 is a word of it), +0x38 `subdivLodValidMask`, +0x3C flags (`XModelLodInfoFlags`: 1 subdivision, 2 non-adaptive subdivision). The names, and +0x14 `numsurfs` / +0x16 `surfIndex` confirming the reading above, are from the Xbox One PDB (`XModelLodInfo`, same 0x40 size).

## Subdivision surfaces

+0x78 of a surface leads to a 0x80-byte struct whose +0x00 points to subdivision levels of 0x238 bytes. The renderer
(1465F7490, skipped when loading) builds one GPU buffer per array of a level and names them (decrypted):
`regularPatchIndices`, `regularPatchFlags`, `regularPatchCones`, `faceIndices`, `facePoints`, `edgePoints`,
`vertexPoints`, `normals`, `transitionPoints` (each with a `…View`). Sizes it uses: the level's u32 at +0x0C × 32 for
the buffer at +0x58 (+0x98 view), (+0x0C + 3) & ~3 × 4 for +0x60, +0x1C rounded to 16 for +0x68, (+0x20 + 1) & ~1 × 8
for +0x70, +0x34 rounded to 16 for +0x78, +0x3C rounded to 16 for +0x80; +0x08 × 12 bytes at +0x50.
