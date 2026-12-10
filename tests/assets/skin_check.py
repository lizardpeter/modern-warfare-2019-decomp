#!/usr/bin/env python3
"""Check tools/assets/skin.py's calc_non_root_bones against TU67's own CalcSkelNonRootBones (1440A6AC0).

    python3 tests/assets/skin_check.py <ModernWarfare_TU67.exe (unpacked)> <zone.ff> <oo2core_7_win64.dll> [--fp F]

For every xmodel of the zone: a local pose (its base pose with deterministic random rotations and offsets added),
random root matrices, every non-root calc bit set; once with no worldCtrl bits and once with a random tenth of them
set. The game's function runs in the emulator on that pose (a DSkel whose `mat` is the array) and its result must
equal calc_non_root_bones's bit for bit.

Then CalcSkelRootBonesWithParent (1440A72C0) on every model's roots, attached to a random parent bone: without and
with an attachment offset and rotation, with and without worldCtrl and control bits.

Then the whole base skeleton: DObjCalcBaseSkel (1440A7F20) on a DObj of one model, and of each model with the next
(two models, neither attached to the other), every part bit set, no duplicate parts or client bones. It must equal,
model by model, skin.py's base_pose, calc_root_bones and calc_non_root_bones.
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
CALC_SKEL_ROOT_BONES_WITH_PARENT = 0x1440A72C0
CALC_SKEL_ROOT_BONES_NO_PARENT = 0x1440A71F0
DOBJ_CALC_BASE_SKEL = 0x1440A7F20
XMODEL_NAME_MAP = 0x1440EE990   # builds a DObj's XModelNameMap (models, numModels, map, clientBase, withClientBones)
SL_TABLE = 0x153C5F608   # the script-string table pointer 143BC0E60 reads (DObjGetDuplicateParts' lookup)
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
        for world_share, control_share in ((0.0, 0.0), (0.1, 0.0), (0.0, 0.3), (0.1, 0.3)):
            local = pose(model, rng)
            non_root = range(nr, nb)
            world = [b for b in non_root if rng.random() < world_share]
            control = [b for b in non_root if rng.random() < control_share]
            calc_b, world_b, ctrl_b = bits(non_root), bits(world), bits(control)
            mu.mem_write(mats_at, local.tobytes())
            mu.mem_write(skel_at, b"\0" * 0x88 + struct.pack("<Q", mats_at))
            mu.mem_write(calc_at, calc_b)
            mu.mem_write(ctrl_at, ctrl_b)
            mu.mem_write(world_at, world_b)
            emu.call(CALC_SKEL_NON_ROOT_BONES, h, skel_at, nr, calc_at, ctrl_at, world_at)
            want = np.frombuffer(read(mats_at, 0x20 * nb), dtype=F32).reshape(-1, 8)
            got = skin.calc_non_root_bones(model, local.copy(), nr, calc_b, world_b if world else None,
                                           ctrl_b if control else None)
            checked += 1
            if want.tobytes() != got.tobytes():
                failed += 1
                if failed <= 10:
                    bad = np.nonzero((want.view(np.uint32) != got.view(np.uint32)).any(1))[0]
                    print(f"{emu.name(h)} (worldCtrl {len(world)}, control {len(control)}): {len(bad)} of {nb} bones differ, first {bad[0]}: "
                          f"game {want[bad[0]]} ours {got[bad[0]]}")
    print(f"{models} models, {checked} poses, {failed} differ")

    # roots without a parent (CalcSkelRootBonesNoParentOrDuplicate, out of line in DObjCalcSkel)
    roots_checked = roots_failed = 0
    for t, h, _ in emu.assets:
        if emu.types[t][0] != "xmodel":
            continue
        model = skin.read_model(read, h)
        if model.num_roots == 0:
            continue
        local = pose(model, rng)
        mu.mem_write(mats_at, local.tobytes())
        mu.mem_write(skel_at, b"\0" * 0x88 + struct.pack("<Q", mats_at))
        mu.mem_write(calc_at, bits(range(model.num_roots)))
        emu.call(CALC_SKEL_ROOT_BONES_NO_PARENT, h, skel_at, 0, calc_at)
        want = np.frombuffer(read(mats_at, 0x20 * model.num_bones), dtype=F32).reshape(-1, 8)
        got = local.copy()
        skin.calc_root_bones(model, got, 0)
        roots_checked += 1
        if want.tobytes() != got.tobytes():
            roots_failed += 1
            if roots_failed <= 10:
                print(f"{emu.name(h)}: roots differ: game {want[0]} ours {got[0]}")
    print(f"{roots_checked} root sets without a parent, {roots_failed} differ")

    # roots attached to a parent bone: bone 0 the DSkel's first matrix (the control path's frame), bone 1 the
    # parent, the model's bones after them
    off_at, rot_at = scratch + 0x10400, scratch + 0x10500
    attached = attached_failed = 0

    def unit_quat():
        q = rng.normal(size=4).astype(F32)
        return q / np.linalg.norm(q).astype(F32)

    for t, h, _ in emu.assets:
        if emu.types[t][0] != "xmodel":
            continue
        model = skin.read_model(read, h)
        nr = model.num_roots
        if nr == 0 or model.num_bones + 2 > 250:
            continue
        for attach in (False, True):
            for world_share, control_share in ((0.0, 0.0), (0.5, 0.0), (0.0, 0.5), (0.3, 0.5)):
                head = np.zeros((2, 8), F32)
                for row in head:
                    row[:4] = unit_quat()
                    row[4:7] = rng.uniform(-50, 50, 3).astype(F32)
                    row[7] = F32(2.0)
                mats = np.vstack([head, pose(model, rng)])
                roots = range(2, 2 + nr)
                world = [b for b in roots if rng.random() < world_share]
                control = [b for b in roots if rng.random() < control_share]
                calc_b, world_b, ctrl_b = bits(roots), bits(world), bits(control)
                offset = rng.uniform(-10, 10, 3).astype(F32)
                rotation = unit_quat()
                mu.mem_write(mats_at, mats.tobytes())
                mu.mem_write(skel_at, b"\0" * 0x88 + struct.pack("<Q", mats_at))
                mu.mem_write(calc_at, calc_b)
                mu.mem_write(ctrl_at, ctrl_b)
                mu.mem_write(world_at, world_b)
                mu.mem_write(off_at, offset.tobytes())
                mu.mem_write(rot_at, rotation.tobytes())
                emu.call(CALC_SKEL_ROOT_BONES_WITH_PARENT, h, skel_at, 2, 1, int(attach), off_at, rot_at,
                         calc_at, ctrl_at, world_at)
                want = np.frombuffer(read(mats_at, 0x20 * len(mats)), dtype=F32).reshape(-1, 8)
                got = skin.calc_root_bones_with_parent(model, mats.copy(), 2, 1, calc_b, world_b if world else None,
                                                       offset if attach else None, rotation if attach else None,
                                                       ctrl_b if control else None)
                attached += 1
                if want.tobytes() != got.tobytes():
                    attached_failed += 1
                    if attached_failed <= 10:
                        bad = np.nonzero((want.view(np.uint32) != got.view(np.uint32)).any(1))[0]
                        print(f"{emu.name(h)} attached (offset {attach}, worldCtrl {len(world)}, control "
                              f"{len(control)}): {len(bad)} bones differ, first {bad[0]}: game {want[bad[0]]} "
                              f"ours {got[bad[0]]}")
    print(f"{attached} attached poses, {attached_failed} differ")

    # the whole base skeleton, on real DObjs
    dup_at, obj_at, base_mats_at = scratch + 0x11000, scratch + 0x12000, scratch + 0x13000
    mu.mem_write(dup_at, b"\0" * 0x800)
    mu.mem_write(SL_TABLE, struct.pack("<Q", dup_at - 8 - 20))   # string 1 -> dup_at: an empty DObjDuplicateParts
    xmodels = [(h, skin.read_model(read, h)) for t, h, _ in emu.assets if emu.types[t][0] == "xmodel"]
    xmodels = [(h, m) for h, m in xmodels if m.num_bones > 0]
    groups = [[x] for x in xmodels] + [[xmodels[i], xmodels[i + 1]] for i in range(len(xmodels) - 1)]
    objs = obj_failed = map_failed = names_checked = 0
    map_at = scratch + 0x18000
    for g in groups:
        total = sum(m.num_bones for _, m in g)
        if total > 250:
            continue
        objs += 1
        n = len(g)
        models_at = obj_at + 0x200
        obj = bytearray(0x150)
        struct.pack_into("<I", obj, 0x08, 1)                    # duplicateParts: script string 1
        obj[0x0F], obj[0x10] = n, total                          # numModels, numBones
        struct.pack_into("<QQQ", obj, 0xF0, models_at, obj_at + 0x300, obj_at + 0x400)   # models, offsets, quats
        mu.mem_write(obj_at, bytes(obj) + b"\0" * 0x400)
        mu.mem_write(models_at, b"".join(struct.pack("<Q", h) for h, _ in g) + b"\xff" * n)   # no parent slots
        mu.mem_write(base_mats_at, b"\0" * 0x20 * total)
        # the name map: every bone name of the DObj looked up in the game's table, as XAnimGetAnimMap does
        emu.call(XMODEL_NAME_MAP, models_at, n, map_at, 0, 0)
        table = read(map_at, 0x3010)
        ours = skin.name_map([skin.bone_name_ids(read, h) for h, _ in g])
        for name, index in ours.items():
            k = (name * -7) & 0x3FF
            while struct.unpack_from("<I", table, 4 * k)[0] not in (name, 0):
                k = (k + 1) & 0x3FF
            game = struct.unpack_from("<H", table, 0x1000 + 2 * k)[0] \
                if struct.unpack_from("<I", table, 4 * k)[0] == name else None
            if game != index:
                map_failed += 1
                if map_failed <= 10:
                    print(f"DObj {[emu.name(h) for h, _ in g]}: bone name {name} maps to {game}, ours {index}")
        names_checked += len(ours)
        part = bits(range(total))
        mu.mem_write(calc_at, part)
        emu.call(DOBJ_CALC_BASE_SKEL, obj_at, base_mats_at, calc_at)
        want = np.frombuffer(read(base_mats_at, 0x20 * total), dtype=F32).reshape(-1, 8)
        got, at = np.zeros((total, 8), F32), 0
        for _, m in g:
            got[at:at + m.num_bones] = skin.base_pose(m)
            skin.calc_root_bones(m, got, at)
            skin.calc_non_root_bones(m, got, at + m.num_roots, part)
            at += m.num_bones
        if want.tobytes() != got.tobytes():
            obj_failed += 1
            if obj_failed <= 10:
                bad = np.nonzero((want.view(np.uint32) != got.view(np.uint32)).any(1))[0]
                print(f"DObj {[emu.name(h) for h, _ in g]}: {len(bad)} of {total} bones differ, first {bad[0]}: "
                      f"game {want[bad[0]]} ours {got[bad[0]]}")
    print(f"{objs} DObjs (single models and pairs), {obj_failed} differ")
    print(f"name maps: {names_checked} bone names, {map_failed} differ")
    sys.exit(1 if failed or roots_failed or attached_failed or obj_failed or map_failed else 0)


if __name__ == "__main__":
    main()
