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
and the line numbers in `// <VA>  <file>:<line>` tags are those it passes with them.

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
- rax is compared only for functions that return a value (the build records which, from each definition): a
  `void` function leaves whatever its last call left there, which no caller reads.
- The decoder picks code paths by CPU features (FUN_1800b46f0 stores SSE2..AVX2/BMI bits at 1800F5F50, tested by
  the decoders, e.g. bit 0x80 BMI2 at 180044FCB): the harness runs Unicorn's CPU, so the paths it takes are the
  ones tested.
- Checked: a changed constant (the compressor for decoder type 6) fails every call.

Status per function is in `records/functions.tsv` (build `oo2core_7_win64`). The test needs the DLL and zones from
R2, so it runs locally for now; `matches` waits for a CI job that fetches them.
