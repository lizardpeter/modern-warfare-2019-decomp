# Assets

Goal: decode every IW8 asset format completely, from the code that reads it, so `lizardpeter/Rust-test` (Forge) can
import weapons, animations, models, textures, materials, audio, effects, movement characteristics and maps, the way
ghosts-decomp did for IW6 (its docs/fastfiles.md and docs/assets/).

Rules (as in ghosts-decomp):

- Every rule in `docs/assets/<kind>.md` names the function (address in ModernWarfare_TU67) it comes from, or says
  "measured on <file>"; anything else is *unverified*. Community format knowledge (docs/prior-art.md) is a lead to
  check against the code, never a source on its own.
- The reference readers in `tools/assets/` are plain Python. They are checked against the game itself: the exe's own
  loader run in the emulator on the same file must produce the same bytes (tests/assets/).
- The Forge importer is a port of these readers. IW8-specific code stays inside that importer; it translates into
  Forge's universal model, animation, material, audio and weapon formats rather than replaying IW8 at runtime.
  Ported so far (lizardpeter/Rust-test, asset_import/importers/mw2019), each checked bit for bit against the
  reader here by a dump both sides print (tests/assets/*_dump.py and the importer's `--dump`):

  | Reader | Forge | Check |
  |---|---|---|
  | zone container, patches, Oodle | `fastfile.rs`, codecs/oodle27 | patched `mp_t_gun_course` stream identical; 14,974 Oodle blocks identical to the DLL's |
  | zone loaders (`loaders/load.py`) | `zone/` (generated `loaders_gen.rs`) | loaded memory identical, page by page |
  | CASC install, `.xpak` | `casc.rs`, `xpak.rs` | same file list, identical files and items |
  | animations (`xanim.py`) | `xanim.rs` | 440 animations, 7 times, 3 modes and root motion (xanim_dump.py) |
  | models and skeletons (`xmodel.py`) | `xmodel.rs` | 470 surface sets, 846 skeletons (xmodel_dump.py) |
  | posing (`skin.py`) | `skin.rs` | 799 models posed (skin_dump.py); skin.py itself checked against the game (skin_check.py) |

## Where the data is

The install is Battle.net CASC (`.build.info`, `Data/`). Zones are CASC files (`IWffa100`, Oodle-compressed);
streamed data is in `.xpak` packages. Containers are documented in docs/assets/zones.md:

- **CASC archives**: read (`tools/assets/casc_archive.py`); **every file by name** through the build config, local
  indices and TVFS (`tools/assets/casc.py`): 72,833 files, of which 58,726 zones, 4,910 `.xpak`, 5,629 `.sabs` sound
  banks and 2,934 `.fp` patches. The 1.63 install spans 163 archives (about 163 GB).
- **Fastfile patches**: a zone is its `.ff` plus, often, a `.fp` VCDIFF patch with two extensions (docs/assets/zones.md
  7), applied by `tools/assets/fastfile_patch.py` from the game's decoder 143F212C0, every window checksum verified.
- **Zones**: header, signed block and compressed stream read and checked against TU67's code; every zone at its
  current format version decompresses to its declared size (`tools/assets/zone.py`, with the game's own Oodle
  run in the emulator).
- **Asset list and headers**: the asset list is parsed, and every type's loader and header size is extracted from the
  code into analysis/ModernWarfare_TU67/assets/asset_types.tsv (114 of 122 types).
- **Whole zones load in the emulator with the game's own loaders** (tests/assets/zone_emu.py, docs/assets/zones.md
  8–9): the patched `mp_t_gun_course` loads to its last byte, 12,235 assets with their names. This is the ground truth
  for every per-type reader, and already lets any asset be inspected exactly as the game holds it in memory.
- **Zones load from the original files alone** with the translated loaders (tools/assets/loaders/, docs/assets/
  loader-translation.md): TU67's decompiled loaders run as Python and match the game's own code byte for byte on
  three character zones and the whole `mp_t_gun_course` map (tests/assets/loaders_check.py).
- **Layouts of every asset type in the traced zones** (docs/assets/layouts.md): every struct, from the game's own
  loaders, over 10,532 zones so far: sizes, pointers, counts, strings, asset references (480 structs, 61 types).
- **Maps** (docs/assets/maps.md): world surfaces (positions, triangles, tangent frames, lightmap UVs, colours, layered
  texture UVs, materials) and placed models (origin, rotation, scale) decoded on `mp_t_gun_course`;
  `tools/assets/gfx_map.py` reads them. Most of a map's model surfaces are streamed (`.xpak`): their key is decoded (xmodelsurfs +0x10), most of their packs
  are in archives not uploaded yet.
- **Images** (docs/assets/images.md): header, streams and formats (RGBA8, BC1, BC4, BC7) decoded; 3,224 of the gun
  course's images decode from the uploaded packs (`tools/assets/image.py`, `tools/assets/xpak.py`).
- **Materials** (docs/assets/materials.md): texture table with slot meanings (colour, normal, emissive, height, up to
  7 layers) and constants; techsets, techniques and DXBC shaders, with which material texture each shader register
  takes (`tools/assets/techset.py`). Map zones hold references; the full materials are in `techsets_<map>` zones.
- **Raw files and scripts** (docs/assets/rawfiles.md): rawfile and scriptfile containers (zlib) decoded; GSC
  bytecode not yet.
- **Physics and collision** (docs/assets/physics.md): Havok 2018.2 tagfiles whose types are in a separate compendium
  (probably the `physicslibrary` asset in the common zones, not uploaded yet).
- **Sound** (docs/assets/sound.md): `.sabs` banks decoded, Opus audio (all 705 sounds of the gun course's bank);
  `tools/assets/sabs.py` writes WAV; soundbank aliases link to them by id (alias parameters not yet named).
- **Effects** (docs/assets/effects.md): emitters, their 65 module types (names from the exe's table), graphs and
  the materials, models, lights, sounds and child effects they use; `tools/assets/vfx.py` reads all 1,516 effects
  of the gun course. Module parameters and the emitter record not yet named.
- **Streamed data** (docs/assets/streaming.md): `.xpak` header, index and chunk format (Oodle/LZ4/stored) decoded;
  items are the same blobs as in-zone data. Which key an asset uses is still open.
- **Animations** (docs/assets/animations.md): bone tracks (9 classes, frame index tables) and root motion decoded;
  `tools/assets/xanim.py` equals the game's own evaluators bit for bit on 2,695 evaluations from 4 zones.
- **Characters** (docs/assets/characters.md): where a multiplayer operator's parts are, his skeleton, how the animation
  layers add up, the speed of every gait. **Attachments** (docs/assets/attachments.md): the record's offsets, measured.
- **Models** (docs/assets/models.md): positions, triangles, UVs, colours, the tangent frame (quaternion per
  vertex), blended and rigid skin weights (up to 8 bones), the skeleton (names, hierarchy, local and bind pose) and
  LOD distances are decoded; `tools/assets/xmodel.py` reads them from the original zones (2,512 surfaces checked).
  Also the older 0xC0 "compact" surfaces left in 1,148 transient zones (character bodies, weapon attachments), which no
  exe loads: loaded through an authored transcription of the surfaces loader and decoded (16,251 surfaces).
  Streamed surface sets are read from `.xpak` by their key (xmodelsurfs +0x10). Open: the second direction at +0x2C
  (likely baked occlusion), +0x3C.
- **Encrypted strings**: 18,464 string literals the exe keeps XOR-encrypted, decrypted
  (analysis/ModernWarfare_TU67/strings_encrypted.tsv, tools/strings_encrypted.py); they name what code is for.

## Plan (priority: weapons, characters, animations, maps)

1. **Per type, from its loader**: the header and pointed-to layout (Load_<T> in asset_types.tsv), then the meaning
   of the fields from the code that uses them, each checked on assets the emulator loaded. Order: xanim, xmodel and
   xmodelsurfs (characters are xmodels: the `mp_bd_*` body and `mp_hd_*` head transient zones), weapon, attachment
   and camo, then the map assets (gfx_map, col_map, com_map, map_ents), image and material along the way.
2. **A stand-alone reader.** A zone has no index: reaching any asset means loading every asset before it, so a
   reader that runs without the game needs every type's loader (about 2,800 generated functions in TU67's
   142DF0000–142EC0000, far too many to port by hand as ghosts-decomp did with its PDB). The loaders are
   machine-generated and regular, so the plan is to translate them mechanically from the code into the Python
   reader (and the same description into the Forge importer), checked against the emulator byte for byte on whole
   zones. Until then, the emulator is the only complete walker.
3. **Streamed data** (`.xpak`: images, model surfaces, animations): after the zone readers.

Zones measured so far are those whose base and patch are in the archives present locally (data.000, .006, .016,
.017, .047): most zones are base files that need a `.fp` patch, and the patches are spread over the other archives
(`common_mp.fp`, which was thought to hold the multiplayer weapons, is in data.066; it does not hold the M4's record,
which is expected in data.109).

**A weapon record without the multiplayer archives.** The campaign zone `embassy.ff` (data.087, no patch) carries the
campaign weapons in an older layout than TU67's loader reads, so its load stops there, but the decompressed stream has
them whole: the M4's outer record starts at 0x1a07de6b (field order of the PDB's `WeaponCompleteDef`), its `WeaponDef`
0x298 after it. The fields follow the PDB's order with a few added or missing; found so far by their values are aim times
(outer +0x1C8), spread (inner +0x53C), sway (+0x5C0), view kick (+0x8A4) and gun kick (+0xB84).

## Names from the Xbox One PDB

The symbol build (XB1_game_test, docs/builds.md) names every asset struct and field.
`analysis/ModernWarfare_TU67/assets/pdb_layouts.md` (tools/assets/pdb_layouts.py) puts each PDB struct next to
the layout measured from TU67's own zone loaders, offset by offset: 107 of the 122 asset types have a PDB struct.
Where the sizes agree, every pointer the loader follows lands on a PDB pointer field (sound banks 30/30, footstep
VFX 44/44, clipmap 9/9, material 11/11): the 2020 names apply to 1.63 as they are. Where 1.63 grew a struct, the
first disagreement shows where: `XAnimParts` gained a second notify list at +0x50 and its count at +0x8C (0xA0 → 0xA8; the automatic alignment
can't tell the two notify-loader pointers apart, docs/assets/animations.md has the mapping from the counts), `XModel` 8 bytes at the
end (0x2A8 → 0x2B0); weapons (WeaponCompleteDef 0x270 → 0x290, attachments 0x3D0 → 0x458), GfxWorld (0x41E0 →
0x4610), vehicles and map ents changed more. A name taken from the PDB is still checked against the 1.63 loader
before a reader relies on it.

## Asset types

The XAssetType enum, from the name table at 147627730 in TU67 (146F1D670 in TU63; identical, 122 entries; each type's default asset name follows the table
in the same order). Grouped by what Forge needs:

| Forge need | IW8 asset types (enum value) |
|---|---|
| Weapons | weapon (43), attachment (42), camo (99), reticle (86), tracer (58), laser (68), weapontrigger (118), equipsndtable (64), locdmgtable (94), bulletpenetration (95), triggereffect (117) |
| Characters | xmodel (9), xmodelsurfs (8), xcompositemodel (100), xmodelalias (50), character (49), clientcharacter (90), suit (70), accessory (93), clothasset (91), proceduralbones (84), dynamicbones (85), xmodeldetailcollision (101) |
| Animation | xanim (7), xanimcurve (87), animclass (38), playeranim (39), gesture (40), animpkg (77), suitanimpackage (71), blendspace2d (97), cinematicmotion (92), aianimset (82), aiasm (83), xcam (98) |
| Textures | image (19), streamkey (102), streaminginfo (67) |
| Materials and shaders | material (11), techset (18), computeshader (12), libshader (13), vertexshader (14), hullshader (15), domainshader (16), pixelshader (17), decalvolumematerial (111), decalvolumemask (112) |
| Audio | soundglobals (20), soundbank (21), soundbanktransient (22), soundbanklist (110), sfxpkg (78) |
| Effects | vfx (44), impactfx (45), surfacefx (46), vfxpkg (79), footstepvfx (80), particlesimanimation (66), vectorfield (65), physicsvfxeventasset (2), physicssfxeventasset (1) |
| Movement and physics | physicslibrary (0), physicsasset (3), physicsfxpipeline (4), physicsfxshape (5), playeranim (39), scriptbundle (96), keyvaluepairs (104); most movement values are dvars and string tables (see below) |
| Maps | col_map (23), com_map (24), glass_map (25), gfx_map (31), gfx_map_trzone (32), map_ents (29), addon_map_ents (60), fx_map (30), fx_map_trzone (114), lightdef (34), iesprofile (33), gradingclut (35), fogspline (37), stterrain (105), collisiontile (107), dynentitylist (113), navmesh (27), aipaths (26), tacgraph (28) |
| Data and script | stringtable (54), rawfile (51), scriptfile (52), luafile (62), ddl (57), localize (41), ttf (69), netconststrings (61), scriptable (63), dlogschema (115) |
| Other | mayhem (10), ui_map (36), aitype (47), mptype (48), vehicle (59), camera (72), hudoutline (73), spaceshiptarget (74), rumble (75), rumblegraph (76), behaviortree (81), coverselector (88), enemyselector (89), execution (108), carryobject (109), streamtreeoverride (103), nativescriptpatch (106), edgelist (116), dwidata (119), string (120), assetlist (121), physicsdebugdata (6), scriptdebugdata (53), leaderboarddef (55), virtualleaderboarddef (56) |

## What Forge needs from each

- **Weapons**: complete, server-side definitions (Forge rule: one fully usable asset, no visual-only split): fire
  rate, damage and falloff ranges, recoil, spread, ADS and sprint timings, reload and magazine data, attachments and
  what each changes, view and world models, the animation set, sounds, effects, camos. Forge's native M4 already
  uses MW2019 M4A1 values; this replaces hand-entered numbers with decoded ones.
- **Animations**: bone tracks with their compression decoded exactly (IW8 quantises rotations and translations;
  *unverified* until read from the code), notetracks, additive/delta flags, blend spaces and the animclass/playeranim
  state machine that picks them, retargeted to Forge's universal rig.
- **Models**: LODs, skinning (weights per vertex, bone hierarchy), vertex packing, composite models and accessories.
- **Textures**: image header and streamed mips at full resolution, format per channel kind (BCn), so Forge can keep
  its per-data-kind block formats.
- **Materials**: techset and shader constants, the texture slots, and the DXIL shaders, so each material can be
  represented faithfully (translated through Forge's universal IR to Slang/SPIR-V) and mapped to Forge's PBR
  material for the enhanced path.
- **Audio**: sound bank layout, codec (Opus/other; *unverified*), aliases with volume, falloff, spatial and occlusion
  settings, so Forge's audio engine can use them directly.
- **Effects**: vfx graphs (emitters, curves, materials, physics events) mapped to Forge's effect system.
- **Movement**: the player movement constants (speeds, acceleration, slide, mantle, jump, ADS move scale, sprint and
  tactical sprint) from the dvar table and the movement code itself (`PM_*` equivalents), decompiled faithfully so
  Forge can reproduce the feel exactly.
