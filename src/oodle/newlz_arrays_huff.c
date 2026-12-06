/* newlz_arrays_huff.cpp: Huffman-coded byte arrays. The header holds the code lengths (two encodings); the data
 * is three bit streams per group, two read forwards (LSB first) and one backwards from the group's end, decoded
 * round-robin with an 11-bit table. Type 4 splits the output in two halves, each with its own three streams. */
#include "oodle.h"

#define HUFF_FILE "v:\\devel\\projects\\oodle2\\core\\newlz_arrays_huff.cpp"

/* Eight big-endian bytes at p, zeros past end. */
// 180046DA0  newlz_arrays_huff.cpp
U64 FUN_180046da0(U8 *p, U8 *end)
{
    S64 n = end - p;
    U32 b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, b7 = 0;
    if (0 < n) {
        b0 = p[0];
    }
    if (n != 1 && -1 < n - 1) {
        b1 = p[1];
    }
    if (n != 2 && -1 < n - 2) {
        b2 = p[2];
    }
    if (n != 3 && -1 < n - 3) {
        b3 = p[3];
    }
    n = end - (p + 4);
    if (0 < n) {
        b4 = p[4];
    }
    if (n != 1 && -1 < n - 1) {
        b5 = p[5];
    }
    if (n != 2 && -1 < n - 2) {
        b6 = p[6];
    }
    if (n != 3 && -1 < n - 3) {
        b7 = p[7];
    }
    return (U64)(((b4 << 8 | b5) << 8 | b6) << 8) | (U64)(((b1 | b0 << 8) << 8 | b2) << 8 | b3) << 0x20 | b7;
}

/* The fast loop for one group: 15 symbols per round (5 per stream) while 15 bytes of output remain and the
 * streams are 8 bytes apart. Each stream keeps 56 to 63 bits after a refill. Hand-written assembly in the
 * original (its registers: rsi = s + 0x70); it starts with empty bit buffers, so the streams start byte-aligned,
 * and leaves the unused bits' low 32 and their count. */
static U8 huff_sym(U64 *x, U8 *c, const U16 *table)
{
    U16 e = table[*x & 0x7ff];
    *x >>= (e & 0xff);
    *c = (U8)(*c - (U8)e);
    return (U8)(e >> 8);
}

// 180001000  newlz_arrays_huff.cpp
U8 FUN_180001000(HuffState *s)
{
    U8 *f1, *b, *f3, *dst, *end;
    U64 x1, x2, x3;
    U8 c1, c2, c3;
    S32 k;
    b = s->b;
    f3 = s->f3;
    if ((U64)(b - f3) < 8) {
        return 1;
    }
    dst = s->dst;
    end = s->end;
    if ((U64)(end - dst) < 0xf) {
        return 1;
    }
    f1 = s->f1;
    x1 = x2 = x3 = 0;
    c1 = c2 = c3 = 0;
    b -= 8;
    end -= 0xe;
    do {
        if (f3 < f1 || b < f3) {
            break;
        }
        dst += 0xf;
        x1 |= *(U64u *)f1 << (c1 & 0x3f);
        f1 -= c1 >> 3;
        c1 |= 0x38;
        x2 |= __builtin_bswap64(*(U64u *)b) << (c2 & 0x3f);
        b += c2 >> 3;
        x3 |= *(U64u *)f3 << (c3 & 0x3f);
        f3 -= c3 >> 3;
        dst[-0xf] = huff_sym(&x1, &c1, s->table);
        f1 += 7;
        c2 |= 0x38;
        dst[-0xe] = huff_sym(&x2, &c2, s->table);
        b -= 7;
        c3 |= 0x38;
        dst[-0xd] = huff_sym(&x3, &c3, s->table);
        f3 += 7;
        for (k = -0xc; k < 0; k += 3) {
            dst[k] = huff_sym(&x1, &c1, s->table);
            dst[k + 1] = huff_sym(&x2, &c2, s->table);
            dst[k + 2] = huff_sym(&x3, &c3, s->table);
        }
    } while (dst < end);
    b += 8;
    s->dst = dst;
    s->f1 = f1 - (c1 >> 3);
    s->cnt[0] = c1 & 7;
    s->bits[0] = (U32)x1;
    s->b = b + (c2 >> 3);
    s->cnt[1] = c2 & 7;
    s->bits[1] = (U32)x2;
    s->f3 = f3 - (c3 >> 3);
    s->cnt[2] = c3 & 7;
    s->bits[2] = (U32)x3;
    return 1;
}

/* Finishes each group: 6 symbols per round with 32-bit refills while possible, then one symbol per stream with
 * byte refills, and checks the streams ended exactly where they meet. For type 4 it then moves to the second group
 * (its fast loop has already run). */
// 1800469B0  newlz_arrays_huff.cpp
U8 FUN_1800469b0(HuffState *s, U16 *table, U8 type4)
{
    U8 *f1 = s->f1, *f3 = s->f3, *b = s->b, *dst, *end;
    U32 x1 = s->bits[0], c1 = s->cnt[0], x2 = s->bits[1], c2 = s->cnt[1], x3 = s->bits[2], c3 = s->cnt[2];
    const U8 *t = (const U8 *)table;
    if (f3 < f1) {
        return 0;
    }
    for (;;) {
        dst = s->dst;
        end = s->end;
        if (3 < b - f3 && 5 < end - dst) {
            U32 w1 = c1, w2 = c2, adv3;
            b -= 4;
            while (dst < end - 5 && f1 <= f3 && f3 <= b) {
                U32 v, e;
                U8 l1, l2, l3, l4;
                x1 |= *(U32 *)f1 << (w1 & 0x1f);
                f1 += (0x1f - w1) >> 3;
                v = *(U32 *)b;
                x2 |= __builtin_bswap32(v) << (w2 & 0x1f);
                b -= (0x1f - w2) >> 3;
                x3 |= *(U32 *)f3 << (c3 & 0x1f);
                adv3 = 0x1f - c3;
                e = x1 & 0x7ff;
                l1 = t[e * 2];
                x1 >>= l1 & 0x1f;
                dst[0] = t[e * 2 + 1];
                e = x2 & 0x7ff;
                l2 = t[e * 2];
                x2 >>= l2 & 0x1f;
                dst[1] = t[e * 2 + 1];
                e = x3 & 0x7ff;
                l3 = t[e * 2];
                x3 >>= l3 & 0x1f;
                dst[2] = t[e * 2 + 1];
                e = x1 & 0x7ff;
                l4 = t[e * 2];
                x1 >>= l4 & 0x1f;
                w1 = ((w1 | 0x18) - l1) - l4;
                dst[3] = t[e * 2 + 1];
                e = x2 & 0x7ff;
                l1 = t[e * 2];
                x2 >>= l1 & 0x1f;
                w2 = ((w2 | 0x18) - l2) - l1;
                dst[4] = t[e * 2 + 1];
                e = x3 & 0x7ff;
                l1 = t[e * 2];
                x3 >>= l1 & 0x1f;
                c3 = ((c3 | 0x18) - l3) - l1;
                dst[5] = t[e * 2 + 1];
                dst += 6;
                f3 += adv3 >> 3;
            }
            c1 = w1 & 7;
            f1 -= w1 >> 3;
            c2 = w2 & 7;
            b += (w2 >> 3) + 4;
            f3 -= c3 >> 3;
            c3 &= 7;
        }
        while (dst < end) {
            U32 v, e, n;
            U8 l;
            if (f3 - f1 < 2) {
                if (f3 - f1 == 1) {
                    x1 |= (U32)*f1 << (c1 & 0x1f);
                }
            }
            else {
                x1 |= (U32) * (U16 *)f1 << (c1 & 0x1f);
            }
            e = x1 & 0x7ff;
            l = t[e * 2];
            n = c1 - l;
            x1 >>= l & 0x1f;
            dst[0] = t[e * 2 + 1];
            c1 = n & 7;
            f1 += (7 - n) >> 3;
            if (end <= dst + 1) {
                dst += 1;
                break;
            }
            if (b - f3 < 2) {
                if (b - f3 == 1) {
                    x2 |= (U32)*f3 << (c2 & 0x1f);
                    x3 |= (U32)*f3 << (c3 & 0x1f);
                }
            }
            else {
                v = *(U16 *)(b - 2);
                x2 |= (U32)(U16)(v >> 8 | v << 8) << (c2 & 0x1f);
                x3 |= (U32) * (U16 *)f3 << (c3 & 0x1f);
            }
            e = x2 & 0x7ff;
            l = t[e * 2];
            n = c2 - l;
            x2 >>= l & 0x1f;
            dst[1] = t[e * 2 + 1];
            c2 = n & 7;
            b -= (7 - n) >> 3;
            if (end <= dst + 2) {
                dst += 2;
                break;
            }
            e = x3 & 0x7ff;
            l = t[e * 2];
            n = c3 - l;
            x3 >>= l & 0x1f;
            dst[2] = t[e * 2 + 1];
            c3 = n & 7;
            f3 += (7 - n) >> 3;
            dst += 3;
            if (f3 < f1 || b < f3) {
                return 0;
            }
        }
        if (dst != end || f1 != s->f1_end || b != f3) {
            return 0;
        }
        if (type4 == 0) {
            return 1;
        }
        s->dst = s->dst2;
        s->end = s->end2;
        s->f1_end = s->f1_end2;
        FUN_1800bf540(&s->f1, &s->f1b, 0x18);
        FUN_1800bf540(&s->bits[0], &s->bits[3], 0xc);
        FUN_1800bf540(&s->cnt[0], &s->cnt[3], 0xc);
        f1 = s->f1;
        f3 = s->f3;
        b = s->b;
        x1 = s->bits[0];
        c1 = s->cnt[0];
        x2 = s->bits[1];
        c2 = s->cnt[1];
        x3 = s->bits[2];
        c3 = s->cnt[2];
        type4 = 0;
        if (f3 < f1) {
            return 0;
        }
    }
}

/* Returns the bytes used (all of comp), or -1. The header starts with a bit saying which code-length encoding
 * follows (and a second, which must be 0, when it is the newer one). */
// 180046510  newlz_arrays_huff.cpp
S64 FUN_180046510(U8 *p, S64 comp, U8 *dst, U64 raw, U8 type4)
{
    /* the original's frame, in its order: the bit reader, the decoder state (with its table), the code tables
     * by length order, the per-length symbol positions (two sets) and the symbols */
    struct {
        U64 rd[4];
        HuffState s;
        U8 tab[0x1020];
        U32 next[12];
        U32 first[12];
        U8 syms[0x500];
    } fr;
    U8 *end = p + comp, *q;
    U64 v, t;
    S32 n, k, neg;
    U8 ok;
    fr.rd[2] = 0;
    fr.rd[3] = 0x3f;
    fr.rd[0] = (U64)p;
    fr.rd[1] = (U64)end;
    v = (U64)(S64)(S32)(0 < end - p ? *p : 0) << 0x38;
    fr.rd[0] = (U64)(p + 1);
    fr.rd[2] = v;
    fr.rd[3] = 0x37;
    if (end - (p + 1) < 8) {
        t = FUN_180046da0(p + 1, end);
    }
    else {
        t = __builtin_bswap64(*(U64u *)(p + 1));
    }
    t >>= 8;
    fr.next[2] = 2;
    v |= t;
    fr.rd[0] = (U64)(p + 7);
    neg = (S64)v < 0;
    fr.first[2] = 2;
    v += v;
    fr.next[0] = fr.next[1] = 0;
    fr.first[0] = fr.first[1] = 0;
    for (k = 3; k < 12; k++) {
        static const U32 starts[12] = {0, 0, 2, 6, 0xe, 0x1e, 0x3e, 0x7e, 0xfe, 0x1fe, 0x2fe, 0x3fe};
        fr.next[k] = starts[k];
        fr.first[k] = starts[k];
    }
    fr.rd[2] = v;
    fr.rd[3] = 8;
    if (neg) {
        neg = (S64)v < 0;
        fr.rd[3] = 9;
        v += v;
        fr.rd[2] = v;
        if (neg) {
            return -1;
        }
        n = FUN_180045930(fr.rd, fr.syms, fr.next);
    }
    else {
        n = FUN_180045d20(fr.rd, fr.syms, fr.next);
    }
    if (n < 1) {
        return -1;
    }
    if (n == 1) {
        FUN_1800bf190(dst, fr.syms[0], raw);
        return (U8 *)fr.rd[0] - (0x3f - (S64)fr.rd[3]) / 8 - p;
    }
    ok = FUN_180045780(fr.first, fr.next, fr.tab, fr.syms);
    if (ok == 0) {
        return -1;
    }
    q = (U8 *)fr.rd[0] - (0x3f - (S64)fr.rd[3]) / 8;
    if (type4 == 0) {
        U32 len1;
        if (end - q < 3) {
            return -1;
        }
        len1 = *(U16 *)q;
        q += 2;
        if (end - q < (S64)(S32)(len1 + 2)) {
            FUN_180092bc0();
            if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
                PTR_OodleCore_Plugin_Printf_Default_1800f43b0(
                    0, HUFF_FILE, 0xc2f, "OODLE ERROR : corruption : (comp_end-comp_start) >= comp_len1 + 2\n");
            }
            FUN_180092bb0();
            return -1;
        }
        fr.s.f1 = q;
        *(U64 *)&fr.s.cnt[0] = 0;
        fr.s.end = dst + raw;
        *(U64 *)&fr.s.bits[0] = 0;
        fr.s.b = end;
        fr.s.cnt[2] = 0;
        fr.s.bits[2] = 0;
        q = q + len1;
    }
    else {
        U32 la, lb, lc;
        U8 *e1, *q2;
        S64 half;
        if (end - q < 6) {
            return -1;
        }
        la = *(U32 *)q & 0xffffff;
        q += 3;
        half = (S64)(raw + 1) >> 1;
        if (end - q < (S64)la) {
            return -1;
        }
        lb = *(U16 *)q;
        e1 = q + la;
        q += 2;
        if (e1 - q < (S64)lb + 2) {
            return -1;
        }
        if (end - e1 < 3) {
            return -1;
        }
        lc = *(U16 *)e1;
        q2 = e1 + 2;
        if (end - q2 < (S64)lc + 2) {
            return -1;
        }
        fr.s.f1 = q;
        fr.s.end = dst + half;
        fr.s.dst2 = dst + half;
        fr.s.end2 = dst + raw;
        fr.s.f1_end2 = q2 + lc;
        fr.s.b = e1;
        fr.s.f1b = q2;
        *(U64 *)&fr.s.cnt[0] = 0;
        *(U64 *)&fr.s.bits[0] = 0;
        *(U64 *)&fr.s.cnt[2] = 0;
        *(U64 *)&fr.s.bits[2] = 0;
        *(U64 *)&fr.s.cnt[4] = 0;
        *(U64 *)&fr.s.bits[4] = 0;
        fr.s.bb = end;
        fr.s.f3b = q2 + lc;
        q = q + lb;
    }
    fr.s.f3 = q;
    fr.s.f1_end = q;
    fr.s.dst = dst;
    FUN_180044c90(fr.s.table, fr.tab);
    if (type4 != 0) {
        ok = (DAT_1800f5f50 & 0x80) != 0 ? FUN_180001a80(&fr.s) : FUN_180001540(&fr.s);
    }
    else {
        ok = (DAT_1800f5f50 & 0x80) != 0 ? FUN_180001290(&fr.s) : FUN_180001000(&fr.s);
    }
    if (ok == 0) {
        return -1;
    }
    ok = FUN_1800469b0(&fr.s, fr.s.table, type4);
    return ok != 0 ? comp : -1;
}

#include <smmintrin.h>

extern const __m128i DAT_1800d08a0, DAT_1800d08b0, DAT_1800d08d0, DAT_1800d08e0, DAT_1800d08f0;

/* The newer code-length encoding: an 8-bit symbol count, how many runs of consecutive symbols follow, the lengths
 * as zero-run-coded deltas (FUN_18004a6a0, then FUN_18004a380), turned into lengths by a SIMD prefix sum and
 * checked to be at most 11; then the runs (FUN_18004a040) name the symbols. Fills syms per length (next[] holds
 * each length's next slot) and returns the symbol count, or -1. */
// 180045930  newlz_arrays_huff.cpp
S32 FUN_180045930(U64 *rd, U8 *syms, U32 *next)
{
    U8 buf[0x210];
    U16 runs[0x110];
    ByteReader lr;
    U64 v = rd[2], pos = rd[3] + 10, top2 = v >> 0x3e, w, t;
    U8 *p = (U8 *)rd[0], *p2, *e2;
    U32 n = (U32)((v << 2) >> 0x38) + 1, extra = 0, cl;
    S64 r, c;
    S32 k, i;
    __m128i x0, x1, x2, x3, x4, x5, x6, x11, *at;
    if (n < 2) {
        return -1;
    }
    if (n != 0x100) {
        U32 m = 0x101 - n, d, bits, thr, x;
        if ((S32)n < (S32)m) {
            m = n;
        }
        d = m * 2;
        bits = (U32)(31 - __builtin_clz(d - 1)) + 1;
        thr = (1u << (bits & 0x1f)) - d;
        x = (U32)((v << 10) >> ((0x40 - bits) & 0x3f));
        extra = (U32)((S32)x >> 1);
        if ((S32)extra < (S32)thr) {
            pos += bits - 1;
        }
        else {
            extra = x - thr;
            pos += bits;
        }
    }
    c = 0x3f - (S64)pos;
    lr.p = p - ((U64)(c + 7) >> 3);
    lr.bit = (U32)(-(S32)c) & 7;
    lr.end = (U8 *)rd[1];
    r = FUN_18004a6a0(buf, (S64)(U32)(extra + n), &lr);
    if (r != (S64)(U32)(extra + n)) {
        return -1;
    }
    *(U64u *)(buf + (U32)(extra + n)) = 0;
    *(U64u *)(buf + (U32)(extra + n) + 8) = 0;
    r = FUN_18004a380(buf, (S64)n, (U32)top2, &lr);
    if (r != (S64)n) {
        return -1;
    }
    e2 = lr.end;
    p2 = lr.p;
    t = (U64)(S64)(S32)(0 < e2 - p2 ? *p2 : 0) << 0x38;
    p2++;
    if (e2 - p2 < 8) {
        w = FUN_180046da0(p2, e2);
    }
    else {
        w = __builtin_bswap64(*(U64u *)p2);
    }
    cl = lr.bit;
    w = (w >> 8) | t;
    rd[1] = (U64)e2;
    rd[2] = w << (cl & 0x3f);
    rd[3] = (U64)cl + 7;
    rd[0] = (U64)(p2 + 6);
    /* deltas (zigzag, then prefix-summed) to lengths, 16 at a time; all must stay at most 11 */
    x6 = _mm_load_si128(&DAT_1800d08b0);
    x5 = _mm_load_si128(&DAT_1800d08d0);
    x4 = x6;
    at = (__m128i *)(buf + n);
    x11 = _mm_loadu_si128(at);
    _mm_storeu_si128(at, _mm_setzero_si128());
    if (n != 0) {
        U8 *q = buf;
        U32 groups = ((n - 1) >> 4) + 1;
        do {
            x1 = _mm_loadu_si128((const __m128i *)q);
            x5 = _mm_unpackhi_epi8(x5, x5);
            x5 = _mm_unpackhi_epi8(x5, x5);
            q += 0x10;
            x0 = _mm_and_si128(_mm_load_si128(&DAT_1800d08a0), x1);
            x1 = _mm_srli_epi16(x1, 1);
            x3 = _mm_sub_epi8(_mm_setzero_si128(), x0);
            x1 = _mm_and_si128(x1, _mm_load_si128(&DAT_1800d08f0));
            x3 = _mm_xor_si128(x3, x1);
            x0 = _mm_add_epi8(_mm_slli_si128(x3, 1), x3);
            x1 = _mm_add_epi8(_mm_slli_si128(x0, 2), x0);
            x0 = _mm_add_epi8(_mm_slli_si128(x1, 4), x1);
            x1 = _mm_add_epi8(_mm_slli_si128(x0, 8), x0);
            x0 = _mm_shuffle_epi32(x5, 0xff);
            x5 = _mm_add_epi8(x1, x0);
            x2 = _mm_add_epi8(_mm_slli_si128(x1, 1), x0);
            x2 = _mm_srli_epi16(x2, 2);
            x2 = _mm_and_si128(x2, _mm_load_si128(&DAT_1800d08e0));
            x2 = _mm_add_epi8(x2, x3);
            x0 = _mm_add_epi8(_mm_load_si128(&DAT_1800d08a0), x2);
            x4 = _mm_max_epu8(x4, x2);
            _mm_storeu_si128((__m128i *)(q - 0x10), x0);
        } while (--groups != 0);
    }
    x4 = _mm_cmpeq_epi8(x4, x6);
    if (_mm_movemask_epi8(x4) != 0xffff) {
        return -1;
    }
    _mm_storeu_si128(at, x11);
    k = FUN_18004a040(runs, (S32)n, (S32)extra, buf + n, rd);
    if (k < 0) {
        return -1;
    }
    {
        U8 *lp = buf;
        for (i = 0; i < k; i++) {
            U32 sym = runs[i * 2], cnt = runs[i * 2 + 1];
            do {
                U8 len = *lp++;
                U32 slot = next[len];
                syms[slot] = (U8)sym;
                sym++;
                next[len] = slot + 1;
            } while (--cnt != 0);
        }
    }
    return (S32)n;
}
