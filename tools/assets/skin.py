#!/usr/bin/env python3
"""Posing an IW8 model: the local pose, and the composition into model space as TU67 does it.

The rules and their evidence are in docs/assets/animations.md (section 5). A DObjAnimMat is
[quat x, y, z, w, trans x, y, z, transWeight] in float32.

- base_pose(model): DObjCalcBaseAnim (1440A7CE0) for one model, every part bit set.
- normalize_rot_trans(mats): XAnimNormalizeRotTrans (144106640), with an exact 1/sqrt where the game uses rsqrtss
  (an approximation whose low bits depend on the CPU), so equal to the game's only to that precision.
- calc_root_bones(model, mats, min_bone): CalcSkelRootBonesNoParentOrDuplicate (1440A71F0; Xbox 1418C7DE0): the same
  exact normalisation as below, transWeight 2, translation as it is.
- pose(model, names, anim, t): one animation on a model through the whole chain (DObjCalcSkel); checked.
- name_map(models_names), anim_to_model(anim_names, names): the DObj's XModelNameMap (1440EE990) and XAnimGetAnimMap
  (1440ECE40): animation bones to DObj bones by name, a duplicate name to its first bone, 0xFF where there is none.
- calc_root_bones_with_parent(model, mats, ...): CalcSkelRootBonesWithParent (1440A72C0): roots attached to a
  bone of a parent DObj, optionally through an attachment offset and rotation; checked bit for bit in the emulator.
- calc_non_root_bones(model, mats, ...): CalcSkelNonRootBones (1440A6AC0) for one model, in TU67's float32 operation
  order; checked bit for bit against the game's function in the emulator (tests/assets/skin_check.py).
"""
import struct
from dataclasses import dataclass

import numpy as np

F32 = np.float32
QUAT_SCALE = F32(3.051851e-05)
ONE, TWO = F32(1.0), F32(2.0)


@dataclass
class Model:
    num_bones: int
    num_roots: int
    scale: np.float32
    no_scale_bits: bytes            # +0x58, 8 x u32 (bit 0x80000000 >> (bone & 31) of word bone >> 5)
    parent_list: bytes              # +0xA0, a byte per non-root bone: distance back to its parent
    quats: np.ndarray               # +0xA8, non-root bones x 4 s16
    trans: np.ndarray               # +0xB0, non-root bones x 3 f32


def read_model(read, header):
    """The xmodel fields posing reads, from a loaded zone (`read(address, n)`)."""
    h = read(header, 0xB8)
    nb, nr = h[0x14], h[0x15]
    n = nb - nr
    q = lambda o: struct.unpack_from("<Q", h, o)[0]
    get = lambda p, k: read(p, k) if p and k else b""
    return Model(nb, nr, F32(struct.unpack_from("<f", h, 0x24)[0]), h[0x58:0x78], get(q(0xA0), n),
                 np.frombuffer(get(q(0xA8), 8 * n), dtype="<i2").reshape(-1, 4),
                 np.frombuffer(get(q(0xB0), 12 * n), dtype="<f4").reshape(-1, 3))


def bone_name_ids(read, header):
    """The model's bone names as script-string ids (+0x98, one u32 per bone)."""
    h = read(header, 0xA0)
    nb, at = h[0x14], struct.unpack_from("<Q", h, 0x98)[0]
    return list(struct.unpack(f"<{nb}I", read(at, 4 * nb))) if nb and at else []


def name_map(models_names):
    """The DObj's bone-name map (1440EE990, XModelNameMap): every model's bones in order, numbered across the DObj;
    a name maps to its first bone (the hash insert keeps the entry it finds)."""
    m, index = {}, 0
    for names in models_names:
        for n in names:
            m.setdefault(n, index)
            index += 1
    return m


def anim_to_model(anim_names, names):
    """XAnimGetAnimMap (1440ECE40): each animation bone to the DObj bone of the same name, 0xFF where the DObj has
    none (the evaluation writes such parts to a scratch row)."""
    return [names.get(n, 0xFF) for n in anim_names]


def pose(model, names, anim, t):
    """The model posed by one animation at normalised time t, as DObjCalcSkel (1440A83B0) does it for a DObj of the
    model whose tree is a parent with the animation as its one child at weight 1: the animation's parts into zeroed
    matrices through anim_to_model, the parent's divide by transWeight (144104A60), the base pose for every bone the
    animation leaves alone (DObjCalcAnim 144102B70), then the roots and the other bones. `names` are the model's
    bone names in the same form as anim.names (script-string ids or strings). Checked against the game:
    tests/assets/xanim_tree_check.py."""
    import xanim
    a2m = anim_to_model(anim.names, name_map([names]))
    out = np.zeros((256, 8), F32)
    xanim.calc_parts(anim, t, 1.0, anim_to_model=a2m, out=out)
    xanim.divide_by_trans_weight(out)
    nb, nr = model.num_bones, model.num_roots
    m = out[:nb].copy()
    base = base_pose(model)
    driven = set(a2m)
    for i in range(nb):
        if i not in driven:
            m[i] = base[i]
    calc_root_bones(model, m, 0)
    words = [0] * 8
    for i in range(nr, nb):
        words[i >> 5] |= 0x80000000 >> (i & 31)
    calc_non_root_bones(model, m, nr, struct.pack("<8I", *words))
    return m


def bit(bits, i):
    return (struct.unpack_from("<I", bits, 4 * (i >> 5))[0] >> (31 - (i & 31))) & 1


def base_pose(model):
    """Roots [0, 0, 0, 1, 0, 0, 0] (transWeight untouched, 0 here); other bones their packed rotation x 1/32767."""
    m = np.zeros((model.num_bones, 8), F32)
    m[: model.num_roots, 3] = ONE
    m[model.num_roots:, :4] = model.quats.astype(F32) * QUAT_SCALE
    return m


def normalize_rot_trans(mats, weight=ONE):
    """Rotation x (1/sqrt(|q|^2) x weight), |q|^2 as (w^2 + z^2) + (x^2 + y^2); translation x weight / transWeight,
    transWeight = weight; each skipped at 0. The game's 1/sqrt is rsqrtss (see the module notes)."""
    for m in mats:
        d = (m[3] * m[3] + m[2] * m[2]) + (m[0] * m[0] + m[1] * m[1])
        if d != 0:
            m[:4] = m[:4] * (F32(1.0 / np.sqrt(np.float64(d))) * weight)
        if m[7] != 0:
            s = weight / m[7]
            m[4:7] = s * m[4:7]
            m[7] = weight
    return mats


def _mul(p, l):
    """parent x local, as 1440A6AC0 orders it."""
    px, py, pz, pw = p[0], p[1], p[2], p[3]
    lx, ly, lz, lw = l[0], l[1], l[2], l[3]
    x = (lx * pw + px * lw + lz * py) - ly * pz
    y = (ly * pw - lz * px) + py * lw + pz * lx
    z = ((lz * pw + ly * px) - py * lx) + pz * lw
    w = ((pw * lw - lx * px) - ly * py) - pz * lz
    return x, y, z, w


def _normalize(c):
    sq = c[:4] * c[:4]
    d = (sq[0] + sq[1]) + (sq[2] + sq[3])
    c[:4] = c[:4] / np.sqrt(d)
    c[7] = TWO


def calc_root_bones(model, mats, min_bone):
    """Roots of a model without a parent DObj (min_bone is its first bone)."""
    for b in range(min_bone, min_bone + model.num_roots):
        _normalize(mats[b])
    return mats


def _carry(p, tx, ty, tz):
    """t (already scaled) into parent p's space, as 1440A72C0 does it (1440A7805.., 1440A7AB4..): products in this
    order, sums paired as the machine code adds them."""
    px, py, pz, pw, tw = p[0], p[1], p[2], p[3], p[7]
    f17 = tw * py
    f20 = pw * f17
    f21 = f17 * py
    a = tw * px
    g = (tw * pz) * pz
    e = pw * (tw * pz)
    x = ((ONE - (g + f21)) * tx + (py * a - e) * ty) + ((pz * a + f20) * tz + p[4])
    y = ((ONE - (a * px + g)) * ty + (py * a + e) * tx) + ((f17 * pz - pw * a) * tz + p[5])
    z = ((pz * a - f20) * tx + (f17 * pz + pw * a) * ty) + ((ONE - (a * px + f21)) * tz + p[6])
    return x, y, z


def calc_root_bones_with_parent(model, mats, min_bone, parent, calc_bits, world_bits=None, offset=None, rotation=None,
                                control_bits=None):
    """CalcSkelRootBonesWithParent (1440A72C0): for each root bone of the model (min_bone its first bone) whose calc
    bit is set, rotation = parent x local (left as it is where its worldCtrl bit is set), normalised exactly,
    transWeight 2; translation = scale x local translation (scale 1 where the noScale bit is set) carried into the
    parent bone's space (mats[parent]). With an attachment (`offset`, a vec3, and `rotation`, a quaternion a), the
    translation is (offset + local) x scale instead, and the rotation is then turned by a and normalised again. Where
    a root's control bit is set (and its worldCtrl bit is not), the rotation is mats[0] x (local x (mats[0]^-1 x
    parent)), as in calc_non_root_bones."""
    p = mats[parent]
    for b in range(min_bone, min_bone + model.num_roots):
        if not bit(calc_bits, b):
            continue
        c = mats[b]
        if world_bits and bit(world_bits, b):
            pass
        elif control_bits and bit(control_bits, b):
            c[0], c[1], c[2], c[3] = _control(mats[0], p, c)
        else:
            c[0], c[1], c[2], c[3] = _mul(p, c)
        _normalize(c)
        s = ONE if bit(model.no_scale_bits, b) else model.scale
        if offset is None:
            c[4], c[5], c[6] = _carry(p, s * c[4], s * c[5], s * c[6])
        else:
            c[4], c[5], c[6] = _carry(p, (offset[0] + c[4]) * s, (offset[1] + c[5]) * s, (offset[2] + c[6]) * s)
            ax, ay, az, aw = rotation
            rx, ry, rz, rw = c[0], c[1], c[2], c[3]
            c[0] = ((aw * rx + ax * rw) + az * ry) - ay * rz
            c[1] = ((ay * rw - az * rx) + aw * ry) + ax * rz
            c[2] = ((ay * rx + az * rw) - ax * ry) + aw * rz
            c[3] = ((aw * rw - ax * rx) - ay * ry) - az * rz
            _normalize(c)
    return mats


def _mul_right(l, q):
    """local x q, as 1440A6AC0's control path orders it."""
    lx, ly, lz, lw = l[0], l[1], l[2], l[3]
    qx, qy, qz, qw = q
    x = ((lw * qx + lx * qw) + ly * qz) - lz * qy
    y = ((lw * qy - lx * qz) + ly * qw) + lz * qx
    z = ((lw * qz + lx * qy) - ly * qx) + lz * qw
    w = ((lw * qw - lx * qx) - ly * qy) - lz * qz
    return x, y, z, w


def _control(m, p, c):
    """The control path's rotation: m x (local x (m^-1 x parent)), m the DSkel's first matrix (1440A6AC0)."""
    mx, my, mz, mw = m[0], m[1], m[2], m[3]
    px, py, pz, pw = p[0], p[1], p[2], p[3]
    q = (((px * mw - mx * pw) - pz * my) + py * mz,
         ((pz * mx + py * mw) - my * pw) - mz * px,
         ((pz * mw - py * mx) + my * px) - mz * pw,
         (mz * pz + py * my) + (mx * px + pw * mw))  # paired as 1440A6DE8..1440A6E16 adds them
    return _mul(m, _mul_right(c, q))


def calc_non_root_bones(model, mats, min_bone, calc_bits, world_bits=None, control_bits=None):
    """CalcSkelNonRootBones (1440A6AC0) for the model whose first non-root bone is mats[min_bone]: in bone order,
    for each bone whose calc bit is set, rotation = parent x local (left as it is where its worldCtrl bit is set),
    normalised exactly ((x^2 + y^2) + (z^2 + w^2), sqrt, divide), transWeight 2; translation = scale x offset + base
    translation (scale 1 where the model's noScale bit is set), carried into the parent's space. `calc_bits` and
    `world_bits` are part-bit arrays (bytes of u32 words). Where a bone's control bit is set (and its worldCtrl bit is
    not), the rotation is mats[0] x (local x (mats[0]^-1 x parent)) instead, mats[0] the DSkel's first matrix: the
    local rotation is applied in the frame of the DObj's first bone."""
    n = model.num_bones - model.num_roots
    for k in range(n):
        b = min_bone + k
        if not bit(calc_bits, b):
            continue
        p = mats[b - model.parent_list[k]]
        c = mats[b]
        if world_bits and bit(world_bits, b):
            pass
        elif control_bits and bit(control_bits, b):
            c[0], c[1], c[2], c[3] = _control(mats[0], p, c)
        else:
            c[0], c[1], c[2], c[3] = _mul(p, c)
        _normalize(c)
        s = ONE if bit(model.no_scale_bits, b) else model.scale
        tx = s * c[4] + model.trans[k, 0]
        ty = s * c[5] + model.trans[k, 1]
        tz = s * c[6] + model.trans[k, 2]
        px, py, pz, pw, tw = p[0], p[1], p[2], p[3], p[7]
        a = py * tw                     # fVar29
        bq = px * tw                    # fVar24
        e = pz * tw * pw                # fVar21
        f = bq * px                     # fVar23
        g = pz * tw * pz                # fVar16
        # paired as the machine code adds them (1440A6FD6..1440A7151), not left to right
        c[4] = ((ONE - (g + a * py)) * tx + (py * bq - e) * ty) + ((a * pw + pz * bq) * tz + p[4])
        c[5] = ((ONE - (g + f)) * ty + (e + py * bq) * tx) + ((pz * a - bq * pw) * tz + p[5])
        c[6] = ((pz * a + bq * pw) * ty + (pz * bq - a * pw) * tx) + ((ONE - (a * py + f)) * tz + p[6])
    return mats
