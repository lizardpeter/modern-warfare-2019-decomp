#!/usr/bin/env python3
"""Differential test of the reconstructed Oodle decompressor (src/oodle/) against the game's own oo2core_7_win64.dll.

    python3 tests/differential/oodle/run.py <oo2core_7_win64.dll> <zone.ff|zone.fp> ... [--per-function N]

Both DLLs live in one Unicorn address space (the original at 0x180000000, build/oodle_recon.dll at 0x190000000,
built by tools/recon/build_oodle.py). Inputs are real: every Oodle block of the given zones (and patches) is
decompressed by the original's OodleLZ_Decompress, and on entry to each original function that src/oodle/
reconstructs the machine state is saved (up to N times per function). Each saved state is then run twice from that
entry, once through the original function and once through the reconstruction (its callees that are not
reconstructed yet still run the original code, through the hybrid link), each until it returns to the saved return
address, and the two results are compared: rax (its low bytes, as wide as the return type), the decoder memory, the output and input buffers, the caller's
stack above the shadow space, and the original DLL's writable data (its globals). Any difference fails.
"""
import argparse
import struct
import zlib
import sys
from collections import Counter, defaultdict
from pathlib import Path

import pefile
from unicorn import UC_HOOK_CODE, UcError
from unicorn.x86_const import UC_X86_REG_RAX, UC_X86_REG_RIP, UC_X86_REG_RSP

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools' / 'assets'))
import zone  # noqa: E402
import fastfile_patch  # noqa: E402
from oodle import Oodle, MAX_BLOCK, DECODER_MEMORY_SIZE  # noqa: E402

RECON = ROOT / 'build' / 'oodle_recon.dll'
STEP_LIMIT = 50_000_000


def blocks_of(path):
    b = Path(path).read_bytes()
    if path.endswith('.fp'):
        if len(b) <= fastfile_patch.PATCH_HEADER:
            return
        b = b[fastfile_patch.PATCH_HEADER - zone.HEADER_SIZE:]
    s = zone.stream(b)
    it = zone.blocks(b)
    codec, _ = next(it)
    if codec not in zone.CODEC_OODLE:
        return
    for off, cs, us, _ in it:
        yield s[off:off + cs], us


class Harness:
    def __init__(self, dll):
        self.o = Oodle(dll)
        mu = self.mu = self.o.mu
        pe = pefile.PE(str(RECON))
        base = pe.OPTIONAL_HEADER.ImageBase
        mu.mem_map(base, (pe.OPTIONAL_HEADER.SizeOfImage + 0xFFF) & ~0xFFF)
        mu.mem_write(base, pe.get_memory_mapped_image())
        self.recon = {}
        exports = {e.name.decode(): base + e.address for e in pe.DIRECTORY_ENTRY_EXPORT.symbols}
        for ln in (ROOT / 'build' / 'oodle_recon.tsv').read_text().splitlines():
            sym, va, _, ret, nparams = ln.split('\t')
            self.recon[int(va, 16)] = (sym, exports[sym], int(ret), int(nparams))
        orig = pefile.PE(dll)
        ob = orig.OPTIONAL_HEADER.ImageBase
        # the original's writable sections: its globals
        self.data = [(ob + s.VirtualAddress, s.Misc_VirtualSize) for s in orig.sections
                     if s.Characteristics & 0x80000000]

    def regions(self, rsp, sizes):
        """The memory a call can change: the current block's input and output, the decoder memory, the stack from
        the call's rsp up, and the original DLL's writable data."""
        o = self.o
        n_in, n_out = sizes
        return ([(o.HEAP, n_in), (o.HEAP + MAX_BLOCK, n_out), (o.HEAP + 2 * MAX_BLOCK, DECODER_MEMORY_SIZE),
                 (rsp, o.STACK - 0x1000 + 0x80 - rsp)] + self.data)

    def save(self, rsp, sizes):
        # compressed: the decoder memory and stack are mostly zeros, and thousands of saved calls must fit in memory
        return (self.mu.context_save(),
                [(a, zlib.compress(bytes(self.mu.mem_read(a, n)), 1)) for a, n in self.regions(rsp, sizes)], sizes)

    def restore(self, st):
        ctx, mem, _ = st
        self.mu.context_restore(ctx)
        for a, b in mem:
            self.mu.mem_write(a, zlib.decompress(b))

    def run_from(self, st, target, ret, rsp, returns_value=8, nparams=4):
        """Run from a saved entry state at `target` until it returns; the result to compare."""
        self.restore(st)
        # return to a stop address of our own: Unicorn's `until` does not stop inside code it translated earlier
        self.mu.mem_write(rsp, struct.pack('<Q', self.o.RET))
        self.mu.reg_write(UC_X86_REG_RIP, target)
        try:
            self.mu.emu_start(target, self.o.RET, count=STEP_LIMIT)
        except UcError as e:
            return ('fault', str(e))
        if self.mu.reg_read(UC_X86_REG_RIP) != self.o.RET:
            return ('no return', hex(self.mu.reg_read(UC_X86_REG_RIP)))
        # the caller's stack from above the return address and shadow space
        # only the return type's bytes of rax are defined
        out = [self.mu.reg_read(UC_X86_REG_RAX) & ((1 << 8 * returns_value) - 1) if returns_value else None]
        for a, n in self.regions(rsp, st[2]):
            if a == rsp:
                # the return address, then the parameters' slots (home space and stack arguments): the callee's to use
                skip = 8 + 8 * max(4, nparams)
                a, n = rsp + skip, n - skip
            out.append(bytes(self.mu.mem_read(a, n)))
        return tuple(out)


def describe(want, got):
    if want[0] in ('fault', 'no return') or got[0] in ('fault', 'no return'):
        # a fault or a missing return carries its reason in [1]; otherwise [0] is rax
        show = lambda r: r[:2] if r[0] in ('fault', 'no return') else f'rax {r[0]:#x}' if isinstance(r[0], int) else 'void'
        return f'original {show(want)}, reconstruction {show(got)}'
    names = ['rax', 'input', 'output', 'decoder memory', 'stack'] + [f'data {i}' for i in range(len(want) - 5)]
    for n, x, y in zip(names, want, got):
        if x != y:
            if isinstance(x, int):
                return f'{n}: {x:#x} vs {y:#x}'
            i = next(k for k in range(len(x)) if x[k] != y[k])
            return f'{n} at +{i:#x}: {x[i:i + 8].hex()} vs {y[i:i + 8].hex()}'
    return 'none'


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('dll')
    ap.add_argument('zones', nargs='+')
    ap.add_argument('--per-function', type=int, default=20)
    ap.add_argument('--blocks', type=int, default=0, help='stop after this many blocks (0: all)')
    ap.add_argument('--verbose', action='store_true')
    a = ap.parse_args()
    h = Harness(a.dll)
    mu = h.mu
    saved = defaultdict(list)
    want = set(h.recon)

    def on_entry(uc, addr, size, _):
        nonlocal current
        if addr in want and len(saved[addr]) < a.per_function:
            rsp = uc.reg_read(UC_X86_REG_RSP)
            ret = struct.unpack('<Q', uc.mem_read(rsp, 8))[0]
            saved[addr].append((h.save(rsp, current), ret, rsp))
            if len(saved[addr]) >= a.per_function:
                want.discard(addr)
    hooks = [mu.hook_add(UC_HOOK_CODE, on_entry, begin=va, end=va) for va in h.recon]
    n = 0
    current = (0, 0)
    for z in a.zones:
        for src, us in blocks_of(z):
            if not want or (a.blocks and n >= a.blocks):
                break
            current = (len(src), us)
            h.o.decompress(src, us)
            n += 1
    for hk in hooks:
        mu.hook_del(hk)
    print(f'{n} blocks decompressed by the original; states saved for {sum(len(v) for v in saved.values())} calls')
    failed = Counter()
    for va, (sym, rec, value, nparams) in sorted(h.recon.items()):
        states = saved.get(va, [])
        if not states:
            print(f'  {va:X}  {sym}: untestable (not reached by these blocks)')
            continue
        bad = 0
        for st, ret, rsp in states:
            want_r = h.run_from(st, va, ret, rsp, value, nparams)
            got_r = h.run_from(st, rec, ret, rsp, value, nparams)
            if want_r != got_r or want_r[0] in ('fault', 'no return'):
                if bad == 0 and a.verbose:
                    print('    first difference:', describe(want_r, got_r))
                bad += 1
        failed[sym] = bad
        print(f'  {va:X}  {sym}: {len(states) - bad}/{len(states)} calls identical')
    sys.exit(1 if any(failed.values()) else 0)


if __name__ == '__main__':
    main()
