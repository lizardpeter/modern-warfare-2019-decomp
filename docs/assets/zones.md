# Zones (fastfiles)

How TU67 reads a zone file, from the code that does it. Every rule names the function (TU67 address) it comes from,
or says "measured on <file>"; anything else is *unverified*. Measurements are on the TU63 install's CASC archive
`data.000` (188 zones), whose files are named by archive offset until the TVFS root is read.

Readers: `tools/assets/casc_archive.py` (CASC archive → files), `tools/assets/zone.py` (zone → decompressed zone
data), `tools/assets/oodle.py` (the game's own `oo2core_7_win64.dll` `OodleLZ_Decompress`, run in Unicorn).

## 1. Where zones live

Battle.net CASC. A data archive is a 0x1E0-byte header, then entries: 16-byte encoding key (byte-reversed),
u32 LE entry size, 2 bytes flags, 8 bytes checksums, then a BLTE blob (frames stored `N` or zlib `Z`). Measured:
data.000 has 238 entries, 188 of them zones, plus the TVFS root, the encoding table (`EN`), `IN`, `DL`, Lua
(`--[[`) and localisation files.

## 2. Header (0x88 bytes)

Read by 143755450 (opens the zone, reads 0x88 bytes with 142DED0D0, then checks them).

| Offset | Size | Field | Rule |
|---|---|---|---|
| 0 | 8 | magic | `IWffa100` or `IWffc100`, else DEV ERROR 0x1791 (143754E50); 188/188 measured are `IWffa100` |
| 8 | 4 | version | must be 11 (143754E5A), else DEV ERROR 0x1790 |
| 0xC | 4 | format version | must equal `FORMAT_VERSION[kind]` (143754F20 via 142DEFEC0, table at 147602890), else DEV ERROR 0x1792/0x1793 |
| 0x10 | 2 | *unknown* | 1 in every file measured |
| 0x12 | 1 | kind | index into the format-version table; measured 0, 2, 3, 7, 8 |
| 0x14 | 0xC | *unknown* | |
| 0x20 | 8 | decompressed size | equals the stream's total (measured on every file read) |
| 0x28 | 8 | *unknown* | 0xF5E3 in the patched `mp_t_gun_course` |
| 0x30 | 8 × 8 | block sizes | one per stream block 0–7 (section 8); the emulator allocates the blocks from them and the whole zone loads (`mp_t_gun_course`: block 1 0x2000110, 5 0xAF823A4, 7 0x15A5340) |
| 0x70–0x87 | | *unknown* | 0 in the patched `mp_t_gun_course` |

The format-version table (identical in TU63 and TU67):

| kind | 0, 1, 6 | 2–5 | 7–16 |
|---|---|---|---|
| version | 0x10C1 | 0xFF3 | 0xFCD |

Measured (zones of data.000 and data.006, named through the TVFS): every kind 2, 3, 7, 8 and 12 zone is at its
table's version. Kind 0 zones are often at an older version (`englisheng_common` 0x10A3, `srv_cp_arms_dealer` 0x10B7,
`mp_downtown_gw` 0x10B7, `common_mp` 0xFCF, `mp_t_gun_course` 0x100C): these are **base files that a fastfile patch
(`.fp`, section 7) brings to the current version**. The check runs on the patched header, so they load. (An earlier
version of this document called them stale leftovers; that was wrong.)

## 3. Signed unit and hash chain

After the header the file is read in **0x4000-byte units** (142DED8E0), each passed to 142DED590, which keeps a
two-level SHA-256 chain. `tools/assets/zone.stream()` follows it and verifies every hash. Measured on
`mp_t_gun_course` (326 MB), `proxywar` and `mp_downtown_gw` (all three hashes levels match on every unit).

| Unit | Content | Check (142DED590) |
|---|---|---|
| 0 | the signed unit: `IWffs100`, 4 bytes 0, at +0xC SHA-256 of bytes 0x12C..0x1970, at +0x2C a 0x100-byte signature, at +0x12C the zone name (0x40 bytes, NUL-padded; e.g. `mp_t_gun_course`), at +0x16C 4 bytes, at +0x170 **192 SHA-256 hashes**, one per hash table; the rest of the unit unused | magic; SHA-256 at +0xC; signature by 142DED760 (*not checked by the reader*: needs the game's key); name compared with the zone requested |
| 1 | hash table 0: **512 SHA-256 hashes**, one per following data unit | its SHA-256 equals the signed unit's entry 0 |
| 2–513 | 512 data units (8 MB) | each SHA-256 equals its table entry |
| 514 | hash table 1 | equals the signed unit's entry 1 |
| … | and so on; the last data unit may be short | |

The function's own hash is 143754AE0 (SHA-256, confirmed by matching values). The data units joined together are
the zone's data. (An earlier version of this document took the signed unit for a 0x8004-byte block and missed the
hash tables, so zones over 8 MB failed to decode partway: `mp_downtown_gw`, `proxywar`, `mp_t_gun_course`. With the
tables skipped they decode completely.)

## 4. Stream (the data, from file offset 0x8088 when the zone has no more than 8 MB)

Read by 142DEF240 (state struct fields +0x8E8B8 onward). The data starts with 4 bytes `02 49 57 43` ("\x02IWC",
every zone read), then:

- 8-byte stream header: u32 total decompressed size; bytes 4–6 (`00 00 01` measured); byte 7 the codec
  (142DEF29F): 1 stored (memcpy, 142DEF0C0), 4 and 5 through 147248D50 (*unidentified*), 6 and 7 Oodle
  (142DEF0E0), 4 and 5 LZ4 blocks (147248D50 is LZ4_decompress_fast: token nibbles, u16 offsets, output size
  known), anything else DEV ERROR 0x298. Every zone measured is codec 6 except the dedicated-server zones
  (`srv_*`), which are codec 5.
- Then blocks until the total is reached, each: u32 compressed size, u32 decompressed size, u32 check value
  (0 in every block measured; when the stream has a verify context at +0x8E920 the block is checked by
  142F19A10/142F19530, *unverified* what they compute), then the data, padded to a multiple of 4 (142DEF335).
- Oodle call (142DEF43B): `OodleLZ_Decompress(src, compSize, dst, decompSize, fuzzSafe=1, checkCRC=0,
  verbosity=0, 0, 0, 0, 0, decoderMemory, 0x6C0B8, threadPhase=3)`; anything but a non-zero result fails the
  load. Blocks decompress to 0x10000 bytes (measured), the last to the remainder.

Measured: all 188 zones in data.000 and `mp_t_gun_course` decompress to exactly header +0x20 bytes, with every
SHA-256 in the chain matching. The first zone of
data.000 leaves 0x2BD0 bytes after its last block (*unidentified*).

## 5. Zone data: the asset list

Read by 1437608F0 (Load_XAssetList, section 8) into block 5; measured on the 185 zones of data.000 at their current
format version (`zone.asset_list`).

| Offset | Size | Field |
|---|---|---|
| 0x0 | 4 (+4 pad) | script-string count (142E444C0 reads this 0x10-byte list) |
| 0x8 | 8 | script-string array pointer: any non-zero value means the array follows, 8-aligned |
| 0x10 | 4 | asset count |
| 0x14 | 4 | assets loaded so far: the loop starts here and increments it, so a load can resume after a cancel (143759410/143759420 checked before each asset) |
| 0x18 | 8 | asset array pointer: any non-zero value means the array follows, 8-aligned (142E29510) |
| 0x20 | 8 × count | string pointers; each -2 has its string follow, NUL-terminated, after the array |
| … | 16 × count | assets: u32 XAssetType, pad, header pointer (-2: the header follows) |

Pointers of -2 mean "the data follows inline in the stream", as in the earlier IW games. Every asset type in all 185
lists is in range (0–121), which confirms the enum order of the name table (docs/assets.md). The first zone of
data.000 has 745 strings (prop model names such as `ac_unit_large`) and 2 assets, an edgelist (116) and a
collisiontile (107); the kind-0 zone has 4,383 assets.

Asset types in data.000's zones: material 2,926, techset 856, xmodeldetailcollision 422, xmodelsurfs 392,
pixelshader 339, physicsasset 315, vertexshader 196, gfx_map_trzone 140, fx_map_trzone 140, streaminginfo 120,
image 32, edgelist 31, collisiontile 31, domainshader 28, xmodel 19, decalvolumematerial 19, hullshader 17,
dynentitylist 6, rawfile 1, keyvaluepairs 1.

## 6. Asset headers

For each entry of the asset list, `Load_XAssetHeader` (142E2ECF0) dispatches on the type: a chain of
`if (type == N) { Load_<T>Ptr(); … }`, one case for each of 114 types (iesprofile, ui_map, aitype, mptype,
character, xmodelalias, string and assetlist have none). Every case was extracted by `tools/assets/asset_types.py`
into analysis/ModernWarfare_TU67/assets/asset_types.tsv (loader addresses, alignment mask, header size).

`Load_<T>Ptr` (e.g. 142E7BF90 for physicslibrary):

1. reads the 8-byte header pointer (143760AE0, `Load_Stream(atStreamStart, ptr, size)`);
2. by its value: 0 = no asset; -1 = allocate and read the header inline (142DF2230 first); -2 = the header follows
   inline; -3 = the header follows inline and the pointer's own location is saved (1437604F0); any other value is a
   reference to data already loaded, resolved by 142DFEF30;
3. for inline headers, aligns the stream (142DF1380, `DB_PatchMem_FixStreamAlignment(mask)`: mask 7 for 108 types;
   15 for image, gfx_map, vfx and vectorfield; 31 for particlesimanimation), calls the struct loader `Load_<T>(0)`, and registers the asset:
   143757490 (`DB_AddXAsset(type, &header)`) for most types, a type-specific function for others (xanim 14311AE60,
   gfx_map 14311AB40).

The struct loader reads the fixed-size header (its size is the R8D argument of 143760AE0), then each pointer field's
data in turn, the same markers applying.

**Checked on data**: the first zone's first asset is an edgelist (header 0xA0). Its 0xA0 bytes after the asset list
hold the -2 name marker at +0, float bounds, and counts paired with -2 pointers; the edgelist's name
(`mapedgelist_0042…`) begins exactly at +0xA0.

Selected header sizes (the full table is the generated TSV): weapon 0x290, attachment 0x458, camo 0x128, xanim
0xA8, xmodel 0x2B0, xmodelsurfs 0x60, material 0x78, techset 0x40, image 0xE8, soundbank 0x200, vfx 0x40,
vehicle 0x1030, gfx_map 0x4610, playeranim 0xA8, suit 0x720, reticle 0x48.

Next: each header's fields and their pointed-to data, type by type, starting with what Forge needs (weapon,
attachment, xmodel, xanim, material, image, soundbank).

## 7. Fastfile patches (`.fp`)

Every one of the install's 2,934 `.fp` files pairs with a `.ff` of the same name: 1,162 change only the header
(328 bytes), 1,772 carry data (`common_mp.fp` 178 MB). Read by 143755450 together with the base zone; 143755060
gives each patch a reader whose source is the base (patch handle +0x190) or the previous patch (+0x188), at most two
patches (142DEE970).

| Offset | Size | Field |
|---|---|---|
| 0 | 8 | `IWffd100` |
| 8 | 4 | 6 |
| 0xC | 4 | must be 4, else DEV ERROR 0x1798 (143755450) |
| 0x10 | 8 | target window size: 0x200000 (`mp_t_gun_course`) |
| 0x18 | 8 | *unidentified* (0x7FC45EF) |
| 0x20 | 8 | *unidentified* (0x1FC71C) |
| 0x28 | 8 | patch body size in the file (0x6C8000) |
| 0x30 | 8 | decompressed delta size (0x84E185) |
| 0x38 | 0x88 | the base zone's header, which must match the `.ff` byte for byte (memcmp, else DEV ERROR 0x1799) |
| 0xC0 | 0x88 | the patched header: replaces the base header, and is what the format-version check (143754F20) sees |
| 0x148 | | data patches only: the same unit layout as a zone (section 3: signed unit, hash tables, data units) holding the same block stream (section 4: `\x02IWC`, stream header, Oodle blocks) |

Measured: `srv_cp_arms_dealer.fp` (header only) changes only +0xC (0x10B7 → 0x10C1). `mp_t_gun_course.fp` changes
version (0x100C → 0x10C1), decompressed size (0x136EA2B2 → 0x11AC2F37) and most block sizes; its stream decompresses
to exactly +0x30 bytes.

### The delta: VCDIFF with two extensions

The decompressed patch is VCDIFF (RFC 3284) that turns the **decompressed base zone into the decompressed patched
zone**. Decoder: **143F212C0**, called by 142DEEA30 as `(handle, handle+0xE8, source read 142DEED10, delta read
142DEEBF0, output 142DEEEC0)`. Applied by `tools/assets/fastfile_patch.py`, which follows every rule below and
verifies every checksum.

- **Header**: `D6 C3 C4 00` (else DEV ERROR 0x91), then the header indicator, which must satisfy
  `(ind & 0xF3) == 0` (else 0x92): no RFC bit (secondary compressor, code table, application data) is accepted;
  only 0x04 and 0x08 may be set, and the decoder ignores them at header level (it stores the byte at state+8 and
  skips 5 bytes). Retail patches use 0x0C.
- **Window indicator**: `ind & 3` is 0 (no source) or 1 (VCD_SOURCE: varints source length, then source position,
  into the base zone's decompressed data); 3 is DEV ERROR 0x94, 2 (VCD_TARGET) is 0x95.
  - **0x04 — source read start.** One more varint, `start`, after the source fields. The game asks its source
    callback for `srclen + (srcpos - start)` bytes from `start` and then advances its pointer by `srcpos - start`,
    so the segment COPY uses is still `base[srcpos : srcpos + srclen]`: the field only says where the read begins
    (`start <= srcpos`; window 1: 0x28D4 against 0x2A6E).
  - **0x08 — chained checksum.** The delta read covers `deltalen + 4` (`deltalen + ((ind >> 1) & 4)`): a
    little-endian u32 follows the window. It equals `fold(XXH64(window output, seed))` with
    `fold(h) = (h >> 32) ^ (h & 0xFFFFFFFF)`; mismatch is DEV ERROR 0x9A. The seed is state+0xC: 0 for the first
    window, then the previous window's checksum. (The earlier note here that it was not xxh64 was wrong: it was
    tested unseeded and unfolded.)
- Then the RFC window: delta length, target length, delta indicator (must be 0, else 0x98: no compressed
  sections), add/instruction/address section lengths, the sections.
- **Instructions**: a 256 × 16-byte table at 1554E0EA0 (two 8-byte halves per opcode: `short` type 0 NOOP, 1 ADD,
  2 RUN, else COPY; mode `(e >> 16) & 0xFFFF`; size `e >> 32`, 0 = varint follows). It is in `.data` and zero in
  the file, so it is built at run time; the RFC default code table reproduces every window of `mp_t_gun_course.fp`
  with every checksum matching, so it is that table. COPY addresses come from 143F211C0 (RFC near cache 4, same
  cache 3 × 256; 0x1828-byte state): below `srclen` from the source segment, above it from this window's output.
- `mp_t_gun_course.fp`: 142 windows, back to back, ending exactly at the end of the delta; 2 MB of output each
  except the last, summing to 0x11AC2F37, the patched header's size (+0x20). Applied in 38 s (Python); the result
  parses as a zone (1,256 script strings, 9,402 assets, against the base's 0x4DD and 0x1640). Windows 4–11 are
  14-byte copies of 2 MB from the base. Source segments are large (window 0: 0x76EC9DC bytes from 0x2716).

Unknown still: header fields +0x18 and +0x20, and how the game chains a second patch (142DEE970 allows two; the
install has at most one per zone).

## 8. Loading: the stream and the loaders

Everything below is TU67's code, and all of it runs unchanged in `tests/assets/zone_emu.py`, which loads a whole
zone with the game's own loaders (section 9). Names are ours (records/names.tsv), from what the code does.

**Driver.** 143755060 opens the zone and patches (143755450), points the stream at the zone's eight blocks
(1437607A0 → 143760420), then calls **Load_XAssetList 1437608F0**: the 0x20-byte list header (section 5), the
script strings (142E444C0), the 16-byte asset entries in one read, and for each entry **Load_XAsset 142E2ECA0** →
**Load_XAssetHeader 142E2ECF0** (section 6).

**Blocks.** Eight, each `{base, size}` (143760420 copies them to 1536070F0; the current block is 1536071B8, the
current position 153607170, each block's saved position 153607178 + 8 × block). Loading starts in block 1.

| Block | Role (from the code that uses it) |
|---|---|
| 1 | temp: every `Load_<T>Ptr` pushes it for the header; **popping out of it rewinds it** (143760620), so headers must be copied out by DB_AddXAsset |
| 2 | popping out of it aligns its position to 32 |
| 4 | runtime: reads into it write zeros and read nothing from the file (143760AE0) |
| 5 | virtual: every struct loader pushes it for what the header points to; alias slots (1437604F0) go here |
| 0, 3, 6, 7 | no special rule in the primitives; which data goes where is the per-type loaders' choice (e.g. weapon +0x10 in block 4) |

**Primitives.**

| Function | What it does |
|---|---|
| 143760AE0 `Load_Stream(visitOnly, ptr, size)` | unless the first argument is 1, reads `size` bytes (143755EA0) to `ptr` and advances; block 4 zero-fills instead. 1 means "already read as part of the parent" |
| 1437606D0 `PushStreamPos(block)` / 143760620 `PopStreamPos` | stack of (block, position) at 1536071C0 (16 bytes each, depth 1536075C0) |
| 142DF1380 `DB_PatchMem_FixStreamAlignment(mask)` | `pos = (pos + mask) & ~mask` (mask 3, 7, 15, 31 in the loaders), plus bookkeeping through per-block tables at 14BCC4790 when they exist |
| 1437604F0 `InsertPointer` | reserves an 8-byte, 8-aligned alias slot in block 5 and returns it |
| 142DFEF30 `ConvertOffsetToAlias` / 142DFEFA0 `ConvertOffsetToPointer` | a packed offset: block = bits 32–35, offset = low 32 bits − 1, **plus, when bit 36 is set, the position the outermost struct loader started at in that block** (142DF1580 reads the frame 142DF1930 saved); then remapped by 142DF0FE0 when that block's table at 14BCC4790 exists. The alias form loads the pointer stored at that place |
| 142DF1930 / 142DF1700 | enter / leave a struct loader: save every block's position in a 0x44-byte frame (14BCC47D0 + 0x44 × depth) |
| 142DF2230 / 142DF1F60 | around every −1 (allocate-inline) pointer: record / clear per-block positions in the current frame (*meaning unverified*) |
| 142E45CC0 `Load_XString` | 0 null; −1 or −2: the string follows (byte by byte, 143760BC0); else an offset (142DFEFA0) |
| 142E444C0 / 142E44F10 / 143760B30 | script strings: each −1/−2 entry is read and passed to `SL_GetString(str, 4)` (143BC1270); the entry becomes the handle |
| 143760D10 `Load_ScriptString` | a script-string field holds an index into the zone's table: `*field = table[*field]` |
| 143757490 `DB_AddXAsset(type, &header)` | registers the asset and returns the pool copy; 18 wrappers (14311AA40–14311AE90) call it for one type each and then start renderer, sound or streaming work |

**Pointer values in `Load_<T>Ptr`** (e.g. 142E7BF90): 0 null; −1 allocate, then the header follows (142DF2230 first,
142DF1F60 after); −2 the header follows; −3 the header follows and an alias slot is reserved (1437604F0) that
receives the final pointer; anything else an offset (142DFEF30). Inline headers are 8-aligned in block 1.

**Deferred commands.** Some loaders queue work instead of keeping the data: gfx_map_trzone (142E01405) copies a
struct into the zone's command buffer with 142DFEDA0 (data in the buffer at 14BCC42F0, u32 capacity 14BCC42F8, used
14BCC42FC, DEV ERROR 0x1A4F when full; the 16-byte command in the list at 14BCC4308, count 14BCC4300, at most 0x400,
DEV ERROR 0x1A51) and nulls its own pointer; 142DFEC80 does the same.

## 9. The game's loader in the emulator

`tests/assets/zone_emu.py <unpacked TU67 exe> <zone.ff> <oo2core_7_win64.dll> [--fp <zone.fp>] [--all]` maps the
unpacked exe in Unicorn, allocates the blocks from the header, runs 143760420 and 142DF10B0, then Load_XAssetList.
Python stands in only for: the file read 143755EA0, DB_AddXAsset and its wrappers (copy the header into a pool, as for
a new asset), SL_GetString (1-based indices in order), the two cancel checks, and the renderer calls listed in its
`SKIPPED` table (GPU buffer, index buffer and texture creation; none reads the stream). The command buffer and list
get real memory. Any other import stops the run with its call chain.

Measured: the patched `mp_t_gun_course` (decompressed 0x11AC2F37 bytes) loads to **exactly its end**: 1,255 script
strings, 12,235 assets added (the list has 9,402; the rest are assets loaded inline from inside others), in 11 s. It
holds a whole map (gfx_map, col_map, com_map, map_ents `maps/mp/mp_t_gun_course.d3dbsp`), 721 xmodels, 25 xanims,
2 weapons (`atv_mp`, `little_bird_mp`) and 2 vehicles. This is the ground truth the Python readers are checked against.

Character transient zones load to their end the same way, with no further stand-ins: the body
`mp_bd_body_mp_western_t9esports_1_10_1_lod1_l15_tr` (73 assets, mesh data inline in its xmodelsurfs), the head
`mp_hd_head_mp_eastern_golem_1_1_blendshape_l15_tr` (23) and the viewmodel arms `mp_vh_c_s4_vm_mp_aus_lucas_02_lod0_tr`
(77, with 59 xmodels).
