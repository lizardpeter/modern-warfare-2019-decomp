#!/usr/bin/env python3
"""Check how TU67 evaluates an XAnimTree into a DObj's local matrices (DObjCalcAnim, 144102B70).

    python3 tests/assets/xanim_tree_check.py <ModernWarfare_TU67.exe (unpacked)> <zone.ff> <oo2core_7_win64.dll>
        [--fp F] [--pairs N]

For pairs of an xmodel and an animation of the zone that share bone names, a DObj of the one model is given a tree
built by hand in the layout TU67's code reads (docs/assets/animations.md 5): a root parent XAnimInfo with one leaf
child at weight 1, and then for parent flags 0, 0x20 and 0x8000 one child at 0.3 and two children whose weights add
up to 1, to less than 0.999 and to more. The game's DObjCalcAnimUseStack (1440A7C90) evaluates it; the result must
equal, bit for bit: xanim.calc_parent into zeroed matrices through skin.anim_to_model, then the base pose
(skin.base_pose) for every bone the animation did not write.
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
import xanim  # noqa: E402
import zone  # noqa: E402
import zone_emu  # noqa: E402
from oodle import Oodle  # noqa: E402

DOBJ_CALC_ANIM_USE_STACK = 0x1440A7C90   # (dobj, partBits, 0)
DOBJ_CALC_SKEL = 0x1440A83B0             # (dobj, partBits): the tree, then every posing step, in place in the DSkel
G_XANIM_INFO = 0x1558B05A0               # pointer to the 0x50-byte XAnimInfo entries (1440E90B0)
SL_TABLE = 0x153C5F608
F32 = np.float32
INFO = 0x50


def bits(indices):
    words = [0] * 8
    for i in indices:
        words[i >> 5] |= 0x80000000 >> (i & 31)
    return struct.pack("<8I", *words)


def info(first_child=0, next_sibling=0, parent=0, weight=0.0, anim_to_model=0, parts=0, time=0.0, anim_index=0,
         flags=None):
    b = bytearray(INFO)
    struct.pack_into("<H", b, 0x06, anim_index)
    struct.pack_into("<H", b, 0x0A, next_sibling)
    struct.pack_into("<H", b, 0x0C, first_child)
    struct.pack_into("<H", b, 0x0E, parent)
    struct.pack_into("<QQf", b, 0x18, anim_to_model, parts, time)
    struct.pack_into("<f", b, 0x3C, weight)
    if flags is not None:
        struct.pack_into("<I", b, 0x20, flags)                  # a parent's flags share the parts' slot
    return bytes(b)


def flatten(root):
    """XAnimInfo entries (index 1 = root) for an xanim.Node tree, depth first."""
    order = []

    def visit(n, parent):
        order.append((n, parent))
        me = len(order)
        for c in n.children:
            visit(c, me)
    visit(root, 0)
    index = {id(n): i + 1 for i, (n, _) in enumerate(order)}
    out = []
    for n, parent in order:
        sib = 0
        if parent:
            kids = order[parent - 1][0].children
            k = next(i for i, c in enumerate(kids) if c is n)
            sib = index[id(kids[k + 1])] if k + 1 < len(kids) else 0
        if n.anim is not None:
            out.append(info(next_sibling=sib, parent=parent, weight=n.weight, anim_to_model=n.a2m_at,
                            parts=n.parts, time=n.t, anim_index=index[id(n)]))
        else:
            out.append(info(first_child=index[id(n.children[0])] if n.children else 0, next_sibling=sib,
                            parent=parent, weight=n.weight, flags=n.flags, anim_index=index[id(n)]))
    return out


def driven_by(node):
    """The bones a tree writes: a node with no ordinary child plays none of its additive ones."""
    if node.anim is not None:
        return {i for i in node.anim_to_model if i != 0xFF}
    if not node.children or node.children[0].flagged(0x210):
        return set()
    return set().union(*(driven_by(c) for c in node.children))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("exe")
    ap.add_argument("zone")
    ap.add_argument("oodle")
    ap.add_argument("--fp")
    ap.add_argument("--pairs", type=int, default=200)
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
    read = lambda p, n: bytes(mu.mem_read(p, n))
    rng = np.random.default_rng(1)

    scratch = emu.pool = (emu.pool + 0xFFF) & ~0xFFF
    emu.pool += 0x20000
    infos_at, xanims_at, tree_at, obj_at = scratch, scratch + 0x1000, scratch + 0x2000, scratch + 0x3000
    dup_at, part_at, mats_at, a2m_at = scratch + 0x4000, scratch + 0x4800, scratch + 0x5000, scratch + 0x8000
    mu.mem_write(G_XANIM_INFO, struct.pack("<Q", infos_at))
    mu.mem_write(dup_at, b"\0" * 0x800)
    mu.mem_write(SL_TABLE, struct.pack("<Q", dup_at - 8 - 20))   # string 1 -> an empty DObjDuplicateParts
    mu.mem_write(xanims_at, b"\0" * 0x1000)                       # XAnim_s: every node type 0, no LODs

    models = [(h, skin.read_model(read, h)) for t, h, _ in emu.assets if emu.types[t][0] == "xmodel"]
    models = [(h, m, skin.bone_name_ids(read, h)) for h, m in models if 0 < m.num_bones <= 250]
    anims = [(h, xanim.read_xanim(read, h)) for t, h, _ in emu.assets if emu.types[t][0] == "xanim"]
    pairs = []
    for ha, an in anims:
        names = set(an.names)
        best = max(models, key=lambda x: len(names & set(x[2])), default=None)
        if best and names & set(best[2]):
            pairs.append((best, (ha, an)))
    pairs = pairs[: a.pairs]
    print(f"{len(models)} models, {len(anims)} animations, {len(pairs)} pairs")

    checked = failed = skeletons = skel_failed = attached_checked = attached_failed = 0

    def attached(n_checked, n_failed, hm, model, mnames, ha, an, t, entries):
        """Two models in one DObj, the second either free or under a random bone of the first (attached with an
        offset and rotation, or not), with random worldCtrl and control bits; the tree drives both through the
        DObj-wide name map. DObjCalcSkel against skin.py's steps in the order 1440A83B0 runs them."""
        others = [x for x in models if x[0] != hm and 0 < x[1].num_bones <= 250 - model.num_bones]
        if not others:
            return n_checked, n_failed
        hb, mb, nb_names = others[int(rng.integers(len(others)))]
        na, nbb = model.num_bones, mb.num_bones
        total = na + nbb
        for slot_kind in ("free", "parent", "attached"):
            slot = 0xFF if slot_kind == "free" else int(rng.integers(na))
            offset = rng.uniform(-10, 10, 3).astype(F32)
            q = rng.normal(size=4).astype(F32)
            rotation = q / np.linalg.norm(q).astype(F32)
            control = [b for b in range(total) if rng.random() < 0.2]
            world = [b for b in range(total) if rng.random() < 0.1]
            names = skin.name_map([mnames, nb_names])
            a2m = skin.anim_to_model(an.names, names)
            rec = bytearray(0x24 + 2 * 256)
            rec[:0x20] = bits(i for i in a2m if i != 0xFF)
            struct.pack_into(f"<{len(a2m)}H", rec, 0x24, *a2m)
            mu.mem_write(a2m_at, bytes(rec))
            mu.mem_write(infos_at, b"\0" * INFO + b"".join(entries))
            obj = bytearray(0x150)
            struct.pack_into("<Q", obj, 0x00, tree_at)
            struct.pack_into("<I", obj, 0x08, 1)
            obj[0x0F], obj[0x10] = 2, total
            obj[0x11] = 0x20 if slot_kind == "attached" else 0
            obj[0x58:0x78] = bits(control)
            obj[0x78:0x98] = bits(world)
            struct.pack_into("<Q", obj, 0xC0, mats_at)
            struct.pack_into("<QQQ", obj, 0xF0, obj_at + 0x200, obj_at + 0x300, obj_at + 0x400)
            mu.mem_write(obj_at, bytes(obj) + b"\0" * 0x400)
            mu.mem_write(obj_at + 0x200, struct.pack("<QQ", hm, hb) + bytes([0xFF, slot]))
            mu.mem_write(obj_at + 0x300 + 0xC, offset.tobytes())
            mu.mem_write(obj_at + 0x400 + 0x10, rotation.tobytes())
            mu.mem_write(mats_at, b"\0" * 0x20 * 256)
            mu.mem_write(part_at, bits(range(total)))
            emu.call(DOBJ_CALC_SKEL, obj_at, part_at)
            game = np.frombuffer(read(mats_at, 0x20 * total), dtype=F32).reshape(-1, 8)

            out = np.zeros((256, 8), F32)
            xanim.calc_parts(an, t, 1.0, anim_to_model=a2m, out=out)
            xanim.divide_by_trans_weight(out)
            want = out[:total].copy()
            base = np.vstack([skin.base_pose(model), skin.base_pose(mb)])
            driven = set(a2m)
            for i in range(total):
                if i not in driven:
                    want[i] = base[i]
            calc_b, world_b, ctrl_b = bits(range(total)), bits(world), bits(control)
            skin.calc_root_bones(model, want, 0)
            skin.calc_non_root_bones(model, want, model.num_roots, calc_b, world_b, ctrl_b)
            if slot == 0xFF:
                skin.calc_root_bones(mb, want, na)
            else:
                skin.calc_root_bones_with_parent(mb, want, na, slot, calc_b, world_b,
                                                 offset if slot_kind == "attached" else None,
                                                 rotation if slot_kind == "attached" else None, ctrl_b)
            skin.calc_non_root_bones(mb, want, na + mb.num_roots, calc_b, world_b, ctrl_b)
            n_checked += 1
            if want.tobytes() != game.tobytes():
                n_failed += 1
                if n_failed <= 10:
                    bad = np.nonzero((want.view(np.uint32) != game.view(np.uint32)).any(1))[0]
                    print(f"{emu.name(hm)} + {emu.name(hb)} ({slot_kind}, slot {slot}) / {emu.name(ha)}: {len(bad)} "
                          f"of {total} bones differ, first {bad[0]}: game {game[bad[0]]} ours {want[bad[0]]}")
        return n_checked, n_failed
    for (hm, model, mnames), (ha, an) in pairs:
        nb = model.num_bones
        names = skin.name_map([mnames])
        a2m = skin.anim_to_model(an.names, names)
        a2m_rec = bytearray(0x24 + 2 * 256)                     # XAnimToXModel: partBits, flag, u16 map at +0x24
        a2m_rec[:0x20] = bits(i for i in a2m if i != 0xFF)
        struct.pack_into(f"<{len(a2m)}H", a2m_rec, 0x24, *a2m)
        mu.mem_write(a2m_at, bytes(a2m_rec))
        cases = [(0, (1.0,))] + [(f, ws) for f in (0, 0x20, 0x8000)
                                 for ws in ((0.3,), (0.6, 0.4), (0.3, 0.15), (0.5, 0.6), (0.7, 0.35))]
        for flags, ws in cases:
            case = "one" if ws == (1.0,) and flags == 0 else f"{flags:#x} {ws}"
            times = [float(F32(rng.uniform(0, 1))) for _ in ws]
            t = times[0]
            entries = [info(first_child=2, weight=1.0, flags=flags)]
            for k, (w, tt) in enumerate(zip(ws, times)):
                entries.append(info(parent=1, next_sibling=3 + k if k + 1 < len(ws) else 0, weight=w,
                                    anim_to_model=a2m_at, parts=ha, time=tt, anim_index=1 + k))
            leaves = [(w, tt) for w, tt in zip(ws, times)]
            mu.mem_write(infos_at, b"\0" * INFO + b"".join(entries))
            tree = bytearray(0x20)
            struct.pack_into("<QH", tree, 0, xanims_at, 1)        # anims, root XAnimInfo 1; owner 0, no update
            mu.mem_write(tree_at, bytes(tree))
            obj = bytearray(0x150)
            struct.pack_into("<Q", obj, 0x00, tree_at)
            struct.pack_into("<I", obj, 0x08, 1)
            obj[0x0F], obj[0x10] = 1, nb
            struct.pack_into("<Q", obj, 0xC0, mats_at)
            struct.pack_into("<QQQ", obj, 0xF0, obj_at + 0x200, obj_at + 0x300, obj_at + 0x400)
            mu.mem_write(obj_at, bytes(obj) + b"\0" * 0x400)
            mu.mem_write(obj_at + 0x200, struct.pack("<Q", hm) + b"\xff")
            mu.mem_write(mats_at, b"\0" * 0x20 * 256)
            mu.mem_write(part_at, bits(range(nb)))
            emu.call(DOBJ_CALC_ANIM_USE_STACK, obj_at, part_at, 0)
            game = np.frombuffer(read(mats_at, 0x20 * nb), dtype=F32).reshape(-1, 8)
            # the whole chain: a fresh DObj (nothing calculated yet), DObjCalcSkel
            mu.mem_write(obj_at, bytes(obj) + b"\0" * 0x400)
            mu.mem_write(obj_at + 0x200, struct.pack("<Q", hm) + b"\xff")
            mu.mem_write(mats_at, b"\0" * 0x20 * 256)
            emu.call(DOBJ_CALC_SKEL, obj_at, part_at)
            game_skel = np.frombuffer(read(mats_at, 0x20 * nb), dtype=F32).reshape(-1, 8)

            out = np.zeros((256, 8), F32)
            xanim.calc_parent([(an, tt, w, a2m) for w, tt in leaves], out, flags)
            want = out[:nb].copy()
            base = skin.base_pose(model)
            driven = {i for i in a2m if i != 0xFF}
            for i in range(nb):
                if i not in driven:
                    want[i] = base[i]
            posed = want.copy()
            skin.calc_root_bones(model, posed, 0)
            skin.calc_non_root_bones(model, posed, model.num_roots, bits(range(nb)))
            if case == "one":
                assert skin.pose(model, mnames, an, t).tobytes() == posed.tobytes(), "skin.pose disagrees"
            skeletons += 1
            if posed.tobytes() != game_skel.tobytes():
                skel_failed += 1
                if skel_failed <= 10:
                    bad = np.nonzero((posed.view(np.uint32) != game_skel.view(np.uint32)).any(1))[0]
                    print(f"{emu.name(hm)} / {emu.name(ha)} ({case}) DObjCalcSkel: {len(bad)} bones differ, first "
                          f"{bad[0]}: game {game_skel[bad[0]]} ours {posed[bad[0]]}")
            if case == "one":
                attached_checked, attached_failed = attached(attached_checked, attached_failed, hm, model, mnames, ha,
                                                             an, t, entries)
            checked += 1
            if want.tobytes() != game.tobytes():
                failed += 1
                if failed <= 10:
                    bad = np.nonzero((want.view(np.uint32) != game.view(np.uint32)).any(1))[0]
                    print(f"{emu.name(hm)} / {emu.name(ha)} ({case}, t {t}): {len(bad)} bones differ, first "
                          f"{bad[0]} ({'driven' if bad[0] in driven else 'base'}): game {game[bad[0]]} "
                          f"ours {want[bad[0]]}")
    # nested parents, blended (0x100) and additive (0x10, 0x200) ones: xanim.evaluate against the game
    nested = nested_failed = other_bones = 0
    for (hm, model, mnames), (ha, an) in pairs:
        nb = model.num_bones
        a2m = skin.anim_to_model(an.names, skin.name_map([mnames]))
        rec = bytearray(0x24 + 2 * 256)
        rec[:0x20] = bits(i for i in a2m if i != 0xFF)
        struct.pack_into(f"<{len(a2m)}H", rec, 0x24, *a2m)
        mu.mem_write(a2m_at, bytes(rec))

        def leaf(w):
            n = xanim.Node(w, an, float(F32(rng.uniform(0, 1))), a2m)
            n.a2m_at, n.parts = a2m_at, ha
            return n

        # another animation, the one driving most bones of the model that this one leaves alone
        others = [(h, x, skin.anim_to_model(x.names, skin.name_map([mnames]))) for h, x in anims]
        other = max(others, key=lambda x: len(set(x[2]) - set(a2m) - {0xFF}))
        rec = bytearray(0x24 + 2 * 256)
        rec[:0x20] = bits(i for i in other[2] if i != 0xFF)
        struct.pack_into(f"<{len(other[2])}H", rec, 0x24, *other[2])
        mu.mem_write(a2m_at + 0x400, bytes(rec))

        def leaf2(w):
            n = xanim.Node(w, other[1], float(F32(rng.uniform(0, 1))), other[2])
            n.a2m_at, n.parts = a2m_at + 0x400, other[0]
            return n
        P = xanim.Node
        for pf in (0, 0x20):
            for label, root in (
                    ("lone parent", P(1.0, children=[P(0.5, children=[leaf(0.6), leaf(0.4)], flags=pf)])),
                    ("parent first", P(1.0, children=[P(0.6, children=[leaf(0.3), leaf(0.5)], flags=pf),
                                                      leaf(0.4)])),
                    ("parent second", P(1.0, children=[leaf(0.4), P(0.6, children=[leaf(0.3), leaf(0.5)],
                                                                     flags=pf)])),
                    ("two parents", P(1.0, children=[P(0.7, children=[leaf(0.2), leaf(0.9)], flags=pf),
                                                     P(0.5, children=[leaf(0.5), leaf(0.5)])])),
                    ("deep", P(1.0, children=[leaf(0.25), P(0.75, children=[
                        leaf(0.5), P(0.5, children=[leaf(0.3), leaf(0.6)], flags=pf)])])),
                    *((f"{kind:#x} {shape}", P(1.0, children=[*ordinary, *flagged]))
                      for kind in (0x100, 0x10, 0x210, 0x200)
                      for shape, ordinary, flagged in (
                          ("one leaf", [leaf(0.8)], [P(0.4, children=[leaf(1.0)], flags=pf | kind)]),
                          ("one partial leaf", [leaf(0.8)], [P(0.4, children=[leaf(0.7)], flags=pf | kind)]),
                          ("two leaves", [leaf(0.6), leaf(0.3)],
                           [P(0.7, children=[leaf(0.5), leaf(0.2)], flags=pf | kind)]),
                          ("two groups", [leaf(1.0)], [P(0.7, children=[leaf(0.5), leaf(0.2)], flags=pf | kind),
                                                       P(0.3, children=[leaf(0.4), leaf(0.9)], flags=pf | kind)]),
                          ("nested", [leaf(1.0)], [P(0.7, children=[leaf(0.5), P(
                              0.6, children=[leaf(0.4), leaf(0.3)], flags=pf)], flags=pf | kind)]),
                          ("alone", [], [P(0.7, children=[leaf(0.5), leaf(0.2)], flags=pf | kind)]))),
                    *((f"{kind:#x} other bones", P(1.0, children=[
                        leaf(0.7), P(0.6, children=[leaf2(0.8), leaf(0.3)], flags=pf | kind)]))
                      for kind in (0, 0x100, 0x10, 0x210)),
                    ("blended then a leaf", P(1.0, children=[leaf(0.6), P(0.4, children=[leaf(1.0)], flags=pf | 0x100),
                                                             leaf(0.3)])),
                    ("all kinds", P(1.0, children=[leaf(0.6), leaf(0.4), P(0.5, children=[leaf(1.0)], flags=0x100),
                                                   P(0.5, children=[leaf(0.6)], flags=pf | 0x10),
                                                   P(0.8, children=[leaf(0.6), leaf(0.7)], flags=pf | 0x210)])),
                    ("additive below the root", P(1.0, children=[leaf(0.5), P(0.5, children=[
                        leaf(0.7), leaf(0.2), P(0.6, children=[leaf(0.8)], flags=0x210)], flags=pf)]))):
                mu.mem_write(infos_at, b"\0" * INFO + b"".join(flatten(root)))
                tree = bytearray(0x20)
                struct.pack_into("<QH", tree, 0, xanims_at, 1)
                mu.mem_write(tree_at, bytes(tree))
                obj = bytearray(0x150)
                struct.pack_into("<Q", obj, 0x00, tree_at)
                struct.pack_into("<I", obj, 0x08, 1)
                obj[0x0F], obj[0x10] = 1, nb
                struct.pack_into("<Q", obj, 0xC0, mats_at)
                struct.pack_into("<QQQ", obj, 0xF0, obj_at + 0x200, obj_at + 0x300, obj_at + 0x400)
                mu.mem_write(obj_at, bytes(obj) + b"\0" * 0x400)
                mu.mem_write(obj_at + 0x200, struct.pack("<Q", hm) + b"\xff")
                mu.mem_write(mats_at, b"\0" * 0x20 * 256)
                mu.mem_write(part_at, bits(range(nb)))
                emu.call(DOBJ_CALC_ANIM_USE_STACK, obj_at, part_at, 0)
                game = np.frombuffer(read(mats_at, 0x20 * nb), dtype=F32).reshape(-1, 8)
                base = skin.base_pose(model)
                want = xanim.evaluate(root, 256, base)[:nb]
                driven = driven_by(root)
                other_bones += bool(driven - set(a2m))
                for i in range(nb):
                    if i not in driven:
                        want[i] = base[i]
                nested += 1
                if want.tobytes() != game.tobytes():
                    nested_failed += 1
                    if nested_failed <= 10:
                        bad = np.nonzero((want.view(np.uint32) != game.view(np.uint32)).any(1))[0]
                        print(f"{emu.name(ha)} {label} (flags {pf:#x}): {len(bad)} bones differ, first {bad[0]}: "
                              f"game {game[bad[0]]} ours {want[bad[0]]}")
    print(f"{nested} nested trees ({other_bones} with two animations of different bones), {nested_failed} differ")
    failed += nested_failed
    print(f"{checked} trees, {failed} differ")
    print(f"{skeletons} skeletons through DObjCalcSkel, {skel_failed} differ")
    print(f"{attached_checked} two-model DObjs through DObjCalcSkel, {attached_failed} differ")
    sys.exit(1 if failed or skel_failed or attached_failed else 0)


if __name__ == "__main__":
    main()
