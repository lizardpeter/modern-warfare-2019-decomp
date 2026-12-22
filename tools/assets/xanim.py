#!/usr/bin/env python3
"""Read animations (XAnimParts, type 7) and evaluate them as TU67 does. Rules: docs/assets/animations.md.

    python3 tools/assets/xanim.py <zone.ff> [--oodle DLL] [--sample T]     list the zone's animations

`read_xanim(read, address, strings)` reads one loaded XAnimParts (read(address, n) -> bytes; strings: the zone's
script strings, 1-based ids). `calc_parts(anim, t, weight)` is the game's evaluator into a rotTransArray (per bone
[quat x, y, z, w, trans x, y, z, trans weight] of float32, not normalised); `sample(anim, t)` gives each bone's unit
local rotation and translation offset.
"""
from __future__ import annotations

import argparse
import struct
import sys
from bisect import bisect_right
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent / "loaders"))

F32 = np.float32
QUAT_SCALE = F32(3.051851e-05)      # 1 / 32767
COARSE = 0x40                       # from this many keys, 256+ frame animations split their frame index table

# bone classes, in the order of the counts at +0x81..+0x89 and of the bone names
NO_QUAT, HALF_QUAT, FULL_QUAT, HALF_QUAT_ONE, FULL_QUAT_ONE, SMALL_TRANS, TRANS, TRANS_ONE, NO_TRANS = range(9)


@dataclass
class XAnim:
    name: str
    numframes: int                 # frame intervals: numframes + 1 frames
    framerate: float
    frequency: float
    flags: int
    bone_count: tuple              # 9 classes (+0x81..+0x89)
    names: list
    notify: list
    data_byte: bytes
    data_short: list               # u16
    data_int: bytes                # float32
    random_data_short: list        # i16
    random_data_byte: bytes
    random_data_int: bytes
    indices: list                  # u8 under 256 frames, else u16
    delta: dict | None = None      # root motion: {"trans", "quat2", "quat"}, each None or a dict (read_delta)
    raw: dict = field(default_factory=dict)


def read_xanim(read, a: int, strings=None) -> XAnim:
    h = read(a, 0xA8)
    q = lambda o: struct.unpack_from("<Q", h, o)[0]
    numframes = struct.unpack_from("<H", h, 0x7E)[0]
    big = numframes >= 0x100
    total = h[0x8A]

    def arr(p, n, unit, fmt=None):
        if not p or n <= 0:
            return b"" if fmt is None else []
        d = read(p, n * unit)
        return d if fmt is None else list(struct.unpack(f"<{n}{fmt}", d))

    def name(i):
        return strings[i - 1] if strings and 0 < i <= len(strings) else i

    names = [name(x) for x in arr(q(0x08), total, 4, "I")]
    notify = []
    if q(0x48):
        for i in range(h[0x8B]):
            nid, t = struct.unpack("<If", read(q(0x48) + 8 * i, 8))
            notify.append((name(nid), t))
    cname = bytearray()
    p = q(0)
    while p:
        c = read(p, 1)[0]
        if not c:
            break
        cname.append(c)
        p += 1
    return XAnim(
        name=cname.decode("latin1"), numframes=numframes,
        framerate=struct.unpack_from("<f", h, 0x6C)[0], frequency=struct.unpack_from("<f", h, 0x70)[0],
        flags=h[0x80], bone_count=tuple(h[0x81:0x8A]), names=names, notify=notify,
        data_byte=arr(q(0x10), struct.unpack_from("<I", h, 0x74)[0], 1),
        data_short=arr(q(0x18), struct.unpack_from("<H", h, 0x78)[0], 2, "H"),
        data_int=arr(q(0x20), struct.unpack_from("<H", h, 0x7A)[0], 4),
        random_data_short=arr(q(0x28), struct.unpack_from("<I", h, 0x60)[0], 2, "h"),
        random_data_byte=arr(q(0x30), struct.unpack_from("<I", h, 0x64)[0], 1),
        random_data_int=arr(q(0x38), struct.unpack_from("<H", h, 0x7C)[0], 4),
        indices=arr(q(0x40), struct.unpack_from("<I", h, 0x68)[0], 2 if big else 1, "H" if big else "B"),
        delta=read_delta(read, q(0x58), big) if q(0x58) else None,
        raw={"address": a})


def read_delta(read, p, big: bool):
    """The delta part (+0x58, 0x18 bytes: translation, 2D rotation, 3D rotation; loaders 142E53740, 142E53E70,
    142E53840, 142E538E0). Each part starts with u16 keys - 1; 0 means one value inline at +8 (3 x f32, 2 x s16,
    4 x s16). Otherwise the translation has mins (3 x f32 at +8), size (+0x14) and a key pointer (+0x20), the
    rotations a key pointer at +8; the frame index table (keys entries, u8 or u16 as the animation's) follows the
    header (translation +0x28, rotations +0x10). Translation keys are 3 x u8 when the byte at +2 is set, else
    3 x u16; rotation keys 2 or 4 x s16."""
    u16 = lambda a: struct.unpack("<H", read(a, 2))[0]
    q = lambda a: struct.unpack("<Q", read(a, 8))[0]

    def idx(a, n):
        return list(read(a, n + 1)) if not big else list(struct.unpack(f"<{n + 1}H", read(a, 2 * n + 2)))
    out = {"trans": None, "quat2": None, "quat": None}
    t = q(p)
    if t:
        size, small = u16(t), read(t + 2, 1)[0]
        if not size:
            out["trans"] = {"frame0": struct.unpack("<3f", read(t + 8, 12))}
        else:
            keys = list(read(q(t + 0x20), 3 * (size + 1))) if small else \
                list(struct.unpack(f"<{3 * (size + 1)}H", read(q(t + 0x20), 6 * (size + 1))))
            out["trans"] = {"mins": struct.unpack("<3f", read(t + 8, 12)), "size": struct.unpack("<3f", read(t + 0x14, 12)),
                            "small": bool(small), "indices": idx(t + 0x28, size), "keys": keys}
    for off, comps, key in ((8, 2, "quat2"), (0x10, 4, "quat")):
        r = q(p + off)
        if not r:
            continue
        size = u16(r)
        if not size:
            out[key] = {"frame0": struct.unpack(f"<{comps}h", read(r + 8, 2 * comps))}
        else:
            out[key] = {"indices": idx(r + 0x10, size),
                        "keys": list(struct.unpack(f"<{comps * (size + 1)}h", read(q(r + 8), 2 * comps * (size + 1))))}
    return out


def _find(table, frame):
    i = bisect_right(table, frame) - 1
    return max(0, min(i, len(table) - 2))


class _Cursor:
    def __init__(self, anim):
        self.a, self.db, self.ds, self.di, self.rs, self.rb, self.ix = anim, 0, 0, 0, 0, 0, 0

    def byte(self):
        self.db += 1
        return self.a.data_byte[self.db - 1]

    def short(self):
        self.ds += 1
        return self.a.data_short[self.ds - 1]

    def floats(self, n):
        v = struct.unpack_from(f"<{n}f", self.a.data_int, self.di)
        self.di += 4 * n
        return [F32(x) for x in v]


def _interval(c, n, frame, frame_f, last):
    """A keyed part's frame index table (n + 1 entries for n + 1 keys) -> (key, fraction); `last` takes key n."""
    a = c.a
    if a.numframes < 0x100:
        table = list(a.data_byte[c.db:c.db + n + 1])
        c.db += n + 1
    elif n < COARSE:
        table = a.data_short[c.ds:c.ds + n + 1]
        c.ds += n + 1
    else:
        m = ((n - 1) >> 8) + 2
        coarse = a.data_short[c.ds:c.ds + m]
        c.ds += m
        full = a.indices[c.ix:c.ix + n + 1]
        c.ix += n + 1
        if last:
            return n, None
        j = _find(coarse, frame)
        fine = full[256 * j:256 * j + min(n - 256 * j, 256) + 1]
        k = _find(fine, frame)
        lo, hi = fine[k], fine[k + 1]
        return 256 * j + k, (frame_f - F32(lo)) / F32(int(hi) - int(lo))
    if last:
        return n, None
    i = _find(table, frame)
    return i, (frame_f - F32(table[i])) / F32(int(table[i + 1]) - int(table[i]))


def _add_rotation(out, b, v, w):
    """Weighted add of quaternion v to the bone's accumulator, flipped into the accumulator's hemisphere: the sign
    of (x·ax + y·ay) + (z·az + w·aw) in float32, -0 counting as negative (1440FA240)."""
    acc = out[b, :4]
    d = (v[0] * acc[0] + v[1] * acc[1]) + (v[2] * acc[2] + v[3] * acc[3])
    neg = np.signbit(d)
    for j in range(4):
        x = -v[j] if neg else v[j]
        out[b, j] = x * w + acc[j]


IDENTITY = (F32(0.0), F32(0.0), F32(0.0), F32(1.0))


def _apply_rotation(out, b, v, w):
    """Additive rotation (dispatcher mode 2: 1440F57D0, 1440F8F20, 1440FD4B0): the key is moved into the w >= 0
    hemisphere, blended from the identity by the weight, normalised, and multiplied onto the accumulator,
    `acc = acc * n`. Accumulator components that are exactly 0 count as the identity's (blendvps on == 0)."""
    s = F32(-1.0) if np.signbit(v[3] + F32(0.0) + F32(0.0)) else F32(1.0)
    one_minus = F32(1.0) - w
    u = [(s * w) * v[j] + one_minus * IDENTITY[j] for j in range(4)]
    length = np.sqrt((u[0] * u[0] + u[1] * u[1]) + (u[2] * u[2] + u[3] * u[3]), dtype=F32)
    n = [u[j] / length for j in range(4)]
    a = [IDENTITY[j] if out[b, j] == 0 else out[b, j] for j in range(4)]
    _multiply_on(out[b], a, n)


def _multiply_on(row, a, n):
    """row's rotation = a * n, as 1440F57D0, 1441008A0, 144103950 and 144103A80 all order it."""
    d = (n[0] * a[0] + n[1] * a[1]) + (n[2] * a[2] + F32(0.0))
    row[0], row[1], row[2], row[3] = ((n[2] * a[1] - n[1] * a[2]) + (a[3] * n[0] + n[3] * a[0]),
                                      (n[0] * a[2] - n[2] * a[0]) + (a[3] * n[1] + n[3] * a[1]),
                                      (n[1] * a[0] - n[0] * a[1]) + (a[3] * n[2] + n[3] * a[2]),
                                      a[3] * n[3] - d)


def _blend_rotation(out, b, v, w):
    """Blend toward the key (dispatcher mode 1: 1440F4320, 1440F7890, 1440FBA80): the key takes the sign of
    (x·ax + y·ay) + (z·az + w·aw), then `acc = (key - acc) × weight + acc` per component."""
    acc = out[b, :4].copy()
    d = (acc[0] * v[0] + acc[1] * v[1]) + (acc[2] * v[2] + acc[3] * v[3])
    neg = np.signbit(d)
    for j in range(4):
        k = -v[j] if neg else v[j]
        out[b, j] = (k - acc[j]) * w + acc[j]


def _blend_translation(out, b, v, w):
    acc = out[b, 4:8].copy()
    for j in range(4):
        out[b, 4 + j] = (v[j] - acc[j]) * w + acc[j]


def calc_parts(anim: XAnim, t: float, weight: float = 1.0, bones: int | None = None, anim_to_model=None,
               mode: int = 0, out=None):
    """mode 0: ordinary (weighted sum); mode 1: blend toward this animation; mode 2: additive (rotations
    multiplied on). The dispatcher 144104C00 picks the mode."""
    total = sum(anim.bone_count[:NO_TRANS + 1]) if anim.bone_count else 0
    total = max(total, len(anim.names))
    if anim_to_model is None:
        anim_to_model = list(range(len(anim.names)))
    if out is None:
        out = np.zeros((bones if bones is not None else max(anim_to_model, default=-1) + 1, 8), dtype=F32)
    w = F32(weight)
    last = t == 1.0 or anim.numframes == 0
    tf = F32(t)
    frame_f = F32(anim.numframes) * tf
    frame = int(frame_f)
    c = _Cursor(anim)
    bc = anim.bone_count
    zero = F32(0.0)
    part = 0
    add = (_add_rotation, _blend_rotation, _apply_rotation)[mode]
    for _ in range(bc[NO_QUAT]):
        b = anim_to_model[part]
        if mode == 0:
            out[b, 3] = (-w if out[b, 3] < 0 else w) + out[b, 3]
        elif mode == 1:
            for j in range(4):
                out[b, j] = (IDENTITY[j] - out[b, j]) * w + out[b, j]
        part += 1
    for group, comps in ((HALF_QUAT, 2), (FULL_QUAT, 4)):
        for _ in range(bc[group]):
            b = anim_to_model[part]
            n = c.short()
            i, f = _interval(c, n, frame, frame_f, last)
            keys = anim.random_data_short[c.rs:c.rs + comps * (n + 1)]
            c.rs += comps * (n + 1)
            k0 = [F32(x) * QUAT_SCALE for x in keys[comps * i:comps * i + comps]]
            if last:
                v = k0
            else:
                k1 = [F32(x) * QUAT_SCALE for x in keys[comps * (i + 1):comps * (i + 1) + comps]]
                v = [(k1[j] - k0[j]) * f + k0[j] for j in range(comps)]
            if comps == 2:
                z0 = zero if last else f * zero + zero
                v = [z0, z0] + v
            add(out, b, v, w)
            part += 1
    for group, comps in ((HALF_QUAT_ONE, 2), (FULL_QUAT_ONE, 4)):
        for _ in range(bc[group]):
            b = anim_to_model[part]
            v = [F32(struct.unpack("<h", struct.pack("<H", c.short()))[0]) * QUAT_SCALE for _ in range(comps)]
            if comps == 2:
                v = [zero, zero] + v
            add(out, b, v, w)
            part += 1
    for group in (SMALL_TRANS, TRANS):
        for _ in range(bc[group]):
            b = anim_to_model[c.byte()]
            n = c.short()
            i, f = _interval(c, n, frame, frame_f, last)
            mins = c.floats(3)
            size = c.floats(3)
            if group == SMALL_TRANS:
                keys = list(anim.random_data_byte[c.rb:c.rb + 3 * (n + 1)])
                c.rb += 3 * (n + 1)
            else:
                keys = [x & 0xFFFF for x in anim.random_data_short[c.rs:c.rs + 3 * (n + 1)]]
                c.rs += 3 * (n + 1)
            k0 = [F32(x) for x in keys[3 * i:3 * i + 3]]
            if last:
                v = [k0[j] * size[j] + mins[j] for j in range(3)]
            else:
                k1 = [F32(x) for x in keys[3 * (i + 1):3 * (i + 1) + 3]]
                v = [((k1[j] - k0[j]) * f + k0[j]) * size[j] + mins[j] for j in range(3)]
            if mode == 1:
                _blend_translation(out, b, v + [F32(1.0)], w)
                continue
            for j in range(3):
                out[b, 4 + j] = w * v[j] + out[b, 4 + j]
            out[b, 7] = w * F32(1.0) + out[b, 7]
    for _ in range(bc[TRANS_ONE]):
        b = anim_to_model[c.byte()]
        v = c.floats(3)
        if mode == 1:
            _blend_translation(out, b, v + [F32(1.0)], w)
            continue
        for j in range(3):
            out[b, 4 + j] = w * v[j] + out[b, 4 + j]
        out[b, 7] = w + out[b, 7]
    for _ in range(bc[NO_TRANS]):
        b = anim_to_model[c.byte()]
        if mode == 1:
            _blend_translation(out, b, [F32(0.0), F32(0.0), F32(0.0), F32(1.0)], w)
            continue
        out[b, 7] = w + out[b, 7]
    return out


FLAG_LOOP, FLAG_DELTA_2D, FLAG_DELTA_3D = 1, 2, 4    # +0x80


def _delta_key(d, frame, frame_f):
    table = d["indices"]
    i = _find(table, frame)
    return i, (frame_f - F32(table[i])) / F32(int(table[i + 1]) - int(table[i]))


def _delta_rot(anim, t, comps):
    d = anim.delta[("quat2" if comps == 2 else "quat")] if anim.delta else None
    if d is None:
        return [F32(0.0)] * (comps - 1) + [F32(32767.0)]
    if "frame0" in d:
        return [F32(x) for x in d["frame0"]]
    keys, n = d["keys"], len(d["indices"]) - 1
    if t == 1.0 or anim.numframes == 0:
        return [F32(x) for x in keys[comps * n:comps * n + comps]]
    frame_f = F32(anim.numframes) * F32(t)
    i, f = _delta_key(d, int(frame_f), frame_f)
    k0, k1 = keys[comps * i:comps * i + comps], keys[comps * (i + 1):comps * (i + 1) + comps]
    return [F32(int(k1[j]) - int(k0[j])) * f + F32(k0[j]) for j in range(comps)]


def _delta_pos(anim, t):
    d = anim.delta["trans"] if anim.delta else None
    if d is None:
        return [F32(0.0)] * 3
    if "frame0" in d:
        return [F32(x) for x in d["frame0"]]
    keys, n = d["keys"], len(d["indices"]) - 1
    mins, size = [F32(x) for x in d["mins"]], [F32(x) for x in d["size"]]
    if t == 1.0 or anim.numframes == 0:
        return [size[j] * F32(keys[3 * n + j]) + mins[j] for j in range(3)]
    frame_f = F32(anim.numframes) * F32(t)
    i, f = _delta_key(d, int(frame_f), frame_f)
    k0, k1 = keys[3 * i:3 * i + 3], keys[3 * (i + 1):3 * (i + 1) + 3]
    return [((F32(k1[j]) - F32(k0[j])) * f + F32(k0[j])) * size[j] + mins[j] for j in range(3)]


def divide_by_trans_weight(out):
    """What a parent node does to its buffer once its children are summed in (144104A60, mode 0): every row whose
    transWeight is not 0 is multiplied by 1/transWeight (rotation and translation alike), transWeight 1. Rotations
    are not normalised here; the skeleton step normalises them (skin.py)."""
    for r in out:
        if r[7] != 0:
            s = F32(F32(1) / r[7])
            r[:7] = r[:7] * s
            r[7] = F32(1)
    return out


def calc_parent(children, out, flags=0):
    """A parent node of plain leaves under the tree's root (1441050D0, then 144104A60), weight 1.

    children: (anim, t, weight, anim_to_model) of the children whose weight is not 0, in sibling order. The parent
    normalises its children's weights unless its flags (+0x20) have bit 0x20, or bit 0x8000 and the children's
    weights summed in order stay under 0.999. One child: evaluated straight into `out` at weight 1 when the parent
    normalises, else at its own weight; nothing more. Several: each at its own weight, then divide_by_trans_weight,
    either way. Checked against the game (tests/assets/xanim_tree_check.py); a parent below the root (weight other
    than 1) is not."""
    normalising = not flags & 0x20
    if normalising and flags & 0x8000:
        total, normalising = F32(0), False
        for c in children:
            total = F32(total + F32(c[2]))
            if total >= F32(0.999):
                normalising = True
                break
    if len(children) == 1:
        anim, t, w, a2m = children[0]
        calc_parts(anim, t, 1.0 if normalising else w, anim_to_model=a2m, out=out)
        return out
    for anim, t, w, a2m in children:
        calc_parts(anim, t, w, anim_to_model=a2m, out=out)
    return divide_by_trans_weight(out)


def rsqrt(x):
    """rsqrtss as the emulator (QEMU) computes it: 1 / sqrt(x), each rounded to float32. A real CPU's rsqrtss is a
    12-bit approximation that differs between CPUs (docs/assets/animations.md 5)."""
    return F32(F32(1) / np.sqrt(F32(x)))


def _sign_dot(d, s):
    """The hemisphere test of 144100A60 / 144100B40: the sign bit of (d0 s0 + d1 s1) + (d2 s2 + d3 s3)."""
    dot = (d[0] * s[0] + d[1] * s[1]) + (d[2] * s[2] + d[3] * s[3])
    return np.signbit(dot)


def accumulate(src, dst, w, normalise):
    """A child's buffer into its parent's, row by row. normalise (144100A60): rotation scaled to unit length times
    w (the game's 1/sqrt is rsqrtss) and flipped into dst's hemisphere, translation x w / transWeight, transWeight
    + w. Otherwise (144100B40): rotation flipped and x w, translation and transWeight x w, all added."""
    w = F32(w)
    for s, d in zip(src, dst):
        if normalise:
            n = (s[3] * s[3] + s[2] * s[2]) + (s[0] * s[0] + s[1] * s[1])
            if n != 0:
                k = F32(rsqrt(n) * w)
                flip = _sign_dot(d, s)
                for j in range(4):
                    v = -s[j] if flip else s[j]
                    d[j] = v * k + d[j]
            if s[7] != 0:
                f = F32(w / s[7])
                for j in range(4, 7):
                    d[j] = f * s[j] + d[j]
                d[7] = w + d[7]
        else:
            flip = _sign_dot(d, s)
            for j in range(4):
                v = -s[j] if flip else s[j]
                d[j] = v * w + d[j]
            for j in range(4, 8):
                d[j] = w * s[j] + d[j]
    return dst


def _scaled_delta_on(s, d, w, a):
    """An additive rotation s, whose length is its weight, multiplied onto a into d (144103950; inlined in
    144103A80): s to unit length n, x y z times k = w * |s|, w blended from +-1 (n.w's sign) by k."""
    if (s[3] * s[3] + s[2] * s[2]) + (s[0] * s[0] + s[1] * s[1]) == 0:
        return
    length = np.sqrt((s[0] * s[0] + s[1] * s[1]) + (s[2] * s[2] + s[3] * s[3]), dtype=F32)
    n = [s[j] / length for j in range(4)]
    k = w * length
    one = np.copysign(F32(1), n[3])
    _multiply_on(d, a, [k * n[0], k * n[1], k * n[2], (n[3] - one) * k + one])


def _identity_for_zero(d):
    return [IDENTITY[j] if d[j] == 0 else d[j] for j in range(4)]


def apply_additive(src, dst, w):
    """An additive group's buffer onto the node's own (144103A80): rotation as _scaled_delta_on, translation
    dst + w * src; transWeight is left as it is."""
    w = F32(w)
    for s, d in zip(src, dst):
        _scaled_delta_on(s, d, w, [d[j] for j in range(4)])
        for j in range(4, 7):
            d[j] = w * s[j] + d[j]
    return dst


def accumulate_blend(src, dst, w, normalise):
    """mode 1: dst blended toward src (1/sqrt exact here). normalise (144101290): by w. Otherwise (144101800): the
    rotation by |src| * w, the translation by transWeight * w."""
    w = F32(w)
    for i, s in enumerate(src):
        n = (s[3] * s[3] + s[2] * s[2]) + (s[0] * s[0] + s[1] * s[1])
        if n != 0:
            length = np.sqrt(n, dtype=F32)
            r = F32(1) / length
            _blend_rotation(dst, i, [r * s[j] for j in range(4)], w if normalise else length * w)
        if s[7] != 0:
            r = F32(1) / s[7]
            _blend_translation(dst, i, [r * s[4], r * s[5], r * s[6], F32(1)], w if normalise else s[7] * w)
    return dst


def accumulate_additive(src, dst, w, normalise):
    """mode 2: src multiplied onto dst, whose components that are exactly 0 count as the identity's. normalise
    (1441008A0): src to unit length (rsqrtss), then as a leaf's additive key (_apply_rotation); translation x
    w / transWeight, transWeight + w. Otherwise (1441011E0): _scaled_delta_on; translation and transWeight x w."""
    w = F32(w)
    for i, s in enumerate(src):
        d = dst[i]
        if normalise:
            n = (s[3] * s[3] + s[2] * s[2]) + (s[0] * s[0] + s[1] * s[1])
            if n != 0:
                r = rsqrt(n)
                _apply_rotation(dst, i, [r * s[j] for j in range(4)], w)
            if s[7] != 0:
                f = F32(w / s[7])
                for j in range(4, 7):
                    d[j] = f * s[j] + d[j]
                d[7] = w + d[7]
        else:
            a = _identity_for_zero(d)
            for j in range(4):
                d[j] = a[j]
            _scaled_delta_on(s, d, w, a)
            for j in range(4, 8):
                d[j] = w * s[j] + d[j]
    return dst


BLEND, ADDITIVE, ADDITIVE_IN_ORDER = 0x100, 0x10, 0x200     # a parent's flags, read by the node above it


class Node:
    """An XAnimInfo for evaluate(): a leaf (anim, t, anim_to_model) or a parent (children, flags), with its weight."""

    def __init__(self, weight, anim=None, t=0.0, anim_to_model=None, children=(), flags=0):
        self.weight, self.anim, self.t, self.anim_to_model = weight, anim, t, anim_to_model
        self.children, self.flags = list(children), flags

    def flagged(self, bits):
        """Only a parent has flags (a leaf keeps its XAnimParts in their place)."""
        return self.anim is None and bool(self.flags & bits)


class _Buffer:
    def __init__(self, data):
        self.data, self.init = data, True

    def begin(self):
        if self.init:
            self.data[:] = 0
            self.init = False


def _calc(node, weight, multi, buf, mode, base, written):
    """XAnimCalc (144104360) for a leaf or a parent: its ordinary and blended children (1441050D0), then its
    additive ones (1441049A0), the 0x200 group before the others."""
    if node.anim is not None:
        buf.begin()
        calc_parts(node.anim, node.t, float(weight), anim_to_model=node.anim_to_model, mode=mode, out=buf.data)
        written.update(i for i in node.anim_to_model if i != 0xFF)
        return
    kids = node.children
    first = next((i for i, c in enumerate(kids) if c.weight != 0 and c.flagged(ADDITIVE | ADDITIVE_IN_ORDER)),
                 len(kids))
    ordinary = [c for c in kids[:first] if c.weight != 0]
    _calc_ordinary(node, weight, multi, buf, mode, base, written, ordinary)
    if not ordinary:
        return                                                  # 1441053F8 returns 0: the additive ones never run
    for in_order in (True, False):
        group = [c for c in kids[first:] if c.weight != 0 and c.flagged(ADDITIVE_IN_ORDER) == in_order]
        if not group:
            continue
        temp, before = _Buffer(np.zeros_like(buf.data)), set(written)
        for c in group:
            _calc(c, c.weight, True, temp, 2 if in_order else 0, base, written)
        if not temp.init:
            for i in written - before:                          # 144106EA0: nothing under them yet
                buf.data[i] = base[i]
            apply_additive(temp.data, buf.data, weight)


def _calc_ordinary(node, weight, multi, buf, mode, base, written, kids):
    """1441050D0: `kids` are the children of weight other than 0 before the first additive one."""
    if not kids:
        buf.begin()
        return
    normalising = not node.flags & 0x20
    if normalising and node.flags & 0x8000:
        total, normalising = F32(0), False
        for c in node.children:
            if c.flagged(ADDITIVE | ADDITIVE_IN_ORDER):
                break
            if c.flagged(BLEND):
                continue
            total = F32(total + F32(c.weight))
            if total >= F32(0.999):
                normalising = True
                break
    if len(kids) == 1:
        _calc(kids[0], weight if normalising else F32(F32(weight) * F32(kids[0].weight)), multi, buf, mode, base,
              written)
        return
    temp = buf if buf.init else _Buffer(np.zeros_like(buf.data))
    # the first child is summed whatever its flags; from the first blended one after it on, every child is blended
    # in once the sum is done (an unflagged one among them is then in both)
    for i, c in enumerate(kids):
        if i == 0 or not c.flagged(BLEND):
            _calc(c, c.weight, True, temp, 0, base, written)
    blend = next((i for i, c in enumerate(kids) if i and c.flagged(BLEND)), len(kids))
    for c in kids[blend:]:
        _calc(c, c.weight, True, temp, 1, base, written)
    # 144104A60
    if temp.init:
        return
    if not multi:
        divide_by_trans_weight(buf.data)
    elif temp is buf:
        if normalising:
            normalize_rot_trans(buf.data, weight)
        elif F32(weight) != F32(1):
            buf.data *= F32(weight)
    else:
        (accumulate, accumulate_blend, accumulate_additive)[mode](temp.data, buf.data, weight, normalising)


def normalize_rot_trans(rows, w):
    """XAnimNormalizeRotTrans (144106640) on every row, weight w (its 1/sqrt is rsqrtss)."""
    w = F32(w)
    for m in rows:
        d = (m[3] * m[3] + m[2] * m[2]) + (m[0] * m[0] + m[1] * m[1])
        if d != 0:
            m[:4] = m[:4] * F32(rsqrt(d) * w)
        if m[7] != 0:
            k = F32(w / m[7])
            m[4:7] = k * m[4:7]
            m[7] = w


def evaluate(root, rows, base=None, written=None):
    """The tree under `root` (a parent) into `rows` zeroed matrices, as DObjCalcAnim's XAnimCalc call does (weight 1,
    not part of a parent's sum). `base`: the DObj's base pose (skin.base_pose), which goes under the bones only an
    additive group drives; needed when the tree has one. `written`: a set that
    gets the rows the tree wrote. Node types other than 0 and 1, and LODs, are not
    covered."""
    out = np.zeros((rows, 8), F32)
    _calc(root, F32(1), False, _Buffer(out), 0, base, set() if written is None else written)
    return out


def calc_abs_delta(anim: XAnim, t: float, weight: float = 1.0):
    """Root motion from the start to time t (1440E9950): [rot x, y, z, w, weight, pos x, y, z] of float32, the
    rotation as keys x weight / 32767 (not normalised). Only animations whose flags have a 2D (2) or 3D (4) root
    rotation add anything."""
    out = np.zeros(8, dtype=F32)
    w = F32(weight)
    if anim.flags & FLAG_DELTA_2D:
        rot = [None, None] + _delta_rot(anim, t, 2)
    elif anim.flags & FLAG_DELTA_3D:
        rot = _delta_rot(anim, t, 4)
        for j in range(2):
            out[j] = rot[j] * w * QUAT_SCALE + out[j]
    else:
        return out
    for j in (2, 3):
        out[j] = rot[j] * w * QUAT_SCALE + out[j]
    out[4] = w + out[4]
    pos = _delta_pos(anim, t)
    for j in range(3):
        out[5 + j] = w * pos[j] + out[5 + j]
    return out


def sample_delta(anim: XAnim, t: float):
    """Root motion at time t: (unit quaternion, translation), or None for an animation without."""
    d = calc_abs_delta(anim, t)
    if not d[4]:
        return None
    q = [float(x) for x in d[:4]]
    n = sum(x * x for x in q) ** 0.5 or 1.0
    return tuple(x / n for x in q), tuple(float(x) / float(d[4]) for x in d[5:8])


def sample(anim: XAnim, t: float):
    """Per animation bone: (unit quaternion or None, translation offset or None) at normalised time t."""
    mats = calc_parts(anim, t)
    out = []
    for i in range(len(anim.names)):
        q = [float(x) for x in mats[i, :4]]
        n = sum(x * x for x in q) ** 0.5
        tw = float(mats[i, 7])
        out.append((tuple(x / n for x in q) if n > 0 else None,
                    tuple(float(x) / tw for x in mats[i, 4:7]) if tw > 0 else None))
    return out


def animations(zone_load):
    z = zone_load
    for t, h, _ in z.assets:
        if z.types[t][0] == "xanim":
            yield read_xanim(z.mem.read, h, z.strings)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("zone")
    ap.add_argument("--oodle", default="oo2core_7_win64.dll")
    ap.add_argument("--sample", type=float)
    args = ap.parse_args()
    import load
    import zone
    from oodle import Oodle

    ff = open(args.zone, "rb").read()
    z = load.ZoneLoad(zone.decompress(ff, Oodle(args.oodle)), ff[:0x88])
    z.load()
    for a in animations(z):
        print(f"{a.name}: {a.numframes + 1} frames at {a.framerate} fps, {len(a.names)} bones, classes {a.bone_count}")
        if args.sample is not None:
            for name, (q, tr) in zip(a.names, sample(a, args.sample)):
                print(f"    {name}: rotation {q} translation {tr}")


if __name__ == "__main__":
    main()
