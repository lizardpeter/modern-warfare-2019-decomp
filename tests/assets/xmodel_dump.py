#!/usr/bin/env python3
"""Print a SHA-256 per surface set and per skeleton from tools/assets/xmodel.py, for comparing a port with it.

    python3 tests/assets/xmodel_dump.py <zone.ff> <oo2core_7_win64.dll> [--fp <zone.fp>]

Surface sets: every mesh's positions, normals, tangents, bitangent signs (float64), UVs (float32), colours (u8, when
present), bones (int64), weights (float64) and triangles (u16), in that order. Skeletons: names (each followed by a
0 byte), parents (int64), local and world rotations, then local and world translations (float64). Streamed surface
sets are skipped. Forge's port (lizardpeter/Rust-test, asset_import/importers/mw2019/src/xmodel.rs) prints the same
lines with `mw2019_xmodel <zone.ff> --dump`.
"""
import argparse
import hashlib
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "assets" / "loaders"))
import fastfile_patch  # noqa: E402
import load  # noqa: E402
import xmodel  # noqa: E402
import zone  # noqa: E402
from oodle import Oodle  # noqa: E402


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
    for name, surfaces in xmodel.meshes(z):
        h = hashlib.sha256()
        for m in surfaces:
            for arr, dt in ((m.positions, np.float64), (m.normals, np.float64), (m.tangents, np.float64),
                            (m.bitangent_sign, np.float64), (m.uvs, np.float32)):
                h.update(np.ascontiguousarray(arr, dtype=dt).tobytes())
            if m.colours is not None:
                h.update(np.ascontiguousarray(m.colours, dtype=np.uint8).tobytes())
            h.update(np.ascontiguousarray(m.bones, dtype=np.int64).tobytes())
            h.update(np.ascontiguousarray(m.weights, dtype=np.float64).tobytes())
            h.update(np.ascontiguousarray(m.triangles, dtype=np.uint16).tobytes())
        print(f"surfs\t{name}\t{len(surfaces)}\t{h.hexdigest()}")
    for t, hd, _ in z.assets:
        if z.types[t][0] != "xmodel":
            continue
        s = xmodel.skeleton(z, hd)
        h = hashlib.sha256()
        for n in s.names:
            h.update(n.encode("latin1") + b"\0")
        h.update(np.ascontiguousarray(s.parents, dtype=np.int64).tobytes())
        for arr in (s.local_rotations, s.world_rotations, s.local_translations, s.world_translations):
            h.update(np.ascontiguousarray(arr, dtype=np.float64).tobytes())
        print(f"bones\t{z.name(hd)}\t{len(s.names)}\t{h.hexdigest()}")


if __name__ == "__main__":
    main()
