#!/usr/bin/env python3
"""Print a SHA-256 per xmodel of tools/assets/skin.py posing a fixed local pose, for comparing a port with it.

    python3 tests/assets/skin_dump.py <zone.ff> <oo2core_7_win64.dll> [--fp <zone.fp>]

The pose is the model's base pose with, for non-root bone k, ((7k mod 13) - 6) / 20 added to each rotation
component and translation offsets ((11k + 5j mod 17) - 8) / 4 (j the axis); roots [1, r mod 3, -1, 2] with
translation [r, -r, 2r] (r the root's index). Then calc_root_bones and calc_non_root_bones with every non-root calc
bit set. Then the same pose attached: bone 0 a first matrix [0.5, 0.5, 0.5, -0.5, 1, 2, 3, 2], bone 1 a parent
[0.5, -0.5, 0.5, 0.5, 3, -4, 5, 2], the model's bones after them; calc_root_bones_with_parent with offset [1, -2, 0.5]
and rotation [0.5, 0.5, -0.5, 0.5], then calc_non_root_bones, both with the control bit set on every even bone.
Integer-derived values so that a port builds the same inputs exactly. Each line is `name, bones, digest, attached
digest` of the float32 bits of the posed arrays. With --anims, instead one line per animation: `animation, model,
digest` of skin.pose of the zone's model sharing most of its bone names (the first such in asset order) at t = 0.5, and a second digest over
skin.pose_tree of fixed_trees: that animation and the next one of the zone, nested, blended and additive. Forge's port (lizardpeter/Rust-test, asset_import/importers/mw2019/src/skin.rs)
prints the same lines with `mw2019_xmodel <zone.ff> --pose-dump`.
"""
import argparse
import hashlib
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "assets" / "loaders"))
import fastfile_patch  # noqa: E402
import load  # noqa: E402
import skin  # noqa: E402
import zone  # noqa: E402
from oodle import Oodle  # noqa: E402

F32 = np.float32


def fixed_pose(model):
    m = skin.base_pose(model)
    nr, nb = model.num_roots, model.num_bones
    for r in range(nr):
        m[r, :4] = [F32(1), F32(r % 3), F32(-1), F32(2)]
        m[r, 4:7] = [F32(r), F32(-r), F32(2 * r)]
    for k in range(nb - nr):
        m[nr + k, :4] += F32((7 * k) % 13 - 6) / F32(20)
        for j in range(3):
            m[nr + k, 4 + j] = F32((11 * k + 5 * j) % 17 - 8) / F32(4)
    return m


def all_bits_where(lo, hi, keep):
    words = [0] * 8
    for i in range(lo, hi):
        if keep(i):
            words[i >> 5] |= 0x80000000 >> (i & 31)
    return struct.pack("<8I", *words)


def all_bits(lo, hi):
    return all_bits_where(lo, hi, lambda i: True)


def fixed_trees(a, b):
    """Trees of two animations (each an (anim, anim_to_model)): three shapes for every parent flag and child kind."""
    import xanim
    P = xanim.Node

    def leaf(x, w, t):
        return P(w, x[0], t, x[1])
    for flags in (0, 0x20, 0x8000):
        for kind in (0, 0x100, 0x10, 0x210, 0x200):
            k = flags | kind
            yield P(1.0, children=[leaf(a, 0.6, 0.25), P(0.7, children=[leaf(b, 0.5, 0.5), leaf(a, 0.2, 0.75)], flags=k),
                                   P(0.3, children=[leaf(a, 0.4, 0.125), leaf(b, 0.9, 0.625)], flags=k)], flags=flags)
            yield P(1.0, children=[leaf(a, 0.5, 0.25), P(0.5, children=[
                leaf(a, 0.7, 0.5), leaf(b, 0.2, 0.75), P(0.6, children=[leaf(b, 0.8, 0.375)], flags=k)], flags=flags)])
            yield P(1.0, children=[P(0.7, children=[leaf(a, 0.5, 0.5), P(
                0.6, children=[leaf(a, 0.4, 0.25), leaf(b, 0.3, 1.0)], flags=flags)], flags=k)])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("zone")
    ap.add_argument("oodle")
    ap.add_argument("--fp")
    ap.add_argument("--anims", action="store_true")
    args = ap.parse_args()
    ff = open(args.zone, "rb").read()
    oodle = Oodle(args.oodle)
    if args.fp:
        fp = open(args.fp, "rb").read()
        z = load.ZoneLoad(fastfile_patch.patched(ff, fp, oodle), fastfile_patch.patch_header(fp)[1])
    else:
        z = load.ZoneLoad(zone.decompress(ff, oodle), ff[:0x88])
    z.load()
    if args.anims:
        import xanim
        models = [(hd, skin.read_model(z.mem.read, hd), skin.bone_name_ids(z.mem.read, hd))
                  for t, hd, _ in z.assets if z.types[t][0] == "xmodel"]
        models = [x for x in models if x[1].num_bones > 0]
        anims = [(hd, xanim.read_xanim(z.mem.read, hd)) for t, hd, _ in z.assets if z.types[t][0] == "xanim"]
        for i, (hd, an) in enumerate(anims):
            names = set(an.names)
            best = max(models, key=lambda x: len(names & set(x[2])), default=None)
            if not best or not names & set(best[2]):
                continue
            m = skin.pose(best[1], best[2], an, 0.5)
            two = [(x, skin.bone_map(best[2], x)) for x in (an, anims[(i + 1) % len(anims)][1])]
            h = hashlib.sha256()
            for root in fixed_trees(*two):
                h.update(skin.pose_tree(best[1], root).tobytes())
            print(f"{z.name(hd)}\t{z.name(best[0])}\t{hashlib.sha256(m.tobytes()).hexdigest()}\t{h.hexdigest()}")
        return
    for t, hd, _ in z.assets:
        if z.types[t][0] != "xmodel":
            continue
        model = skin.read_model(z.mem.read, hd)
        if model.num_bones == 0:
            continue
        m = fixed_pose(model)
        skin.calc_root_bones(model, m, 0)
        skin.calc_non_root_bones(model, m, model.num_roots, all_bits(model.num_roots, model.num_bones))
        nr, nb = model.num_roots, model.num_bones
        a = np.vstack([np.array([[0.5, 0.5, 0.5, -0.5, 1, 2, 3, 2], [0.5, -0.5, 0.5, 0.5, 3, -4, 5, 2]], F32),
                       fixed_pose(model)])
        even = all_bits_where(2, 2 + nb, lambda b: b % 2 == 0)
        skin.calc_root_bones_with_parent(model, a, 2, 1, all_bits(2, 2 + nr), None, np.array([1, -2, 0.5], F32),
                                         np.array([0.5, 0.5, -0.5, 0.5], F32), even)
        skin.calc_non_root_bones(model, a, 2 + nr, all_bits(2 + nr, 2 + nb), None, even)
        print(f"{z.name(hd)}\t{nb}\t{hashlib.sha256(m.tobytes()).hexdigest()}\t{hashlib.sha256(a.tobytes()).hexdigest()}")


if __name__ == "__main__":
    main()
