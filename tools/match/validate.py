#!/usr/bin/env python3
"""Score a match against ground truth when the target build has its own symbols.

    python3 tools/match/match.py <reference> <other symbol build> --same-compiler
    python3 tools/match/validate.py <reference> <other symbol build>

Both server builds have MAP/PDB names, so matching one to the other "blind" measures the matcher's
precision per method. A pair counts as correct when the two addresses share a MAP or PDB name.

A target without symbols of its own (MW2019's retail builds) is scored against its recorded identifications instead:
the names in records/names.tsv for it are its truth, so a pair counts as correct when the reference function's PDB
name is the name recorded for the target function. Those names follow the original naming (older games' symbols,
asserts), so a mismatch can also be a recorded name that differs from the original; "wrong" pairs are listed for
review.

It is also scored against the virtual-table pairs the matcher writes (match/vtable_check.tsv): those come from RTTI,
independently of strings and the call graph, so every other method's pair for a function in a shared virtual table
is checked against the slot pairing. Pairs made by the vtable method itself are not scored against themselves.
"""
import collections
import csv
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
csv.field_size_limit(1 << 30)


def rd(p):
    with open(p, newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def names(build):
    """Every name at each function address: identical code folding (/OPT:ICF) gives one body several names,
    and the two builds may fold differently, so a pair is correct when the name sets intersect."""
    out = collections.defaultdict(set)
    for r in rd(ROOT / "analysis" / build / "functions.tsv"):
        for n in (r["map_name"], r["pdb_name"]):
            if n:
                out[r["va"]].add(n)
    for publics in (ROOT / "analysis" / build / "map" / "publics.tsv", ROOT / "analysis" / build / "pdb" / "publics.tsv"):
        for r in rd(publics) if publics.exists() else ():
            if "f" in r["flags"]:
                out[r["va"]].add(r["name"])
    pdb = ROOT / "analysis" / build / "pdb" / "functions.tsv"
    if pdb.exists():
        for r in rd(pdb):
            out[r["va"]].add(r["name"])
    for r in rd(ROOT / "records" / "names.tsv"):  # recorded identifications (builds without symbols)
        if r["build"] == build and r["kind"] == "function" and r["name"]:
            out[r["va"]].add(r["name"])
    return out


ref_id, tgt_id = sys.argv[1], sys.argv[2]
truth, refn = names(tgt_id), names(ref_id)
vt_file = ROOT / "analysis" / tgt_id / "match" / "vtable_check.tsv"
vt = {r["target_va"]: r for r in rd(vt_file)} if vt_file.exists() else {}
res = collections.defaultdict(lambda: [0, 0, 0])
wrong = []
for m in rd(ROOT / "analysis" / tgt_id / "match" / "functions.tsv"):
    t, r = truth.get(m["target_va"], set()), refn.get(m["ref_va"], set())
    v = vt.get(m["target_va"]) if m["method"] != "vtable" else None
    if v is not None:  # same reference function as the slot pairing, or one that shares a name with it (ICF)
        t, r = t | {"@" + v["vtable_ref_va"]} | refn.get(v["vtable_ref_va"], set()), r | {"@" + m["ref_va"]}
    res[m["method"]][2 if not (t and r) else (0 if t & r else 1)] += 1
    if t and r and not t & r:
        wrong.append((m["method"], m["target_va"], sorted(t)[0], m["ref_va"], sorted(r)[0]))
tot = [sum(v[i] for v in res.values()) for i in range(3)]
for k, (ok, bad, unk) in sorted(res.items()) + [("all", tot)]:
    print(f"{k:8} correct {ok:6}  wrong {bad:5}  unverifiable {unk:4}  precision {100 * ok / max(ok + bad, 1):5.1f}%")
for method, tva, tname, rva, rname in sorted(wrong):
    print(f"wrong ({method}): {tva} {tname}  <-  {rva} {rname}")
