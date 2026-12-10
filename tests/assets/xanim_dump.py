#!/usr/bin/env python3
"""Print, per animation of a zone, a SHA-256 of tools/assets/xanim.py's evaluations, for comparing a port with it.

    python3 tests/assets/xanim_dump.py <zone.ff> <oo2core_7_win64.dll> [--fp <zone.fp>]

The evaluations are those tests/assets/xanim_check.py checks against the game: t = 0, 0.1, 0.25, 0.5, 0.731, 0.999
and 1; mode 0 at weight 1 on a zeroed rotTransArray, modes 1 and 2 at weight 0.75 on the animation's own pose at
t = 0.4; and the root motion (calc_abs_delta) at each time. Each line is `name, bone count, digest` of the raw
float32 bits in that order. Forge's port (lizardpeter/Rust-test, asset_import/importers/mw2019/src/xanim.rs) prints
the same lines with `mw2019_xanim <zone.ff> --dump`.
"""
import argparse
import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "assets" / "loaders"))
import fastfile_patch  # noqa: E402
import load  # noqa: E402
import xanim  # noqa: E402
import zone  # noqa: E402
from oodle import Oodle  # noqa: E402

TIMES = (0.0, 0.1, 0.25, 0.5, 0.731, 0.999, 1.0)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("zone")
    ap.add_argument("oodle")
    ap.add_argument("--fp")
    args = ap.parse_args()
    ff = open(args.zone, "rb").read()
    oodle = Oodle(args.oodle)
    if args.fp:
        fp = open(args.fp, "rb").read()
        z = load.ZoneLoad(fastfile_patch.patched(ff, fp, oodle), fastfile_patch.patch_header(fp)[1])
    else:
        z = load.ZoneLoad(zone.decompress(ff, oodle), ff[:0x88])
    z.load()
    for a in xanim.animations(z):
        h = hashlib.sha256()
        for t in TIMES:
            h.update(xanim.calc_parts(a, t).tobytes())
            for mode in (1, 2):
                out = xanim.calc_parts(a, 0.4)
                xanim.calc_parts(a, t, 0.75, mode=mode, out=out)
                h.update(out.tobytes())
            h.update(xanim.calc_abs_delta(a, t).tobytes())
        print(f"{a.name}\t{len(a.names)}\t{h.hexdigest()}")


if __name__ == "__main__":
    main()
