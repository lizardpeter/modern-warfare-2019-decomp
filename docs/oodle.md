# Oodle (oo2core_7_win64.dll)

The game's zones and `.xpak` packs are compressed with RAD Game Tools' Oodle 2.7, shipped as `oo2core_7_win64.dll`
(target.toml build `oo2core_7_win64`, analysed by the Ghidra pipeline into `analysis/oo2core_7_win64/`). Its
decompressor is reconstructed here as C (`src/oodle/`), so nothing that reads the game's files has to load the DLL;
the Forge importer (lizardpeter/Rust-test, `asset_import/importers/mw2019`) ports that source to Rust.

## What the game's data uses (measured)

Every compressed block in `mp_t_gun_course.ff`, its `.fp` and a transient character zone (5,149 blocks) is
**Kraken** (block header byte 0 is `0x8C` or `0xCC`, decoder type 6). Decompressing all of them in the original,
traced in the emulator, runs **56 of the DLL's 1,435 functions** (about 43 KB of code; the same 56 as for a sample of
300): OodleLZ_Decompress 180095A90, OodleLZDecoder_DecodeSome 180094010, the Kraken block decoder and its entropy
decoders (Huffman and tANS arrays, `newlz*.cpp` / `rrhuffmandecode.cpp`), and helpers. Those are what is
reconstructed; the DLL's other codecs (Mermaid, Leviathan, LZNA, BitKnit, ...) are never reached by the game's data.

The source files are named by the paths the DLL passes to its error log (`v:\devel\projects\oodle2\core\*.cpp`),
and each function's `// <VA>  <file>` tag names the file its own log lines name.

## Reconstruction and testing

- `tools/recon/build_oodle.py` builds `src/oodle/*.c` with clang for the MSVC x64 ABI into `build/oodle_recon.dll`
  at 0x190000000. Hybrid link: a callee not reconstructed yet (`FUN_<va>`) is a thunk into the original, a global
  (`DAT_<va>`, `PTR_<name>_<va>`) the original's own, so any function can be tested before its callees.
- `tests/differential/oodle/run.py <dll> <zones...>` decompresses every block of the given zones with the original
  and saves the machine state on entry to each reconstructed function (up to N calls each). Each saved call is run
  through the original and through the reconstruction, and they must leave the same rax, input and output buffers,
  decoder memory, caller's stack (above the call's parameter slots, which the callee may reuse: clang at -O0
  stores into them, MSVC's code does not) and DLL globals. Inputs are therefore real calls with real data, not synthetic.
- Unicorn's `emu_start(until=...)` does not stop at an address inside code it translated earlier; the harness
  returns to a stop address of its own instead.
- rax is compared only as wide as the return type (the build records the width from each definition): a `void`
  function leaves whatever its last call left there, and a function returning a byte or `int` defines only al or
  eax.
- Parameters must have the original's width too: a caller passing a byte (e.g. FUN_180043d40's `type == 4` to
  FUN_180046510) writes only that byte of the stack slot, so reading it as `int` picks up stale bytes.
- Where a callee works on its caller's locals through a pointer (the Huffman decoder state with its table at +0x90,
  the tANS state, the offset decoder's safe space next to its large-length buffer), the reconstruction keeps the
  original frame's layout and alignment in a struct, since the callee may read or write past the part it is given.
- The decoder picks code paths by CPU features (FUN_1800b46f0 stores SSE2..AVX2/BMI bits at 1800F5F50, tested by
  the decoders, e.g. bit 0x80 BMI2 at 180044FCB): the harness runs Unicorn's CPU, so the paths it takes are the
  ones tested.
- Checked: a changed constant (the compressor for decoder type 6) fails every call.

## Reconstructed

All 56 functions the game's data reaches are reconstructed, by file:

| File | Functions |
|---|---|
| `oodlelzcompressors.c`, `oodlelzdecoder.c` | OodleLZ_Decompress, OodleLZDecoder_DecodeSome, decoder creation and sizing, header parsers |
| `newlz.c` | the Kraken quantum decoder (FUN_1800094f0), its LZ parse (FUN_18000a840) and the raw and delta literal copiers |
| `newlz_offsets.c` | offsets and lengths: plain, SSE4.1 and scaled offset decoders, large lengths, offset scaling |
| `newlz_arrays.c` | byte-array headers, multi arrays (type 5), run-length arrays (type 3) |
| `newlz_arrays_huff.c` | Huffman arrays: both code-length encodings and their helpers, lookup tables, 3- and 6-stream loops, tails |
| `newlz_arrays_tans.c` | tANS arrays: counts, table, fast loop, tail |
| `plugins.c`, `rrlzh_lzhlw_shared.c` | plugin defaults, CPU feature detection, block and chunk headers |

SIMD code is written with the same intrinsics, instruction for instruction (the build marks those functions with
`target("ssse3")` or `target("sse4.1")`); the hand-written assembly loops (FUN_180001000, FUN_180001540,
FUN_180002420) are C that performs the same loads and stores. Paths for other CPUs (the BMI2 loops FUN_180001290,
FUN_180001a80, FUN_180002680; the pre-SSE4.1 offset decoders FUN_180055950, FUN_1800560b0) and the phase-split
helpers (FUN_180043f40, FUN_18004c8c0) are not reached under the emulator's CPU and data, so they are still the
original's.

Status per function is in `records/functions.tsv` (build `oo2core_7_win64`). The test needs the DLL and zones from
R2, so it runs locally for now; `matches` waits for a CI job that fetches them.

## Rust port

Forge's importer (`lizardpeter/Rust-test`, `asset_import/codecs/oodle27`) decodes zones with a scalar Rust port of
the reconstructed files above, so it does not need the DLL. Checked against the DLL's output on the 17 test zones:
5,408 blocks identical through the importer, and all 14,974 blocks of the test zones byte-identical with the DLL run
on the same blocks; on 20,000 corrupted blocks it accepts and rejects the same ones with the same output (other than
blocks changed to a non-Kraken decoder).
