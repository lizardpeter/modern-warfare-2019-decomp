#!/usr/bin/env python3
"""Check tools/assets/skin.py's calc_non_root_bones against TU67's own CalcSkelNonRootBones (1440A6AC0).

    python3 tests/assets/skin_check.py <ModernWarfare_TU67.exe (unpacked)> <zone.ff> <oo2core_7_win64.dll> [--fp F]

For every xmodel of the zone: a local pose (its base pose with deterministic random rotations and offsets added),
random root matrices, every non-root calc bit set; once with no worldCtrl bits and once with a random tenth of them
set. The game's function runs in the emulator on that pose (a DSkel whose `mat` is the array) and its result must
equal calc_non_root_bones's bit for bit.
"""
import argparse
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import skin  # noqa: E402
import zone  # noqa: E402
import zone_emu  # noqa: E402
from oodle import Oodle  # noqa: E402

CALC_SKEL_NON_ROOT_BONES = 0x1440A6AC0
F32 = np.float32


def bits(indices):
    words = [0] * 8
    for i in indices:
        words[i >> 5] |= 0x80000000 >> (i & 31)
    return struct.pack("<8I", *words)


def pose(model, rng):
    """Local pose: base pose plus noise; roots random unit rotations with transWeight 2."""
    m = skin.base_pose(model)
    nr, nb = model.num_roots, model.num_bones
    m[nr:, :4] += rng.uniform(-0.3, 0.3, (nb - nr, 4)).astype(F32)
    m[nr:, 4:7] = rng.uniform(-5, 5, (nb - nr, 3)).astype(F32)
    q = rng.normal(size=(nr, 4)).astype(F32)
    m[:nr, :4] = q / np.linalg.norm(q, axis=1, keepdims=True).astype(F32)
    m[:nr, 4:7] = rng.uniform(-50, 50, (nr, 3)).astype(F32)
    m[:nr, 7] = F32(2.0)
    return m


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("exe")
    ap.add_argument("zone")
    ap.add_argument("oodle")
    ap.add_argument("--fp")
    a = ap.parse_args()
    ff = Path(a.zone).read_bytes()
    o = Oodle(a.oodle)
    if a.fp:
        import fastfile_patch
        fp = Path(a.fp).read_bytes()
        header, data = fastfile_patch.patch_header(fp)[1], fastfile_patch.patched(ff, fp, o)
    else:
        header, data = ff[:zone.HEADER_SIZE], zone.decompress(ff, o)
    emu = zone_emu.ZoneEmu(a.exe, data, header)
    emu.load()
    emu.run_constant_initializers()
    mu = emu.mu
    scratch = emu.pool = (emu.pool + 0xFFF) & ~0xFFF
    emu.pool += 0x20000
    mats_at, skel_at, calc_at, ctrl_at, world_at = scratch, scratch + 0x10000, scratch + 0x10100, \
        scratch + 0x10200, scratch + 0x10300
    read = lambda p, n: bytes(mu.mem_read(p, n))
    rng = np.random.default_rng(67)
    models = checked = failed = 0
    for t, h, _ in emu.assets:
        if emu.types[t][0] != "xmodel":
            continue
        model = skin.read_model(read, h)
        nb, nr = model.num_bones, model.num_roots
        if nb <= nr:
            continue
        models += 1
        for world_share in (0.0, 0.1):
            local = pose(model, rng)
            non_root = range(nr, nb)
            world = [b for b in non_root if rng.random() < world_share]
            calc_b, world_b = bits(non_root), bits(world)
            mu.mem_write(mats_at, local.tobytes())
            mu.mem_write(skel_at, b"\0" * 0x88 + struct.pack("<Q", mats_at))
            mu.mem_write(calc_at, calc_b)
            mu.mem_write(ctrl_at, bits([]))
            mu.mem_write(world_at, world_b)
            emu.call(CALC_SKEL_NON_ROOT_BONES, h, skel_at, nr, calc_at, ctrl_at, world_at)
            want = np.frombuffer(read(mats_at, 0x20 * nb), dtype=F32).reshape(-1, 8)
            got = skin.calc_non_root_bones(model, local.copy(), nr, calc_b, world_b if world else None)
            checked += 1
            if want.tobytes() != got.tobytes():
                failed += 1
                if failed <= 10:
                    bad = np.nonzero((want.view(np.uint32) != got.view(np.uint32)).any(1))[0]
                    print(f"{emu.name(h)} (worldCtrl {len(world)}): {len(bad)} of {nb} bones differ, first {bad[0]}: "
                          f"game {want[bad[0]]} ours {got[bad[0]]}")
    print(f"{models} models, {checked} poses, {failed} differ")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
