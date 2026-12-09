#!/usr/bin/env python3
"""Checks each matching method against the others: the matcher runs again with one method switched off, and every
target function that method paired and the other methods still pair is scored by whether they chose the same
reference function. It measures methods that names.tsv and the virtual tables rarely reach (registrations, call
graph propagation). Two methods that share a mistake agree on it, so this is an upper bound on precision, not proof.

    python3 tools/match/crosscheck.py <reference build> <target build> [--originals DIR] [--same-compiler]

Writes analysis/<target>/match/crosscheck.txt.
"""
import collections
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import match as M  # noqa: E402


def main():
    ref_id, tgt_id = sys.argv[1], sys.argv[2]
    originals = Path(sys.argv[sys.argv.index("--originals") + 1]) if "--originals" in sys.argv \
        else M.ROOT / ".work" / "originals"
    same = "--same-compiler" in sys.argv
    ref = M.Build(ref_id, originals / f"{ref_id}.exe")
    tgt = M.Build(tgt_id, originals / f"{tgt_id}.exe")
    base, _vt, _rounds = M.run(ref, tgt, same)
    methods = sorted({m[1] for m in base.values()})
    lines = [f"{tgt_id} <- {ref_id}: {len(base):,} pairs. Each method switched off in turn; its pairs scored against "
             f"what the other methods then pair.",
             f"{'method':10} {'pairs':>7} {'re-paired':>9} {'same':>7} {'other':>7} {'agreement':>9}"]
    disagreements = []
    for method in methods:
        alt, _vt, _rounds = M.run(ref, tgt, same, without={method})
        mine = {t: v for t, v in base.items() if v[1] == method}
        again = [t for t in mine if t in alt]
        same_r = [t for t in again if alt[t][0] == mine[t][0]]
        n_other = len(again) - len(same_r)
        rate = f"{100 * len(same_r) / len(again):.1f}%" if again else "-"
        lines.append(f"{method:10} {len(mine):7} {len(again):9} {len(same_r):7} {n_other:7} {rate:>9}")
        for t in sorted(set(again) - set(same_r))[:15]:
            r1, r2 = mine[t][0], alt[t][0]
            disagreements.append(f"{method} {t:09X}: {ref.fn[r1]['name'][:70]} ({r1:09X})  /  {alt[t][1]}: "
                                 f"{ref.fn[r2]['name'][:70]} ({r2:09X})")
    lines += ["", "first disagreements per method (method's pair / the others' pair):"] + disagreements
    out = M.ROOT / "analysis" / tgt_id / "match" / "crosscheck.txt"
    out.write_text("\n".join(lines) + "\n")
    print("\n".join(lines[:len(methods) + 2]))


if __name__ == "__main__":
    main()
