#!/usr/bin/env python3
"""Load a zone with the translated loaders: TU67's decompiled C, compiled to Python (docs/assets/loader-translation.md).

    python3 tools/assets/loaders/load.py <zone.ff> <oo2core_7_win64.dll> [--fp <zone.fp>]

Everything that reads the zone is the game's own code as Ghidra decompiled it (analysis/ModernWarfare_TU67/
pseudocode), run with the decompiler's types; only the stand-ins in stand_ins.py are Python, the same ones the
emulator check uses. Memory uses the emulator's addresses so the two compare byte for byte (tests/assets/
loaders_check.py).

Needs only the game's data files: memory starts zeroed. The loaders read no value from the exe image before writing
it, except bytes that are zero there (tests/assets/loaders_check.py verifies this on every zone it checks).
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import stand_ins as S  # noqa: E402
from c_model import Mem  # noqa: E402
from compiler import Machine  # noqa: E402
from source import pseudocode, recorded_types  # noqa: E402

_SOURCE = None


class ZoneLoad:
    def __init__(self, data, header, mem=None, generated=True):
        global _SOURCE
        if _SOURCE is None and not generated:
            _SOURCE = (pseudocode(), recorded_types())
        src, rec = _SOURCE if not generated else (None, None)
        self.mem = mem if mem is not None else Mem()
        self.data, self.pos = data, 0
        self.types = S.asset_types()
        self.strings, self.assets = [], []
        self.pool = S.POOL + 0x1000
        sizes = struct.unpack_from('<8Q', header, 0x30)
        blocks, addr = [], S.BLOCKS
        for size in sizes:
            blocks.append((addr, size))
            addr += (size + 0x10000 + 0xFFFF) & ~0xFFFF
        self.blocks = blocks
        table = self.pool
        self.pool += 0x100
        self.mem.write(table, b''.join(struct.pack('<QQ', a, s) for a, s in blocks))
        # startup state 142DF1600 sets from the exe's table (stand_ins.py): the blocks with an offset tracker
        for block, slot in S.TRACKED_BLOCKS.items():
            self.mem.write(S.TRACKER_POINTERS + 8 * block, struct.pack('<Q', S.TRACKER_BUFFERS + slot * S.TRACKER_SIZE))
        self.command_buffer, self.command_list = self.pool, self.pool + S.COMMAND_BUFFER_SIZE
        self.mem.write(S.COMMAND_BUFFER_VARS, struct.pack('<QIIIIQ', self.command_buffer, S.COMMAND_BUFFER_SIZE,
                                                          0, 0, 0, self.command_list))
        self.pool += S.COMMAND_BUFFER_SIZE + 0x400 * 16
        hooks = {S.READ: self._read, S.ADD_ASSET: self._add, S.SL_GET_STRING: self._sl, S.MEMCPY: self._memcpy,
                 0x142EA58B0: self._xmodelsurfs}
        self.compact_surfaces = {}   # address of a 0xC0 surface record -> (layout, address of its 0xD0 form)
        for a in S.CANCEL_CHECKS + tuple(S.SKIPPED):
            hooks[a] = lambda m, args: 0
        for a, t in S.WRAPPERS.items():
            hooks[a] = lambda m, args, t=t: self._wrapper(t, args)
        if generated:
            # the generated reader (analysis/<build>/assets/loaders_gen.py, written by generate.py)
            import importlib.util
            from runtime import Runtime
            spec = importlib.util.spec_from_file_location('loaders_gen', S.ROOT / 'analysis' / 'ModernWarfare_TU67' /
                                                          'assets' / 'loaders_gen.py')
            gen = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(gen)
            rt = Runtime(self.mem, gen.FUNCS, hooks)
            gen.bind(rt, hooks)
            self.machine = rt
            self._call = lambda va, args: gen.FUNCS[va](*args)
        else:
            # the reference: the same C compiled to closures at run time (compiler.py)
            self.machine = Machine(self.mem, src.get, hooks, rec)
            self._call = self.machine.call
        self._call(S.INIT_STREAMS, [table])
        self._call(S.RESET_TRACKERS, [])

    # --- stand-ins (stand_ins.py) ---
    def _read(self, m, args):
        dst, n = args[0], args[1]
        if self.pos + n > len(self.data):
            raise EOFError(f'read of {n:#x} at {self.pos:#x} passes the end of the zone ({len(self.data):#x})')
        self.mem.write(dst, self.data[self.pos:self.pos + n])
        self.pos += n
        return 0

    def _copy(self, typ, header):
        size = self.types[typ][1]
        self.pool = (self.pool + 15) & ~15
        c = self.pool
        self.mem.write(c, self.mem.read(header, size))
        self.pool += size
        self.assets.append((typ, c, self.pos))
        return c

    def _add(self, m, args):
        return self._copy(args[0] & 0xFFFFFFFF, struct.unpack('<Q', self.mem.read(args[1], 8))[0])

    def _wrapper(self, t, args):
        pp = args[0]
        self.mem.write(pp, struct.pack('<Q', self._copy(t, struct.unpack('<Q', self.mem.read(pp, 8))[0])))
        return 0

    def _sl(self, m, args):
        p = args[0]
        s = bytearray()
        while (c := self.mem.read(p + len(s), 1)[0]) != 0:
            s.append(c)
        self.strings.append(s.decode('latin-1'))
        return len(self.strings)

    # --- replaced loaders (stand_ins.REPLACED) ---
    def _q(self, a):
        return struct.unpack('<Q', self.mem.read(a, 8))[0]

    def _setq(self, a, v):
        self.mem.write(a, struct.pack('<Q', v & 0xFFFFFFFFFFFFFFFF))

    def surface_layout(self, at):
        """The layout of the surface record at stream offset `at` (docs/assets/layouts.md, measured): 'D0' as the
        exes read, 'C0-hash12' (hash at +0x0C) or 'C0-hash16' (hash at +0x10, pointers 0x10 earlier than D0's)."""
        if struct.unpack_from('<I', self.data, at + 0x0C)[0]:
            return 'C0-hash12'
        if struct.unpack_from('<q', self.data, at + 0x48)[0] == -2:
            return 'C0-hash16'
        return 'D0'

    def _expand(self, layout, c):
        """A 0xC0 surface as the 0xD0 one the loaders read: the same fields at the 0xD0 offsets. The stream offsets
        (0xD0 +0x28..+0x57) are left -1: a compact surface interleaves its vertex streams (docs/assets/models.md), read
        from the 0xC0 record itself."""
        d = bytearray(0xD0)
        d[0x28:0x58] = b'\xff' * 0x30
        d[0x58:0xD0] = c[0x48:0xC0]                  # pointers, flags, bounds: all 0x10 later
        if layout == 'C0-hash12':
            d[0x00:0x0C] = c[0x00:0x0C]
            d[0x10:0x14] = c[0x0C:0x10]              # hash
            d[0x14:0x1C] = c[0x10:0x18]              # influence counts, 1..4 bones
            d[0x24:0x28] = c[0x20:0x24]              # influence byte size
        else:
            d[0x00:0x1C] = c[0x00:0x1C]
            d[0x24:0x28] = c[0x24:0x28]
        return bytes(d)

    def _xmodelsurfs(self, m, args):
        """Load_XModelSurfs 142EA58B0, transcribed from its pseudocode; only the read of the surface array differs,
        and only for surfaces stored in a 0xC0 layout."""
        call = self._call
        param_1 = args[0] & 0xFFFFFFFF
        CUR, NAME, SURF, SUB, SUBCUR, BLK = 0x14BCEA7E0, 0x14BCE7800, 0x14BCEAB20, 0x14BCEAB18, 0x14BCEAB10, 0x153607170
        call(0x142DF1930, [])
        call(0x143760AE0, [param_1, self._q(CUR), 0x60])
        call(0x1437606D0, [5])
        u2 = self._q(NAME)
        self._setq(NAME, self._q(CUR))
        call(0x142E45CC0, [1])
        u3, p4 = self._q(SURF), self._q(CUR)
        self._setq(NAME, u2)
        if self._q(p4 + 8):
            call(0x142DF1380, [0xF])
            blk = self._q(BLK)
            self._setq(p4 + 8, blk)
            self._setq(SURF, blk)
            n = struct.unpack('<H', self.mem.read(self._q(CUR) + 0x38, 2))[0]
            layout = self.surface_layout(self.pos) if n else 'D0'
            if layout == 'D0':
                call(0x143760AE0, [0, blk, n * 0xD0])
                p = self._q(SURF)
                for _ in range(n):
                    self._setq(SURF, p)
                    call(0x142EA5CF0, [1])
                    p += 0xD0
            else:
                # the block keeps the 0xC0 records as stored, so offsets into it (later pointers) still resolve; each
                # record is loaded through a 0xD0 copy outside the block, whose pointers are then copied back
                at = self.pos
                call(0x143760AE0, [0, blk, n * 0xC0])
                for i in range(n):
                    rec, c = blk + 0xC0 * i, self.data[at + 0xC0 * i: at + 0xC0 * (i + 1)]
                    self.pool = (self.pool + 15) & ~15
                    full, self.pool = self.pool, self.pool + 0xD0
                    self.mem.write(full, self._expand(layout, c))
                    self._setq(SURF, full)
                    call(0x142EA5CF0, [1])
                    self.mem.write(rec + 0x48, self.mem.read(full + 0x58, 0x78))
                    self.compact_surfaces[rec] = (layout, full)
        p4 = self._q(CUR)
        l1 = self._q(p4 + 0x30)
        self._setq(SURF, u3)
        if l1:
            if l1 == 0xFFFFFFFFFFFFFFFF:
                call(0x142DF2230, [])
            elif l1 != 0xFFFFFFFFFFFFFFFE:
                call(0x142DFEFA0, [p4 + 0x30])
                l1 = None
            if l1 is not None:
                u3 = self._q(SUB)
                call(0x142DF1380, [7])
                blk = self._q(BLK)
                self._setq(p4 + 0x30, blk)
                self._setq(SUB, blk)
                call(0x143760AE0, [0, blk, 0x10])
                u2 = self._q(SUBCUR)
                self._setq(SUBCUR, self._q(SUB))
                call(0x142EA60F0, [1])
                self._setq(SUBCUR, u2)
                self._setq(SUB, u3)
                if l1 == 0xFFFFFFFFFFFFFFFF:
                    call(0x142DF1F60, [])
        call(0x143760620, [])
        call(0x142DF1700, [])
        return 0

    def _memcpy(self, m, args):
        d, s, n = args[:3]
        self.mem.write(d, self.mem.read(s, n))
        return d

    def load(self):
        dst = self.pool
        self.pool += 0x100
        return self._call(S.LOAD_ASSET_LIST, [0, dst, 0, 0])

    def name(self, header):
        p = struct.unpack('<Q', self.mem.read(header, 8))[0]
        b = self.mem.read(p, 256)
        return b.split(b'\0')[0].decode('latin-1') if p and b'\0' in b else None


def main():
    import argparse
    import time
    import zone
    from oodle import Oodle
    ap = argparse.ArgumentParser()
    ap.add_argument('zone')
    ap.add_argument('oodle')
    ap.add_argument('--fp')
    ap.add_argument('--all', action='store_true')
    a = ap.parse_args()
    ff = Path(a.zone).read_bytes()
    o = Oodle(a.oodle)
    if a.fp:
        import fastfile_patch
        fp = Path(a.fp).read_bytes()
        header, data = fastfile_patch.patch_header(fp)[1], fastfile_patch.patched(ff, fp, o)
    else:
        header, data = ff[:zone.HEADER_SIZE], zone.decompress(ff, o)
    t = time.time()
    z = ZoneLoad(data, header)
    z.load()
    print(f'{len(z.strings)} script strings, {len(z.assets)} assets, stream at {z.pos:#x} of {len(data):#x}, '
          f'{time.time() - t:.1f} s')
    for i, (typ, h, end) in enumerate(z.assets if a.all else z.assets[:40]):
        print(f'{i:5d}\t{z.types[typ][0]}\t{z.name(h)}\t{end:#x}')


if __name__ == '__main__':
    main()
