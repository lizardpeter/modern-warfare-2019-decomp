#!/usr/bin/env python3
"""Match functions of a target build (retail, no symbols) to a reference build (with PDB/MAP).

    python3 tools/match/match.py <reference-build> <target-build> [--originals DIR] [--same-compiler]

--same-compiler tightens the size check for two builds compiled the same way (e.g. the two server
builds, which is how the matcher is validated against ground truth: tools/match/validate.py).

Reads analysis/<build>/functions.tsv and ghidra/callgraph.tsv for both builds, and the two original exes
(from DIR, default .work/originals, fetched with tools/fetch_originals.py; an Arxan-protected build must be its
unpacked image) and disassembles every function (x64) to find its references to strings and its distinctive
immediates.

Writes analysis/<target>/match/functions.tsv (generated; never hand-edit):
  target_va  ref_va  ref_name  source  method  confidence  evidence

Methods, in the order they run:
  string     the pair are the only functions in their builds referencing a given string
             (several such strings strengthen the match; conflicting candidates are dropped)
  constant   the same with distinctive numeric immediates (at least two shared, each unique on both sides)
  named      a string registered or tabled together with exactly one function on each side: a string and a
             function address loaded for the same call (Cmd_AddCommand("name", Func)), or a {name, ..., function}
             entry in a data table (script built-ins, callbacks)
  dispatch   the zone loaders: each build's asset dispatcher (Load_XAssetHeader, the function with the longest
             `if (type == N) call Load_<T>Ptr` chain) and its loaders, paired case by case through the two builds'
             asset-type name tables, since the type numbers differ between builds
  overlap    when nothing above pairs anything more: around each pair, unmatched neighbours whose matched
             neighbours overlap most (Jaccard >= 0.5, at least three in common, mutual best by a margin, sizes
             within a factor of two)
  vtable     classes whose MSVC RTTI survives in both builds (Havok, libraries, some game classes): their
             virtual tables are found through the complete object locators and paired slot by slot when the two
             tables have the same length; a slot's function is followed through jump thunks (incremental linking,
             Arxan) and through functions that only jump to another (a virtual's wrapper, folded away in retail). Runs after the first propagation so that its disagreements with earlier pairs measure their
             precision (match/vtable_check.tsv, read by validate.py); propagation then runs again.
  callee     propagation: a matched pair's unmatched callees pair up when each side has exactly one
             candidate with the same matched-callee signature, or exactly one unmatched callee (whose other matched
             neighbours must then agree: see agree())
  caller     the same, upwards through callers
Propagated pairs must also pass structural checks (shared strings when both reference any, size
ratio, callee count). Every match records its evidence. Nothing is matched on position: the retail build is linked with
whole-program optimization and reordered (docs/retail-builds.md).
"""
import bisect
import collections
import csv
import re
import struct
import sys
from pathlib import Path

import pefile

ROOT = Path(__file__).resolve().parents[2]
csv.field_size_limit(1 << 30)


def read_tsv(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


class Build:
    def __init__(self, build_id, exe):
        self.id = build_id
        a = ROOT / "analysis" / build_id
        rows = read_tsv(a / "functions.tsv")
        self.fn = {}
        for r in rows:
            if r.get("thunk_of"):
                continue
            va = int(r["va"], 16)
            self.fn[va] = {"va": va, "size": int(r["size"] or 0),
                           "name": r.get("pdb_name") or r.get("ghidra_name", ""), "source": r.get("source", "")}
        self.starts = sorted(self.fn)
        pe = pefile.PE(str(exe), fast_load=True)
        self._image = (pe.OPTIONAL_HEADER.ImageBase, pe.get_memory_mapped_image())
        self._code = [(self._image[0] + s.VirtualAddress, self._image[0] + s.VirtualAddress + s.Misc_VirtualSize)
                      for s in pe.sections if s.Characteristics & 0x20000000]
        # Calls through thunks count as calls to the function behind them: an incrementally linked build (XB1
        # test) makes most of its calls through jmp thunks, which Ghidra records as the callee.
        self.callees = collections.defaultdict(set)
        self.callers = collections.defaultdict(set)
        for e in read_tsv(a / "ghidra" / "callgraph.tsv"):
            c, d = int(e["caller"], 16), self.resolve(int(e["callee"], 16))
            if c in self.fn and d in self.fn and c != d:
                self.callees[c].add(d)
                self.callers[d].add(c)
        self._scan(pe)

    def owner(self, addr):
        i = bisect.bisect_right(self.starts, addr) - 1
        if i < 0:
            return None
        f = self.fn[self.starts[i]]
        return f["va"] if addr < f["va"] + max(f["size"], 1) else None

    def resolve(self, va):
        """The function a code address ends up in: follows jmp rel32 and jmp [rip+disp] thunks."""
        base, img = self._image
        for _ in range(8):
            if va in self.fn:
                return va
            if not any(a <= va < b for a, b in self._code):
                return None
            o = va - base
            if not 0 <= o < len(img) - 6:
                return None
            if img[o] == 0xE9:
                va = va + 5 + struct.unpack_from("<i", img, o + 1)[0]
            elif img[o] == 0xFF and img[o + 1] == 0x25:
                p = va + 6 + struct.unpack_from("<i", img, o + 2)[0] - base
                if not 0 <= p < len(img) - 8:
                    return None
                va = struct.unpack_from("<Q", img, p)[0]
            else:
                return None
        return None

    def body(self, va):
        """A function that is nothing but `jmp rel32` to another function (a virtual's wrapper around its
        implementation, getClosestPointVirtual -> getClosestPoint) stands for the function it jumps to; retail
        folds such wrappers away, so a virtual-table slot points at the implementation there."""
        base, img = self._image
        for _ in range(4):
            if va is None or self.fn[va]["size"] != 5 or img[va - base] != 0xE9:
                return va
            nxt = self.resolve(va + 5 + struct.unpack_from("<i", img, va - base + 1)[0])  # often via a thunk
            if nxt is None:
                return va
            va = nxt
        return va

    def _vtables(self, pe):
        """MSVC x64 RTTI: a type descriptor is {vftable, spare, ".?AV<name>@@"}; a complete object locator is
        {signature 1, offset, cdOffset, type descriptor RVA, hierarchy RVA, own RVA}; a virtual table is the
        array of code pointers after a pointer to its locator. Returns {(class, offset, cdOffset): [function]}
        for each class with exactly one table per key; slots that resolve to no function are None."""
        base, img = self._image
        td = {m.start() - 16: m.group()[:-1].decode("latin1")
              for m in re.finditer(rb"\.\?A[VU][\x21-\x7e]{1,400}?@@\x00", img)}
        rdata = [(s.VirtualAddress, s.Misc_VirtualSize) for s in pe.sections if s.Name.rstrip(b"\0") == b".rdata"]
        code = [(base + s.VirtualAddress, base + s.VirtualAddress + s.Misc_VirtualSize)
                for s in pe.sections if s.Characteristics & 0x20000000]
        col = {}
        for o, n in rdata:
            for i in range(o, o + n - 24, 4):
                if img[i] == 1 and img[i + 1:i + 4] == b"\0\0\0":
                    _sig, off, cd, ptd, _pcd, pself = struct.unpack_from("<IIIIII", img, i)
                    if pself == i and ptd in td:
                        col[base + i] = (td[ptd], off, cd)
        tables = collections.defaultdict(list)
        for o, n in rdata:
            for i in range(o, o + n - 16, 8):
                v = struct.unpack_from("<Q", img, i)[0]
                if v not in col:
                    continue
                slots, j = [], i + 8
                while j + 8 <= o + n:
                    f = struct.unpack_from("<Q", img, j)[0]
                    if f in col or not any(a <= f < b for a, b in code):
                        break
                    slots.append(self.body(self.resolve(f)))
                    j += 8
                tables[col[v]].append(slots)
        return {k: v[0] for k, v in tables.items() if len(v) == 1}

    def _scan(self, pe):
        """One x64 disassembly pass over every function: the C strings it references and its distinctive
        immediates. x64 code reaches data RIP-relatively (lea rcx, [rip+disp]), so references are resolved from
        the decoded operands rather than by scanning for absolute addresses as on x86."""
        import capstone
        base = pe.OPTIONAL_HEADER.ImageBase
        size = pe.OPTIONAL_HEADER.SizeOfImage
        # Sections by name can repeat (the Arxan-protected Steam build has two .text sections), so keep every one
        # and read function bytes from the mapped image instead of from a section picked by name.
        data_secs = [s for s in pe.sections if s.Name.rstrip(b"\0") in (b".rdata", b".data")]
        strs = {}
        for s in data_secs:
            d, va = s.get_data(), base + s.VirtualAddress
            for m in re.finditer(rb"[\x20-\x7e\t\n\r]{5,}\x00", d):
                strs[va + m.start()] = m.group()[:-1]
        tva, tdata = self._image
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        md.detail = True
        rip = capstone.x86.X86_REG_RIP
        self.str_refs = collections.defaultdict(set)    # string -> {function}
        self.fn_strs = collections.defaultdict(set)     # function -> {string}
        self.const_refs = collections.defaultdict(set)  # immediate -> {function}
        self.fn_consts = collections.defaultdict(set)
        self.named = collections.defaultdict(set)      # string -> {function it names}: registrations, tables
        self.dispatch = {}  # function -> {case: function called for it}, for chains of `if (x == N) call F`
        for va, f in self.fn.items():
            off = va - tva
            if off < 0 or off >= len(tdata) or f["size"] <= 0:
                continue
            recent = []  # last few RIP-relative targets: ("s", string) or ("f", function)
            case, cases = None, {}
            for ins in md.disasm(tdata[off:off + f["size"]], va):
                if ins.mnemonic == "cmp" and len(ins.operands) == 2 and ins.operands[0].type == capstone.x86.X86_OP_REG \
                        and ins.operands[1].type == capstone.x86.X86_OP_IMM:
                    case = ins.operands[1].imm
                elif ins.mnemonic == "test" and len(ins.operands) == 2 and ins.operands[0].type == capstone.x86.X86_OP_REG \
                        and ins.operands[1].type == capstone.x86.X86_OP_REG and ins.operands[0].reg == ins.operands[1].reg:
                    case = 0
                elif ins.mnemonic == "call" and case is not None:
                    if ins.operands[0].type == capstone.x86.X86_OP_IMM and case not in cases:
                        callee = self.resolve(ins.operands[0].imm)
                        if callee is not None:
                            cases[case] = callee
                    case = None
                if ins.mnemonic.startswith("call") or ins.mnemonic.startswith("j"):
                    recent = []  # a registration's arguments are loaded between two calls
                for op in ins.operands:
                    if op.type == capstone.x86.X86_OP_MEM and op.mem.base == rip and op.mem.index == 0:
                        target = ins.address + ins.size + op.mem.disp
                        s = strs.get(target)
                        if s is not None:
                            self.str_refs[s].add(va)
                            self.fn_strs[va].add(s)
                            recent.append(("s", s))
                        elif ins.mnemonic == "lea" and self.resolve(target) is not None:
                            recent.append(("f", self.resolve(target)))
                        kinds = {k for k, _ in recent[-4:]}
                        if kinds == {"s", "f"}:
                            names = [x for k, x in recent[-4:] if k == "s"]
                            funcs = [x for k, x in recent[-4:] if k == "f"]
                            if len(names) == 1 and len(funcs) == 1:
                                self.named[names[0]].add(funcs[0])
                                recent = []
                    elif op.type == capstone.x86.X86_OP_IMM:
                        v = op.imm & 0xFFFFFFFFFFFFFFFF
                        if v < 0x10000 or v > 0xFFFFFFFFFFFF0000 or base <= v < base + size:
                            continue
                        if 0xFFFF0000 <= v <= 0xFFFFFFFF:
                            continue  # small negative 32-bit values
                        if v & (v - 1) == 0 or (v + 1) & v == 0:
                            continue  # powers of two and low-bit masks are everywhere
                        self.const_refs[v].add(va)
                        self.fn_consts[va].add(v)
            if len(cases) >= 32:
                self.dispatch[va] = cases
        # data tables of {const char *name; ...; function pointer} (script built-ins, command and callback tables)
        for sec in data_secs:
            d = sec.get_data()
            for i in range(0, len(d) - 32, 8):
                sv = struct.unpack_from("<Q", d, i)[0]
                st = strs.get(sv)
                if st is None:
                    continue
                for k in (8, 16, 24):
                    fv = struct.unpack_from("<Q", d, i + k)[0]
                    fr = self.resolve(fv)
                    if fr is not None:
                        self.named[st].add(fr)
                        break
                    if strs.get(fv) is not None:
                        break  # next entry's name: no function in this entry
        self.vtables = self._vtables(pe)
        self.asset_names = self._asset_names()

    def _asset_names(self):
        """IW8's asset-type name table (g_assetNames: "physicslibrary", "physicssfxeventasset", ... in XAssetType
        order) as a list, or None. Both builds keep it; their type numbers differ, their names do not."""
        base, img = self._image
        first = b"physicslibrary\0"
        for m in re.finditer(re.escape(first), img):
            for q in re.finditer(re.escape(struct.pack("<Q", base + m.start())), img):
                names, i = [], q.start()
                while i + 8 <= len(img):
                    o = struct.unpack_from("<Q", img, i)[0] - base
                    if not 0 < o < len(img):
                        break
                    name = img[o:img.find(b"\0", o)]
                    if not re.fullmatch(rb"[a-z0-9_]{2,40}", name):
                        break
                    names.append(name.decode())
                    i += 8
                if len(names) >= 32:
                    return names
        return None


def run(ref, tgt, same_compiler=False, without=()):
    """Pairs tgt's functions with ref's. Returns ({tgt va: (ref va, method, confidence, evidence)}, {tgt va: (ref
    va, class slot)} from the virtual tables, propagation rounds). Methods named in `without` accept nothing, which
    is how each method's pairs are checked against the others (tools/match/crosscheck.py)."""
    match = {}       # tgt va -> (ref va, method, confidence, evidence)
    matched_ref = {}  # ref va -> tgt va
    tsig_cache, rsig_cache = {}, {}  # see tsig()

    size_lo, size_hi = (0.5, 2.0) if same_compiler else (0.15, 6.0)

    def compatible(t, r):
        """Cheap structural checks a propagated pair must pass."""
        ts, rs = tgt.fn_strs.get(t, set()), ref.fn_strs.get(r, set())
        if ts and rs and not (ts & rs):
            return False  # both reference strings, none in common
        if ts and not rs:
            return False  # target has strings the reference function never references
        tz, rz = tgt.fn[t]["size"], ref.fn[r]["size"]
        if tz and rz and not (size_lo <= tz / rz <= size_hi):
            return False
        tc, rc = len(tgt.callees[t]), len(ref.callees[r])
        if max(tc, rc) >= 4 and min(tc, rc) * 4 < max(tc, rc):
            return False
        return True

    def accept(t, r, method, conf, ev):
        if method in without or t in match or r in matched_ref:
            return False
        if method != "string" and not compatible(t, r):
            return False
        match[t] = (r, method, conf, ev)
        matched_ref[r] = t
        for v in tgt.callers[t] | tgt.callees[t]:  # their matched neighbours just changed
            tsig_cache.pop(v, None)
        for v in ref.callers[r] | ref.callees[r]:
            rsig_cache.pop(v, None)
        return True

    # 1. unique strings
    votes = collections.defaultdict(lambda: collections.defaultdict(list))  # tgt -> ref -> [strings]
    for s, rfs in ref.str_refs.items():
        tfs = tgt.str_refs.get(s)
        if len(rfs) == 1 and tfs and len(tfs) == 1:
            votes[next(iter(tfs))][next(iter(rfs))].append(s)
    by_ref = collections.defaultdict(set)
    for t, cands in votes.items():
        for r in cands:
            by_ref[r].add(t)
    for t, cands in votes.items():
        if len(cands) != 1:
            continue  # target function pulled toward several reference functions: inlining, skip
        r, ss = next(iter(cands.items()))
        if len(by_ref[r]) != 1:
            continue  # reference function's strings spread over several target functions
        conf = min(0.99, 0.80 + 0.05 * len(ss))
        accept(t, r, "string", conf, f"{len(ss)} unique string(s): " + repr(ss[0][:60].decode("latin1")))
    n_string = len(match)

    # 1b. unique numeric constants: same rules as strings, but a pair needs two constants (one is too weak)
    cvotes = collections.defaultdict(lambda: collections.defaultdict(list))
    for v, rfs in ref.const_refs.items():
        tfs = tgt.const_refs.get(v)
        if len(rfs) == 1 and tfs and len(tfs) == 1:
            cvotes[next(iter(tfs))][next(iter(rfs))].append(v)
    cby_ref = collections.defaultdict(set)
    for t, cands in cvotes.items():
        for r in cands:
            cby_ref[r].add(t)
    for t, cands in cvotes.items():
        if len(cands) != 1:
            continue
        r, vs = next(iter(cands.items()))
        if len(cby_ref[r]) != 1 or len(vs) < 2:
            continue
        accept(t, r, "constant", min(0.95, 0.75 + 0.05 * len(vs)),
               f"{len(vs)} unique constant(s): " + ", ".join(f"{v:#x}" for v in vs[:4]))

    # 1b'. the zone loaders: the asset dispatcher (Load_XAssetHeader, `if (type == N) Load_<T>Ptr()` for every
    # asset type) is the function with the longest such chain; its loaders pair through the asset-type names
    if tgt.asset_names and ref.asset_names and tgt.dispatch and ref.dispatch:
        td = max(tgt.dispatch, key=lambda v: len(tgt.dispatch[v]))
        rd_ = max(ref.dispatch, key=lambda v: len(ref.dispatch[v]))
        tcases, rcases = tgt.dispatch[td], ref.dispatch[rd_]
        if len(tcases) * 2 >= len(tgt.asset_names) and len(rcases) * 2 >= len(ref.asset_names):
            accept(td, rd_, "dispatch", 0.95, f"asset dispatcher: {len(tcases)} and {len(rcases)} type cases")
            rtype = {n: i for i, n in enumerate(ref.asset_names)}
            for i, name in enumerate(tgt.asset_names):
                j = rtype.get(name)
                if j is not None and i in tcases and j in rcases:
                    accept(tcases[i], rcases[j], "dispatch", 0.95,
                           f"asset dispatcher's case for {name!r} (type {i} here, {j} in the reference)")

    # 1c. names attached to functions by registrations (Cmd_AddCommand("name", Func)) and data tables
    nvotes = collections.defaultdict(lambda: collections.defaultdict(list))
    for st, rfs in ref.named.items():
        tfs = tgt.named.get(st)
        if len(rfs) == 1 and tfs and len(tfs) == 1:
            nvotes[next(iter(tfs))][next(iter(rfs))].append(st)
    nby_ref = collections.defaultdict(set)
    for t, cands in nvotes.items():
        for r in cands:
            nby_ref[r].add(t)
    for t, cands in nvotes.items():
        if len(cands) != 1:
            continue
        r, ss = next(iter(cands.items()))
        if len(nby_ref[r]) != 1:
            continue
        accept(t, r, "named", min(0.97, 0.85 + 0.04 * len(ss)),
               f"registered/tabled under {len(ss)} name(s): " + repr(ss[0][:60].decode("latin1")))

    # 2./3. call-graph propagation until nothing changes
    def tsig(x):
        """A target function's matched neighbours as reference addresses: (callees, callers). Cached; accept()
        drops the entries of the neighbours of every function it pairs, the only time a signature changes."""
        if x not in tsig_cache:
            tsig_cache[x] = (frozenset(match[v][0] for v in tgt.callees[x] if v in match),
                             frozenset(match[v][0] for v in tgt.callers[x] if v in match))
        return tsig_cache[x]

    def rsig(y):
        if y not in rsig_cache:
            rsig_cache[y] = (frozenset(v for v in ref.callees[y] if v in matched_ref),
                             frozenset(v for v in ref.callers[y] if v in matched_ref))
        return rsig_cache[y]

    def agree(x, y, r):
        """Whether an `only unmatched` pair's other matched neighbours agree. Where inlining differs, the one
        unmatched callee left on each side can be two different functions (a stream-alignment helper and
        Postload_Stream); their other matched neighbours then share little. Both with some: Jaccard >= 0.5. Neither
        with any: sizes within a factor of two. Only one with some: no."""
        a = (tsig(x)[0] | tsig(x)[1]) - {r}
        b = (rsig(y)[0] | rsig(y)[1]) - {r}
        if a and b:
            return len(a & b) >= 0.5 * len(a | b)
        if a or b:
            return False
        tz, rz = tgt.fn[x]["size"], ref.fn[y]["size"]
        return bool(tz and rz and 0.5 <= tz / rz <= 2.0)

    def propagate():
        rounds = 0
        while True:
            rounds += 1
            added = 0
            for direction in ("callee", "caller"):
                for t, (r, *_rest) in list(match.items()):
                    tn = [x for x in (tgt.callees[t] if direction == "callee" else tgt.callers[t]) if x not in match]
                    rn = [x for x in (ref.callees[r] if direction == "callee" else ref.callers[r]) if x not in matched_ref]
                    if not tn or not rn:
                        continue
                    if len(tn) == 1 and len(rn) == 1:
                        if agree(tn[0], rn[0], r) and \
                                accept(tn[0], rn[0], direction, 0.75, f"only unmatched {direction} of {ref.fn[r]['name']}"):
                            added += 1
                        continue
                    # pair by matched-neighbour signature when it is unique on both sides
                    tby = collections.defaultdict(list)
                    for x in tn:
                        tby[tsig(x)].append(x)
                    rby = collections.defaultdict(list)
                    for x in rn:
                        rby[rsig(x)].append(x)
                    for sig, txs in tby.items():
                        if len(txs) == 1 and len(rby.get(sig, [])) == 1 and (sig[0] or len(sig[1]) > 1):
                            if accept(txs[0], rby[sig][0], direction, 0.85,
                                      f"{direction} of {ref.fn[r]['name']} with the same {len(sig[0])} matched callees "
                                      f"and {len(sig[1])} matched callers"):
                                added += 1
            if not added:
                added = overlap()
            if not added:
                break

        return rounds


    def overlap():
        """Pairs the exact signatures leave: around each matched pair, an unmatched neighbour on each side whose
        matched neighbours overlap most with the other's (Jaccard), each the other's best by a clear margin and
        sharing at least three matched neighbours, and the two within a factor of two in size. Widely called helpers (stream push/pop, allocators) never have
        identical neighbour sets in two builds, so the exact signature never pairs them."""
        added = 0
        for direction in ("callee", "caller"):
            for t, (r, *_rest) in list(match.items()):
                tn = [x for x in (tgt.callees[t] if direction == "callee" else tgt.callers[t]) if x not in match]
                rn = [x for x in (ref.callees[r] if direction == "callee" else ref.callers[r]) if x not in matched_ref]
                if not tn or not rn or len(tn) > 64 or len(rn) > 64:
                    continue
                tsets = {x: tsig(x)[0] | tsig(x)[1] for x in tn}
                rsets = {y: rsig(y)[0] | rsig(y)[1] for y in rn}
                score = {}
                for x, a in tsets.items():
                    for y, b in rsets.items():
                        common = len(a & b)
                        if common >= 3:
                            score[x, y] = common / len(a | b)
                best_t, best_r = {}, {}
                for (x, y), v in score.items():
                    for best, k in ((best_t, x), (best_r, y)):
                        prev = best.get(k)
                        if prev is None:
                            best[k] = ((x, y), v, 0.0)
                        elif v > prev[1]:
                            best[k] = ((x, y), v, prev[1])
                        elif v > prev[2]:
                            best[k] = (prev[0], prev[1], v)
                for x, ((_, y), v, second) in best_t.items():
                    pr = best_r.get(y)
                    if pr is None or pr[0] != (x, y) or v < 0.5 or second > 0.7 * v or pr[2] > 0.7 * v:
                        continue
                    if x in match or y in matched_ref:
                        continue
                    tz, rz = tgt.fn[x]["size"], ref.fn[y]["size"]
                    if not (tz and rz and 0.5 <= tz / rz <= 2.0):
                        continue  # neighbours alone can't tell two helpers called from the same places apart
                    if accept(x, y, "overlap", 0.7, f"{direction} of {ref.fn[r]['name']}: {v:.2f} of its matched "
                              f"neighbours in common, next best {max(second, pr[2]):.2f}"):
                        added += 1
        return added

    rounds = propagate()

    # 4. virtual tables, then check the earlier pairs against them, then propagate again
    vt_pairs = collections.defaultdict(set)
    vt_back = collections.defaultdict(set)
    vt_class = {}
    for key, tslots in tgt.vtables.items():
        rslots = ref.vtables.get(key)
        if rslots is None or len(rslots) != len(tslots):
            continue  # a virtual added or removed between the builds shifts the slots: skip the class
        for i, (a, b) in enumerate(zip(tslots, rslots)):
            if a is not None and b is not None:
                vt_pairs[a].add(b)
                vt_back[b].add(a)
                vt_class.setdefault(a, f"{key[0]}+{key[1]:#x} slot {i}")
    vt_ok = {a: next(iter(b)) for a, b in vt_pairs.items() if len(b) == 1 and len(vt_back[next(iter(b))]) == 1}
    for a, b in vt_ok.items():
        accept(a, b, "vtable", 0.95, f"slot of {vt_class[a]}")
    rounds += propagate()
    return match, {a: (b, vt_class[a]) for a, b in vt_ok.items()}, rounds


def main():
    ref_id, tgt_id = sys.argv[1], sys.argv[2]
    originals = Path(sys.argv[sys.argv.index("--originals") + 1]) if "--originals" in sys.argv \
        else ROOT / ".work" / "originals"
    ref = Build(ref_id, originals / f"{ref_id}.exe")
    tgt = Build(tgt_id, originals / f"{tgt_id}.exe")
    match, vt, rounds = run(ref, tgt, "--same-compiler" in sys.argv)

    out = ROOT / "analysis" / tgt_id / "match"
    out.mkdir(parents=True, exist_ok=True)
    with open(out / "vtable_check.tsv", "w", newline="\n") as f:
        f.write("target_va\tvtable_ref_va\tclass_slot\n")
        for a in sorted(vt):
            f.write(f"{a:09X}\t{vt[a][0]:09X}\t{vt[a][1]}\n")
    with open(out / "functions.tsv", "w", newline="\n") as f:
        f.write("target_va\tref_build\tref_va\tref_name\tsource\tmethod\tconfidence\tevidence\n")
        for t in sorted(match):
            r, method, conf, ev = match[t]
            rf = ref.fn[r]
            f.write(f"{t:09X}\t{ref_id}\t{r:09X}\t{rf['name']}\t{rf['source']}\t{method}\t{conf:.2f}\t"
                    f"{ev.replace(chr(9), ' ').replace(chr(10), ' ')}\n")
    methods = collections.Counter(m[1] for m in match.values())
    print(f"{tgt_id} <- {ref_id}: {len(match):,} of {len(tgt.fn):,} target functions matched "
          f"({100 * len(match) / len(tgt.fn):.1f}%); by method {dict(methods)}; propagation rounds {rounds}")


if __name__ == "__main__":
    main()
