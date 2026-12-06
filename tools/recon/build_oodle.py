#!/usr/bin/env python3
"""Build the reconstructed Oodle decompressor (src/oodle/) into a DLL for the differential tests.

    python3 tools/recon/build_oodle.py            -> build/oodle_recon.dll, build/oodle_recon.tsv, build/hybrid.tsv

Every function in src/oodle/ is preceded by a tag naming the original it reconstructs:

    // 180095A90  oodlelzcompressors.cpp:1592
    SINT64 OodleLZ_Decompress(...)

The DLL is built with clang for the MSVC x64 ABI and linked with lld-link at 0x190000000 (clear of the original DLL
at 0x180000000). Hybrid link: whatever it calls or reads that src/oodle/ does not define resolves to the original:
a function named FUN_<va> (or by the export name Ghidra gave it) becomes a thunk jumping to that address, a global DAT_<va> an absolute symbol at it.
build/oodle_recon.tsv maps each reconstructed function to its original address and gives how many bytes of rax its return type defines (0 for void)
(rax is compared only then) and how many parameters it takes (their stack slots are the callee's), for
tests/differential/oodle/.
A function defined here but named for a different address than its tag fails the build.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'src' / 'oodle'
OUT = ROOT / 'build'
BASE = 0x190000000
TAG = re.compile(r'^// ([0-9A-F]{9})  (\S+)\s*$')
DEF = re.compile(r'^[A-Za-z_][\w \*]*?\b(\w+)\s*\(')
CFLAGS = ['clang', '--target=x86_64-pc-windows-msvc', '-O0', '-ffp-contract=off', '-fno-exceptions',
          '-fms-extensions', '-ffreestanding', '-fno-builtin', '-fno-stack-protector', '-mno-stack-arg-probe',
          '-Wall', '-Werror', '-Wno-unused-variable', '-Wno-unused-but-set-variable', '-Wno-unused-function',
          f'-I{SRC}', '-c']


WIDTHS = {'void': 0, 'U8': 1, 'S8': 1, 'char': 1, 'bool': 1, '_Bool': 1, 'U16': 2, 'S16': 2,
          'U32': 4, 'S32': 4, 'int': 4}


def return_width(definition):
    """Bytes of rax the function's return type defines: 8 for pointers and 64-bit types."""
    m = re.match(r'(?:static\s+)?(\w+)\s*(\*?)', definition)
    return 8 if m.group(2) else WIDTHS.get(m.group(1), 8)


def tagged():
    """(symbol, va, file, return width in bytes (0 for void), parameter count) for every reconstructed function.
    Only the return type's own bytes of rax are defined by the x64 calling convention, so the test compares only those."""
    out = []
    for f in sorted(SRC.glob('*.c')):
        lines = f.read_text().splitlines()
        for i, ln in enumerate(lines):
            m = TAG.match(ln)
            if not m:
                continue
            for k, nxt in enumerate(lines[i + 1:i + 4]):
                d = DEF.match(nxt)
                if d:
                    ret = return_width(nxt)
                    sig = ' '.join(lines[i + 1 + k:i + 1 + k + 6])
                    params = sig[sig.index('(') + 1:sig.index(')')].strip()
                    n = 0 if params in ('', 'void') else params.count(',') + 1
                    out.append((d.group(1), int(m.group(1), 16), f.name, ret, n))
                    break
            else:
                sys.exit(f'{f.name}:{i + 1}: tag without a function definition after it')
    return out


def main():
    OUT.mkdir(exist_ok=True)
    objs = []
    for f in sorted(SRC.glob('*.c')):
        o = OUT / (f.stem + '.obj')
        subprocess.run(CFLAGS + [str(f), '-o', str(o)], check=True)
        objs.append(o)
    funcs = tagged()
    for sym, va, f, _, _ in funcs:
        if sym.startswith('FUN_') and int(sym[4:], 16) != va:
            sys.exit(f'{f}: {sym} is tagged {va:X}')
    defined, undefined = set(), set()
    for o in objs:
        for ln in subprocess.run(['llvm-nm', str(o)], capture_output=True, text=True, check=True).stdout.splitlines():
            parts = ln.split()
            if len(parts) == 2 and parts[0] == 'U':
                undefined.add(parts[1])
            elif len(parts) == 3 and parts[1] in 'TtDdBbRr':
                defined.add(parts[2])
    missing = sorted(undefined - defined)
    # functions Ghidra named from the DLL's exports (analysis/oo2core_7_win64/functions.tsv)
    named = {}
    for ln in (ROOT / 'analysis' / 'oo2core_7_win64' / 'functions.tsv').read_text().splitlines()[1:]:
        f = ln.split('\t')
        if not f[2].startswith(('FUN_', 'thunk_FUN_')):
            named[f[2]] = int(f[0], 16)
    asm, hybrid, bad = ['.text'], [], []
    # MSVC-ABI compilers reference _fltused from any object that uses floating point (the SIMD offset decoders
    # convert through floats); the C runtime defines it and nothing reads it, so the build supplies it as the CRT does
    if '_fltused' in missing:
        missing.remove('_fltused')
        asm += ['.data', '.globl _fltused', '_fltused:', '    .long 0x9875', '.text']
    for s in missing:
        m = re.fullmatch(r'(FUN|DAT|PTR_\w+?|s_\w+?)_([0-9a-fA-F]{9})', s)
        if not m and s not in named:
            bad.append(s)
            continue
        va = int(m.group(2), 16) if m else named[s]
        if not m or m.group(1) == 'FUN':
            asm += [f'.globl {s}', f'{s}:', '    jmpq *0(%rip)', f'    .quad {va:#x}']
            hybrid.append(f'{s}\tthunk\t{va:X}')
        else:
            asm += [f'.globl {s}', f'.set {s}, {va:#x}']
            hybrid.append(f'{s}\tabsolute\t{va:X}')
    if bad:
        sys.exit('unresolvable symbols (name them FUN_/DAT_<va> or define them): ' + ', '.join(bad))
    (OUT / 'hybrid.s').write_text('\n'.join(asm) + '\n')
    subprocess.run(['clang', '--target=x86_64-pc-windows-msvc', '-c', str(OUT / 'hybrid.s'), '-o',
                    str(OUT / 'hybrid.obj')], check=True)
    exports = [f'/export:{s}' for s, _, _, _, _ in funcs]
    subprocess.run(['lld-link', '/dll', '/noentry', '/nodefaultlib', f'/base:{BASE:#x}', '/fixed', '/debug:none',
                    f'/out:{OUT / "oodle_recon.dll"}', *exports, *map(str, objs), str(OUT / 'hybrid.obj')],
                   check=True)
    (OUT / 'oodle_recon.tsv').write_text(''.join(f'{s}\t{va:X}\t{f}\t{r}\t{n}\n' for s, va, f, r, n in funcs))
    (OUT / 'hybrid.tsv').write_text('\n'.join(hybrid) + '\n')
    print(f'{len(funcs)} reconstructed functions, {len(hybrid)} hybrid symbols -> {OUT / "oodle_recon.dll"}')


if __name__ == '__main__':
    main()
