# Builds

Every build is hashed and listed in target.toml. Game files are still being uploaded to R2 under `mw2019/`; each
new build gets an entry here and in target.toml once hashed.

| id | kind | what |
|---|---|---|
| XB1_game_test | reference | Xbox One "Test" build, 2020-08-09, with its full private PDB: the symbol build |
| ModernWarfare_TU67 | retail (target) | Battle.net title update 67, the last update |
| ModernWarfare_TU63 | related | Battle.net 1.63.3.12428344: the exe of the uploaded install, whose data this repo reads |

## XB1_game_test (reference)

`1-game_test.exe` with `1-game_test.pdb` and `1-game_test.map`, uploaded by the user
(`mw2019/exes/[XBONE] Call of Duty - Modern Warfare [2020-08-09] (PDB+MAP)/`).

| | |
|---|---|
| Platform | Xbox One (Durango; XDK 180713), the non-shipping "Test" configuration (`Output\Test`, `obj\game\Durango\Test`) |
| Link time | 2020-08-09 19:47:02 UTC |
| Image | x64 PE, base 140000000; `.text` 3C0179B bytes, `.data` 11756B69 (zero-filled mostly); sections `.xbld`, `.00cfg` |
| PDB record | `c:\workspace\iw8\game\xb3\Output\Test\1-game_test.pdb`, GUID 910A7F7F-2DB0-4028-966A-F6BF38DD3ACC, age 1 |
| PDB | the matching one: same GUID, age 2 (written again after the link). Full private symbols: 5,057 modules, 1,259,892 type records (115 MB of TPI), 200,824 procedures (128,207 global, 68,803 static, 3,814 thunks), 32,022 statics, line tables |
| MAP | not a linker map: a symbol listing per module (`*** SYMBOLS`, `** Module: <obj>`, then `Function : static, [rva][seg:off], len = …, <signature>`), 197,010 functions. The PDB holds the same and more, so it is not parsed |
| Source tree | `c:\workspace\iw8\code_source\src\` (bgame, cgame, gfx_d3d, qcommon, xanim, universal, …: the root in target.toml); also `shared\codware` (Demonware), `code_source\libs` and `external`, the XDK |

It is the reference build: named, typed and with source files and lines for every function. It is matched to the
PC builds by code and strings, never by address: other platform, other toolchain (Durango VS2017 against the PC's
VS2019), and nearly four years before TU67.

**Matching TU67 to it** (`tools/match/match.py`, workflow match.yml; results in analysis/ModernWarfare_TU67/match/):
- Strings carry less than on older games. TU67 has 30,839 strings in .rdata/.data against XB1's 254,034 (retail
  strips assert and debug text), and references 14,560 of them from code, so string pairs alone give about 1,200
  functions. Dvar names are no help: both builds already register dvars under the same obfuscated codes
  (`Dvar_RegisterFloat("QTSPTNLOL", …)` for cg_fov).
- The XB1 build is incrementally linked: 843,638 of its 1,049,808 call edges end at jmp thunks. The matcher follows
  calls and function pointers through thunks; before it did, propagation added only 136 pairs.
- RTTI survives for 902 classes in TU67 (Havok, libraries, some game classes) and 1,662 in XB1. Classes whose virtual
  tables have the same length in both pair slot by slot (3,129 new pairs), and the slot pairs check every other
  method: match/vtable_check.tsv, scored by `tools/match/validate.py`. A slot is followed through thunks and through
  functions that only jump to another: XB1 keeps a virtual's 5-byte wrapper (getClosestPointVirtual ->
  getClosestPoint) that retail folds away.
- The zone loaders pair through the asset dispatcher (`dispatch`): Load_XAssetHeader in each build is the function with
  the longest `if (type == N) Load_<T>Ptr()` chain, and its cases pair through the two builds' asset-type name tables
  (113 types in XB1, 122 in TU67, numbered differently): 105 loaders plus the dispatcher, all agreeing with
  analysis/ModernWarfare_TU67/assets/asset_types.tsv.
- Propagation pairs by exact neighbour signature, by "the only unmatched callee/caller" when the two functions' other
  matched neighbours agree (Jaccard >= 0.5, or neither has any and the sizes are within 2x; without that check it
  paired the stream aligner with Postload_Stream where inlining differs), and last by neighbour overlap
  (`overlap`: mutual best, Jaccard >= 0.5, sizes within 2x). Neighbour signatures are cached and invalidated when a
  neighbour is paired: 45 s for the pairing instead of 247.
- Measured: 23,081 of 122,396 TU67 functions paired. Against the virtual tables (independent of strings, the call
  graph and records): 542 of 545 checkable pairs agree (99.4%); the three that don't are functions of 18 bytes or
  less (identical-code folding).
- Each method checked against the rest (`tools/match/crosscheck.py`, match/crosscheck.txt): with one method switched
  off, the others pair the same function again with the same reference function for 99.6% of callee pairs (3,786 of
  3,801), 99.3% of caller (4,762 of 4,797), 98.2% of named (539 of 549), 100% of string (690) and overlap (65), 98.3%
  of constant (58 of 59). An upper bound, since methods can share a mistake, but it agrees with the virtual tables.
- The pairs name TU67's functions in tools/model.py (status `named`, 23,117 with names.tsv) and in tools/symbols.py
  (decorated symbols for linking, from the PDB's publics in analysis/XB1_game_test/pdb/publics.tsv, since this
  build's .map is a symbol listing, not a linker map). 9,166 are external code (Havok, LuaJIT, the CRT, Demonware);
  of the game's own, game 2,308, lui 2,125, bgame 1,876, cgame 760, db_generated 482, xanim 250, gfx_d3d 291.
- records/names.tsv's TU67 loader names were made from the asset-type names (Load_Xanim); 203 rows now carry the
  original names from the PDB (Load_XAnimParts), with their evidence kept. 142DF1380 is
  DB_PatchMem_FixStreamAlignment (its argument is an alignment mask, not a stream block; asset_types.tsv's column is
  align_mask).

Tables: `tools/pdb/extract.py XB1_game_test <exe> <pdb> -` (with the patched resymc it names; `-` for the .map, which is no linker map) writes analysis/XB1_game_test/pdb/ in 2 min 20 s; params.tsv holds the parameter names of 152,552 procedures (408,000 parameters), which Ghidra applies through ApplyPdbNames.java because its own PDB loader ignores the S_LOCAL records optimised x64 code uses (first run: 316,835 parameters renamed in 129,226 functions; 23,326 functions whose Ghidra parameter count differs are left as they are; 55,734 failed, mostly member functions' `this`, which Ghidra names itself and allows no rename, and parameter-pack elements named `<args_0>`; the script now skips the first and strips the brackets of the second)
locally, byte-identical on a re-run: 108,541 types in types.h (5 resymc can't rebuild), 200,824 procedures of which
199,977 have a source file, 151,997 line blocks, 32,022 statics. Key asset structs and their sizes in this build:
XModel 0x2A8 (0x2B0 measured on 1.63 PC), XModelSurfs 0x60, XAnimParts 0xA0, GfxWorld 0x41E0, Material 0x78,
MaterialTechniqueSet 0x40, GfxImage 0xE8, WeaponDef 0x14D8, SndBank 0x200.

## ModernWarfare_TU67 (retail target)

| | |
|---|---|
| R2 | `mw2019/exes/Battle.net Binaries (Modern Warfare 1.67)/ModernWarfare.exe` |
| Exe | 328,969,712 bytes, sha256 `de1e9a5e…c6ad7edf0f` |
| Version | title update 67: strings `unified_large_playlist_tu67.aggr`, `general_8_67`; the version resource only says 1.0 |
| Build date | link time 2024-05-13 20:53:26 UTC; compile date string `May 13 2024 13:03:17`. Later than the September 2023 1.67 patch notes: this is the last TU67 exe Battle.net shipped |
| PDB record | `e:\iw8\game\pc_dx12\game_dx12_ship.pdb`, GUID 0EC2F360-9741-4C0F-858D-55E76AEB36D8, age 2 (PDB not available) |
| Compiler | same as TU63: cl 19.28.29918 dominant (3,871 objects), linker 14.28, LTCG |
| Signature | Activision Publishing Inc; signed Authenticode digest equals the file's: an unmodified original |
| Protection | Arxan, same stub as TU63 (docs/arxan.md) |

Sections: `.text` 140001000+0x75D8800 (game code, 6% larger than TU63's), `.rdata` 1475DA000, `.data` 147AFB000,
`.pdata` 159E48000 (exception directory: 127,794 entries, TU63 126,615), `.text` 15A192000+0x7D7C800 (Arxan).

### TU67 against TU63

Measured on the two decrypted images:

- **Warzone is still in the code.** Every Warzone-related string in TU63 (`br_*` modes and sounds, gulag, armor
  plates, buy stations, `mp_escape`/Rebirth, battle royale) is present in TU67; TU67 adds one (`br_circle_proximity_lp`).
  The update that took Warzone offline did it on the server and playlist side, not by removing code.
- **Same data formats.** The asset-type name table is identical (122 types; TU63 146F1D670, TU67 147627730). The
  zone-header checks are the same code apart from relocated addresses: magics `IWffa100`, `IWffc100`, `IWffs100`,
  version field 11, and the per-format version table indexed by header byte 0x12
  (0x10C1, 0x10C1, 0xFF3, 0xFF3, 0xFF3, 0xFF3, 0x10C1, 0xFCD…) has the same values. So TU67 reads TU63's zones.
  *Unverified* beyond the header: whether individual asset structs changed size. That is settled when the asset
  readers run TU67's own loaders on the TU63 data (docs/assets.md).
- **What did change** (strings only in TU67): first-party store and transaction-receipt errors
  (`FirstPartyBadRequestError`, `TransactionReceiptAlreadyOpenedError`, `ExchangeConfigNotFound`, `pc_first_party`),
  the TU and date strings. Roughly 1,200 more `.pdata` entries, not yet located.

**Ghidra.** The first run (Actions run 45060502221) did not finish. Unpack 8 min, matching the pinned hash; the Arxan
block was dropped; auto-analysis then ran 4.5 h before the decompiler-driven switch analysis started (its warnings
begin at 00:07 UTC), and that was still running when the 330-min step limit killed the job: no export, no timing
report, no project. Ghidra's own analysis timeout (19,000 s) had been set past the step limit, so it could never stop
analysis cleanly. The pipeline now runs in two stages (docs in .github/workflows/ghidra.yml): stage A runs every
analyzer but switch analysis with its timeout 55 min inside the step limit, so it always exports, reports analyzer
times and saves the project; stage B (job `switches`) runs switch analysis alone on that project in a job of its
own and exports again.

Second run (45093324856), stage A: unpack 12 min (hash matched); auto-analysis **completed** in 15,799 s
(4 h 23 min) against the 16,800 s limit; CreateTableFunctions and ExportAll then took 5 min: **129,908 functions**
(the exception directory has 127,794 entries). Ghidra's analyzer times (seconds):

| analyzer | time |
|---|---:|
| Create Function | 14,104 |
| x86 Constant Reference Analyzer (1 thread) | 717 |
| Stack | 466 |
| Disassemble Entry Points | 157 |
| Scalar Operand References | 88 |
| Create Address Tables - One Time | 56 |
| Function ID | 46 |
| everything else | < 35 each |

Stage B (job `switches`): Decompiler Switch Analysis on 3 threads, 98 min (one-time pass 3,015 s, follow-up 531 s);
346 more functions; the final export has **130,252 functions**.

**Why Create Function takes 3.9 h** (measured on the stage-B export against the exception directory, not yet
confirmed by profiling Ghidra): 71,247 of Ghidra's functions start at an exception-directory entry, 46,422 lie
outside every entry (call targets of leaf code), and 11,497 were created *inside* the 71 entries of 100 KB or more
(the largest 7.2 MB at 140D3D3B0; TU63 has 68 such, up to 5.1 MB). Some of those entries yield huge Ghidra bodies
(140D3D3B0: 850 KB, 141D87310: 700 KB, 140E50A4C: 3.3 MB), others a few bytes (1420D2C50: 4 MB entry, 7-byte body).
The code in them is control-flow flattened (a state variable set to hash constants such as 0xBAB422E6 and a
compare chain) and carries Arxan opaque predicates: 3,188 `xor r,r; test r,r; jnz` that are never taken, 99
`… jz` always taken and 39 `xor r,r; jnz`, whose fake edges Ghidra follows. Every function created inside an
existing body makes Ghidra recompute that body, so thousands of creations inside multi-megabyte bodies cost time
roughly quadratically. **Decompile, first attempt.** All six shards hit the 350-min limit having reached only ~824 functions each (shard 0
stopped at 140227284). All 1,696 functions in their logs with pcode errors are *fragments*: Ghidra functions inside
an exception-directory entry, 1,593 at unaligned addresses, reached only by `jmp` from other functions
(`mov [rsp+40h], <hash>; jmp <block>`, the flattened code's shared dispatcher blocks). Decompiling one follows the
flow into the next function's bytes ("Unable to resolve constructor" at addresses outside the image) until the
90-s timeout. Decompile.java now writes fragments as skipped (with the entry they lie in) instead of decompiling
them, and logs any function over 30 s; publish.py marks them `fragment` in functions.tsv. The workflow's
`analysis_run` input decompiles and publishes from an earlier run's saved analysis, so this does not redo 6 h of it.

**Decompile, second attempt** (run 45196075296, from the saved analysis): all six shards again hit the limit, each
after ~1,000 functions at ~20 s apiece. The fragment rule skipped 1, so the first diagnosis was wrong. 4,879 of the
4,900 functions tried failed with "Low-level Error: Flow exceeded maximum allowable instructions", and 4,878 of those
lie inside the eight exception-directory entries of 1 MB or more (140040AC0 3.5 MB, 140B5B140 1.9 MB, 140D3D3B0
6.9 MB, 1414FA2C0 4.1 MB, 141A470E0 3.3 MB, 141D87310 3.3 MB, 1420D2C50 4.0 MB, 14431CC90 2.6 MB: 29.5 MB of
control-flow-flattened code; the next largest entry is 0.6 MB). Ghidra made 11,019 functions inside them. The
shards take functions round-robin in address order, so all six spent the whole run inside the first range and never
reached the ~100,000 ordinary functions; of the 22 that were reached outside these ranges, 20 decompiled. Treating the
opaque predicates as one-way does not bound the flow in these ranges (measured by walking the flow outside Ghidra),
so they are not the cause. target.toml now lists the eight ranges as `obfuscated` for TU67; the decompile stage
records their functions as skipped ("obfuscated region") and publish.py marks them `obfuscated`. They stay in the
analysis and function tables; reading them is separate work (they are also what makes Create Function slow).

**Decompile, third run** (45261715299, obfuscated ranges skipped): all six shards finished in 45–68 min; published
in commit 7dffa21. Of 130,252 functions: **110,641 decompiled**, 361 failed (337 "Flow exceeded maximum allowable
instructions", 9 "memory range beyond end of address space", the rest timeouts), 10,866 skipped as inside the obfuscated ranges, 528 skipped as fragments, 7,856 thunks.
47 functions took over 30 s (the longest 146026400, 90 s). analysis/ModernWarfare_TU67 is 1.8 GB (pseudocode
356 MB, disassembly 859 MB, the Ghidra project in six parts).

Before the next full analysis, the obfuscated ranges should also be kept out of Create Function's way (for example
by not creating functions inside them), which is where its 3.9 h go.


Use: the final target. The data files come from the TU63 install, which matches TU67 in format; where a later patch
changed a zone's content (not its format), the TU63 file is what we have.

## ModernWarfare_TU63 (related)

| | |
|---|---|
| R2 | `mw2019/Call of Duty Modern Warfare 1.63 by purrplee/Call of Duty Modern Warfare/ModernWarfare.exe` (the uploader's folder name) |
| Exe | 308,422,128 bytes, sha256 `9eec0328…e806b56063` |
| Version | 1.63.3.12428344 (`.build.info` / `.product.db`: Battle.net product `odin`, branch eu, tags cp mp sp survival) |
| Link time | 2022-09-13 20:51:44 UTC |
| PDB record | `e:\workspace\iw8\game\pc_dx12\game_dx12_ship.pdb`, GUID 520C9102-599D-40A8-AC07-682F1844674D, age 2 (PDB not available) |
| Compiler | VS2019 16.9: Rich header dominated by cl 19.28.29918 (3,862 objects), linker 14.28; POGO debug record, so LTCG/PGO |
| Signature | Activision Publishing Inc (DigiCert G4 code-signing CA); the signed sha256 Authenticode digest `c7359c3c…c7871331` equals the file's: an unmodified original |
| Protection | Arxan, see docs/arxan.md |
| Platform | Battle.net (`Modern Warfare Launcher.exe`, `bootstrapper.exe`, CASC data), D3D12 (`d3d12.dll`, `dxil.dll`, `dxilconv7.dll` shipped beside it), DLSS (`nvngx_dlss.dll`), Oodle 7 (`oo2core_7_win64.dll`), Bink 2, Discord Game SDK, AMD AGS, Ansel/GFE, Ricochet anti-cheat driver `brynhildr.sys` |

One exe covers multiplayer, campaign, Spec Ops and Warzone.

Sections (from the PE header):

| section | VA | virtual size | notes |
|---|---|---:|---|
| .text | 140001000 | 0x6ED8000 (111 MB) | game code, encrypted on disk |
| .rdata | 146ED9000 | 0x512E00 | |
| .data | 1473EC000 | 0x122DD2E4 (291 MB, 62 MB on disk) | |
| .pdata | 1596CA000 | 0x173000 | exception directory: 126,615 runtime-function entries |
| _RDATA | 15983D000 | 0x16800 | |
| .rsrc | 159854000 | 0x167A00 | |
| .reloc | 1599BC000 | 0x45C00 | |
| .idata | 159A02000 | 0x6400 | |
| .text | 159A09000 | 0x70FE000 (113 MB) | Arxan's own code |

Use: the exe of the install whose data was uploaded, so it is the exact match for that data if a format question
ever separates the two builds. Its Ghidra run was started and stopped once TU67 became the target (the unpack in CI
reproduced the pinned hash and the Arxan block was dropped); analyse it when it is needed.

No symbol build of IW8 is known; names come from strings, asset/dvar/command tables, community research
(docs/prior-art.md, to write) and, if one turns up, a symbol build of a later IW engine game.
