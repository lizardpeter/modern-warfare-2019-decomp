#!/usr/bin/env python3
"""Generate analysis/<build>/assets/pdb_layouts.md: the reference build's PDB structs next to the asset layouts
measured from <build>'s own zone loaders.

    python3 tools/assets/pdb_layouts.py <build> <reference build>

For TU67: python3 tools/assets/pdb_layouts.py ModernWarfare_TU67 XB1_game_test

Inputs, all generated:
  analysis/<build>/assets/asset_types.tsv        asset type index, name, header size (tools/assets/asset_types.py)
  analysis/<build>/assets/layouts/<type>.md      per struct: its size and every pointer the loader follows
                                                  (tools/assets/layouts.py)
  analysis/<reference>/pdb/types.h               the reference PDB's types (tools/pdb/extract.py)

How a measured struct is matched to a PDB struct:
  - an asset type: XAssetType's enumerator for it (names compared without `ASSET_TYPE_`, underscores and case,
    with the renames in ALIASES), then that enumerator's member of union XAssetHeader. The union follows the enum's
    order but skips types with no header struct (UI_MAP, AITYPE, ...) and has an extra `void* data`, so members
    are paired with enumerators by an order-preserving alignment that maximises the names' common substrings
    (pairs need 3 common characters, half the shorter name); the pairing is listed in the output;
  - `<parent>+0xNN`: the parent's field at +0xNN, when it is a pointer; its pointee.
For each pointer the loader follows, the PDB field at that offset is listed; `agrees` when it is a pointer (or an
array of pointers containing the offset), `differs` otherwise. Sizes are compared too. The reference build is
older than <build> and from another platform, so a difference is a finding, not an error.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# the game's asset type names (its name table, asset_types.tsv) whose XAssetType enumerator is spelled differently
ALIASES = {
    "xanim": "xanimparts", "techset": "technique_set", "localize": "localize_entry",
    "col_map": "clipmap", "com_map": "comworld", "glass_map": "glassworld", "aipaths": "pathdata",
    "fx_map": "fxworld", "gfx_map": "gfxworld", "gfx_map_trzone": "gfxworld_transient_zone",
    "fx_map_trzone": "fxworld_transient_zone", "leaderboarddef": "leaderboard",
    "virtualleaderboarddef": "virtual_leaderboard", "equipsndtable": "equipment_snd_table",
    "animpkg": "anim_package", "sfxpkg": "sfx_package", "vfxpkg": "vfx_package", "aianimset": "animset",
    "aiasm": "asm", "proceduralbones": "xanim_proceduralbones", "dynamicbones": "xanim_dynamicbones",
    "stterrain": "super_terrain",
}


def norm(s: str) -> str:
    return re.sub(r"[^a-z0-9]", "", s.lower().removeprefix("asset_type_"))


def read_types(path: Path):
    """{struct/union name: (size, [(offset, declaration)])}, the enum XAssetType, the XAssetHeader member types."""
    text = path.read_text()
    structs, enum_names, header = {}, [], []
    for m in re.finditer(r"^(struct|union|class) (\S+) \{ /\* Size=(0x[0-9a-f]+) \*/\n(.*?)^\};", text, re.M | re.S):
        fields = [(int(f.group(1), 16), f.group(2).strip())
                  for f in re.finditer(r"/\* (0x[0-9a-f]+) \*/ (.+?);\s*$", m.group(4), re.M)]
        structs.setdefault(m.group(2), (int(m.group(3), 16), fields))
    e = re.search(r"^enum XAssetType : \w+ \{\n(.*?)^\};", text, re.M | re.S)
    if e:
        enum_names = re.findall(r"^\s*(ASSET_TYPE_\w+) = ", e.group(1), re.M)
    if "XAssetHeader" in structs:
        for _, d in structs["XAssetHeader"][1]:
            m = re.match(r"(\w+)\s*\*\s*(\w+)", d)
            if m and m.group(1) != "void":
                header.append((m.group(1), m.group(2)))
    return structs, enum_names, header


def common(a: str, b: str) -> int:
    """Length of the longest common substring."""
    best, prev = 0, [0] * (len(b) + 1)
    for ca in a:
        cur = [0] * (len(b) + 1)
        for j, cb in enumerate(b):
            if ca == cb:
                cur[j + 1] = prev[j] + 1
                best = max(best, cur[j + 1])
        prev = cur
    return best


def pair_header(enum_names, members):
    """[(enumerator, struct)] from an order-preserving alignment of the union's members to the enumerators."""
    def score(e, m):
        a, b = norm(e), norm(m[1]) or norm(m[0])
        c = max(common(a, norm(m[1])), common(a, norm(m[0])))
        return c if c >= 3 and c * 2 >= min(len(a), len(b)) else 0
    n, k = len(enum_names), len(members)
    dp = [[0] * (k + 1) for _ in range(n + 1)]
    for i in range(n - 1, -1, -1):
        for j in range(k - 1, -1, -1):
            sc = score(enum_names[i], members[j])
            dp[i][j] = max(dp[i + 1][j], dp[i][j + 1], (sc + dp[i + 1][j + 1]) if sc else 0)
    pairs, i, j = [], 0, 0
    while i < n and j < k:
        sc = score(enum_names[i], members[j])
        if sc and dp[i][j] == sc + dp[i + 1][j + 1]:
            pairs.append((enum_names[i], members[j][0]))
            i, j = i + 1, j + 1
        elif dp[i][j] == dp[i + 1][j]:
            i += 1
        else:
            j += 1
    return pairs


def split_decl(d: str):
    """`const char* name[4]` -> ('const char*', 'name', '[4]')."""
    m = re.match(r"(.*?[\s*&])(\w+)((?:\[\d+\])*)$", d)
    return (m.group(1).strip(), m.group(2), m.group(3)) if m else (d, "", "")


def field_at(fields, off, structs, depth=0):
    """[(type, path, note)] at `off`, descending into embedded structs and array elements (`lodInfo[2].surfs`):
    fields starting there, else the field containing it (note: how far into it)."""
    before = [(o, d) for o, d in fields if o <= off]
    if not before:
        return []
    exact = [split_decl(d) for o, d in fields if o == off]
    o, d = before[-1]
    ty, name, dims = split_decl(d)
    if depth < 8 and ty in structs and "*" not in ty:
        esize, efields = structs[ty]
        idx, rel = divmod(off - o, esize) if esize else (0, off - o)
        count = 1
        for n in re.findall(r"\[(\d+)\]", dims):
            count *= int(n)
        if idx < count:
            inner = field_at(efields, rel, structs, depth + 1)
            if inner:
                pre = name + (f"[{idx}]" if dims else "")
                return [(t, f"{pre}.{p}", note) for t, p, note in inner]
    if exact and o == off:
        return [(t, n + dm, "") for t, n, dm in exact]
    elem = None
    if dims and "*" in ty:  # inside an array of pointers: which element
        elem = (off - o) // 8
    return [(ty, name + dims, f"element {elem}" if elem is not None and (off - o) % 8 == 0 else f"+{off - o:#x} into it")]


def show(fs) -> str:
    return "; ".join(f"{t} {p}" + (f" ({n})" if n else "") for t, p, n in fs) or "(past the end)"


def is_pointer(f) -> bool:
    t, _, note = f
    return "*" in t and (not note or note.startswith("element"))


def pointee(f):
    m = re.match(r"(?:const )?(\w+)\s*\*$", f[0])
    return m.group(1) if m else None


def read_layouts(path: Path):
    """[(section name, size, [(offset, kind, target)])] from a layouts/<type>.md."""
    out, cur = [], None
    for line in path.read_text().splitlines():
        h = re.match(r"## (\S+) \(loader [^,]+, (0x[0-9a-f]+) bytes", line)
        if h:
            cur = (h.group(1), int(h.group(2), 16), [])
            out.append(cur)
            continue
        r = re.match(r"\| (0x[0-9a-f]+) \| (\w+) \| ([^|]*)\|", line)
        if r and cur:
            cur[2].append((int(r.group(1), 16), r.group(2), r.group(3).strip()))
    return out


def main():
    build, ref = sys.argv[1], sys.argv[2]
    assets = ROOT / "analysis" / build / "assets"
    structs, enum_names, header = read_types(ROOT / "analysis" / ref / "pdb" / "types.h")
    pairs = pair_header(enum_names, header)
    by_enum = {norm(e): (e, st) for e, st in pairs}
    types = [l.split("\t") for l in (assets / "asset_types.tsv").read_text().splitlines()[2:]]

    out = [f"# {ref} PDB structs against {build}'s measured asset layouts", "",
           f"<!-- GENERATED by tools/assets/pdb_layouts.py {build} {ref}. Do not edit. -->", ""]
    summary = ["| type | measured | PDB | struct | pointers agree |", "|---|---|---|---|---|"]
    details = []
    for row in types:
        idx, name = row[0], row[1]
        key = norm(ALIASES.get(name, name))
        enum, struct = by_enum.get(key, ("", ""))
        layout_file = assets / "layouts" / f"{name}.md"
        sections = read_layouts(layout_file) if layout_file.exists() else []
        top = next((s for s in sections if s[0] == name), None)
        psize = structs.get(struct, (None, []))[0] if struct else None
        if not struct:
            summary.append(f"| {idx} {name} | {row[5] or ''} | not in {ref} |  |  |")
            continue
        resolved = {name: struct}
        agree = total = 0
        sec_text = []
        for sec_name, size, ptrs in sections:
            st = resolved.get(sec_name)
            if st is None:
                m = re.fullmatch(r"(.+)\+(0x[0-9a-f]+)", sec_name)
                if m and resolved.get(m.group(1)) in structs:
                    decls = field_at(structs[resolved[m.group(1)]][1], int(m.group(2), 16), structs)
                    st = pointee(decls[0]) if decls and is_pointer(decls[0]) else None
                    resolved[sec_name] = st
            if st not in structs:
                continue
            ssize, fields = structs[st]
            sec_text += ["", f"### {sec_name}: {st}",
                         "", f"measured {size:#x} bytes, PDB {ssize:#x}" + ("" if size == ssize else " (**differs**)"), "",
                         "| offset | loader follows | PDB field | |", "|---|---|---|---|"]
            for off, kind, target in ptrs:
                decls = field_at(fields, off, structs)
                ok = any(is_pointer(d) for d in decls)
                agree += ok
                total += 1
                sec_text.append(f"| {off:#x} | {kind} {target} | {show(decls)} | {'agrees' if ok else '**differs**'} |")
        msize = f"{top[1]:#x}" if top else (row[5] or "")
        summary.append(f"| {idx} {name} | {msize} | {psize:#x} | {enum} → {struct} | {agree}/{total} |")
        if sec_text:
            details += ["", f"## {name}"] + sec_text
    paired = {e for e, _ in pairs}
    out += summary + ["", f"## XAssetType to XAssetHeader in {ref}", "",
                      "| enumerator | struct |", "|---|---|"]
    out += [f"| {e} | {dict(pairs).get(e, '(no header member)')} |" for e in enum_names]
    unpaired = [st for st, _ in header if st not in {p for _, p in pairs}]
    if unpaired:
        out += ["", "Header members not paired: " + ", ".join(unpaired)]
    out += details
    (assets / "pdb_layouts.md").write_text("\n".join(out) + "\n")
    print(f"{build}: {sum(1 for l in summary[2:] if 'not in' not in l)} of {len(types)} asset types matched in {ref}")


if __name__ == "__main__":
    main()
