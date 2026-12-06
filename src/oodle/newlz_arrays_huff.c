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
        U64 spill[2];
        HuffState s;
        U8 tab[0x1020];
        U32 next[12];
        U32 first[12];
        U8 syms[0x500];
    } __attribute__((aligned(16))) fr;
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

extern U32 DAT_1800d0b50[256]; /* per byte: the gaps between its set bits, as nibbles */
extern U8 DAT_1800d0f50[256];  /* per byte: how many set bits */
extern U8 DAT_1800f4048;       /* allows the SSSE3 run reader */

/* Zero runs, unary coded: each 1 bit ends a run of 0 bits, whose length is written as one byte. Reads whole bytes
 * through tables (8 output bytes written per input byte, then advanced by its bit count). Returns n, or -1. */
// 18004A6A0  newlz_arrays_huff.cpp
S64 FUN_18004a6a0(U8 *out, S64 n, ByteReader *r)
{
    U8 *p, *end, *oend;
    U32 acc, e, rest = 0;
    U8 b;
    if (n < 1) {
        return n;
    }
    p = r->p;
    end = r->end;
    oend = out + n;
    if (end <= p) {
        return -1;
    }
    b = (U8)(0xff >> (r->bit & 0x1f)) & *p;
    p++;
    acc = (U32)(-(S32)r->bit);
    for (;;) {
        if (b != 0) {
            e = DAT_1800d0b50[b];
            *(U32 *)out = (e & 0xf0f0f0f) + acc;
            *(U32 *)(out + 4) = e >> 4 & 0xf0f0f0f;
            out += DAT_1800d0f50[b];
            if (oend <= out) {
                break;
            }
            acc = e >> 0x1c;
        }
        else {
            acc += 8;
        }
        if (end <= p) {
            return -1;
        }
        b = *p++;
    }
    if (oend < out) {
        S64 k = out - oend;
        do {
            b = (U8)(b & (U8)(b - 1));
        } while (--k != 0);
    }
    if ((b & 1) == 0) {
        p--;
        rest = 8 - (U32)(b != 0 ? __builtin_ctz(b) : 0);
    }
    r->p = p;
    r->bit = rest;
    return n;
}

/* Adds 1, 2 or 3 low bits (mode) to each of n values: out = out << mode | bits, eight at a time from 8, 16 or 24
 * bits spread one per byte. The last bytes are read from a zero-padded copy. Returns n, or -1. */
// 18004A380  newlz_arrays_huff.cpp
S64 FUN_18004a380(U8 *out, S64 n, U32 mode, ByteReader *r)
{
    S64 m = (S64)(S32)mode, total, bytes, k;
    U8 *p, *q, *tail, *end;
    U64 save, tmp;
    U32 bit, w;
    if (3 < (U32)m) {
        return -1;
    }
    if (mode == 0) {
        return n;
    }
    p = r->p;
    bit = r->bit;
    total = m * n + (S64)bit;
    bytes = (total + 7) >> 3;
    if (r->end - p < bytes) {
        return -1;
    }
    end = out + n;
    save = *(U64u *)end;
    k = 4;
    if (bytes < 4) {
        k = bytes;
    }
    tmp = 0;
    tail = p + (bytes - k);
    q = p;
    if (0 < k) {
        FUN_1800bf540(&tmp, tail, (U64)k);
    }
    do {
        U64 a, b, c, x;
        if (tail <= q) {
            q += (U8 *)&tmp - tail;
            tail = (U8 *)&tmp + 4;
        }
        w = __builtin_bswap32(*(U32 *)q);
        if (m == 3) {
            x = ((U64)w >> ((8 - bit) & 0x3f)) & 0xffffff;
            q += 3;
            a = ((x << 0x14) ^ x) & 0xfff00000fffull;
            b = ((a << 10) ^ a) & 0x3f003f003f003full;
            c = ((b << 5) ^ b) & 0x707070707070707ull;
            *(U64u *)out = __builtin_bswap64(c) + *(U64u *)out * 8;
        }
        else if (m == 2) {
            x = (U16)((U64)w >> ((0x10 - bit) & 0x3f));
            q += 2;
            a = ((x << 0x18) ^ x) & 0xff000000ffull;
            b = ((a << 0xc) ^ a) & 0xf000f000f000full;
            c = ((b << 6) ^ b) & 0x303030303030303ull;
            *(U64u *)out = __builtin_bswap64(c) + *(U64u *)out * 4;
        }
        else {
            x = (U8)((U64)w >> ((0x18 - bit) & 0x3f));
            q += 1;
            a = ((x << 0x1c) ^ x) & 0xf0000000full;
            b = ((a << 0xe) ^ a) & 0x3000300030003ull;
            c = ((b << 7) ^ b) & 0x101010101010101ull;
            *(U64u *)out = __builtin_bswap64(c) + *(U64u *)out * 2;
        }
        out += 8;
    } while (out < end);
    *(U64u *)end = save;
    r->p = p + (total >> 3);
    r->bit = (U32)total & 7;
    return n;
}

/* The symbol runs: (start gap, count) pairs, each a value with a length from lens (counts: k + 1 bits plus
 * 2^(k+1) - 1; gaps: k bits plus 2^k), an odd `extra` first giving the first symbol. The last run covers the
 * symbols left. Fills runs as (first symbol, count) and returns how many, or -1. */
// 18004A040  newlz_arrays_huff.cpp
S32 FUN_18004a040(U16 *runs, S32 n, S32 extra, U8 *lens, U64 *rd)
{
    U64 v = rd[2], w, t;
    S64 pos = (S64)rd[3], adv, cnt;
    U8 *p = (U8 *)rd[0], *end = (U8 *)rd[1];
    U32 pairs = (U32)extra >> 1, first = 0, total = 0, k, a;
    U16 *q;
    if ((extra & 1) != 0) {
        adv = pos >> 3;
        if (end - p < 8) {
            w = FUN_180046da0(p, end);
        }
        else {
            w = __builtin_bswap64(*(U64u *)p);
        }
        p += adv;
        v |= w >> ((U8)(0x3f - (U8)pos) & 0x3f);
        pos -= adv * 8;
        k = *lens;
        if (k > 7) {
            a = 0x1ff;
        }
        else {
            k++;
            a = (U32)(v >> ((0x40 - k) & 0x3f));
            v <<= k;
            pos += k;
            a = ((1u << k) - 1) + a;
        }
        first = (U16)a;
        lens++;
    }
    if (DAT_1800f4048 != 0 && (DAT_1800f5f50 & 4) != 0) {
        ByteReader br;
        S64 c = 0x3f - pos;
        br.bit = (U32)(-(S32)c) & 7;
        br.end = end;
        br.p = p - ((U64)(c + 7) >> 3);
        if (FUN_18004ac90(runs + 1, &br, lens, pairs) == 0) {
            return -1;
        }
        end = br.end;
        p = br.p;
        t = (U64)(S64)(S32)(0 < end - p ? *p : 0) << 0x38;
        p++;
        if (end - p < 8) {
            w = FUN_180046da0(p, end);
        }
        else {
            w = __builtin_bswap64(*(U64u *)p);
        }
        p += 6;
        v = ((w >> 8) | t) << (br.bit & 0x3f);
        pos = (S64)br.bit + 7;
    }
    else {
        cnt = (S64)(S32)pairs;
        if (0 < (S32)pairs) {
            q = runs + 2;
            do {
                U32 k2;
                adv = pos >> 3;
                if (end - p < 8) {
                    w = FUN_180046da0(p, end);
                }
                else {
                    w = __builtin_bswap64(*(U64u *)p);
                }
                k = lens[0];
                p += adv;
                v |= w >> ((U8)(0x3f - (U8)pos) & 0x3f);
                pos -= adv * 8;
                if (k > 8) {
                    a = 0x1ff;
                }
                else {
                    U32 hi = (U32)((v >> 1) >> ((0x3f - k) & 0x3f));
                    pos += k;
                    a = (1u << (k & 0x1f)) + hi;
                    v <<= k & 0x3f;
                }
                q[-1] = (U16)a;
                k2 = lens[1];
                if (k2 > 7) {
                    a = 0x1ff;
                }
                else {
                    k2++;
                    a = (U32)(v >> ((0x40 - k2) & 0x3f));
                    v <<= k2;
                    pos += k2;
                    a = ((1u << k2) - 1) + a;
                }
                q[0] = (U16)a;
                q += 2;
                lens += 2;
            } while (--cnt != 0);
        }
    }
    if (0 < (S32)pairs) {
        U32 i;
        q = runs + 2;
        for (i = 0; i < pairs; i++) {
            U32 gap = q[-1], len = q[0];
            q[-2] = (U16)first;
            total += gap;
            first += gap + len;
            q += 2;
        }
    }
    if (0xff < first || (U32)n <= total) {
        return -1;
    }
    k = (U32)n - total;
    if (0x100 < k + first) {
        return -1;
    }
    runs[(S64)(S32)pairs * 2] = (U16)first;
    runs[(S64)(S32)pairs * 2 + 1] = (U16)k;
    rd[2] = v;
    rd[3] = (U64)pos;
    rd[0] = (U64)p;
    rd[1] = (U64)end;
    return (S32)pairs + 1;
}

extern const __m128i DAT_1800cd3e0, DAT_1800cf640, DAT_1800d1050, DAT_1800d1060, DAT_1800d1070, DAT_1800d1080,
    DAT_1800d1090, DAT_1800d10a0;

__attribute__((target("ssse3"))) U8 FUN_18004ac90(U16 *out, ByteReader *r, U8 *lens, U32 pairs);

/* The SSSE3 form of the pairs loop: eight pairs (16 values) per round, the bit positions by prefix sums and the
 * bits by byte shuffles and 16-bit multiplies. Values with a length above 15 fail (max check), and the final bit
 * position is wound back by the values of the padding pairs. */
// 18004AC90  newlz_arrays_huff.cpp
U8 FUN_18004ac90(U16 *out, ByteReader *r, U8 *lens, U32 pairs)
{
    U8 *p = r->p, *src;
    U8 tmp[0x20];
    U64 avail, safe, i = 0, byte;
    U32 bit;
    __m128i x0, x1, x2, x3, x4, x5, x6, x7, x8, x9, x10, x11, x12;
    if (r->end <= p) {
        return 0;
    }
    bit = r->bit;
    avail = (U64)(r->end - p);
    safe = avail;
    if (avail < 0x10f) {
        U64 k;
        safe = 0;
        if (0xf < avail) {
            safe = avail - 0x10;
        }
        k = avail - safe;
        if (k != 0) {
            FUN_1800bf540(tmp, p + safe, k);
        }
        *(U64u *)(tmp + k) = 0;
        *(U64u *)(tmp + k + 8) = 0;
    }
    x11 = _mm_load_si128(&DAT_1800d1070);
    x10 = x11;
    if (pairs != 0) {
        x12 = _mm_load_si128(&DAT_1800cf640);
        do {
            x2 = _mm_loadu_si128((const __m128i *)lens);
            byte = bit >> 3;
            src = p + byte;
            x2 = _mm_adds_epu8(x2, x12);
            x10 = _mm_max_epu8(x10, x2);
            x2 = _mm_min_epu8(x2, x11);
            if (safe <= byte) {
                if (avail <= byte) {
                    return 0;
                }
                src = tmp + (byte - safe);
            }
            x8 = _mm_loadu_si128((const __m128i *)src);
            x7 = _mm_loadu_si128((const __m128i *)(src + 1));
            x6 = _mm_load_si128(&DAT_1800d1050);
            x3 = _mm_setzero_si128();
            i += 8;
            out += 0x10;
            lens += 0x10;
            x4 = _mm_load_si128(&DAT_1800d1090);
            x5 = _mm_shuffle_epi8(_mm_load_si128(&DAT_1800d10a0), x2);
            x0 = _mm_add_epi8(_mm_slli_si128(x2, 1), x2);
            x1 = _mm_add_epi8(_mm_slli_si128(x0, 2), x0);
            x0 = _mm_add_epi8(_mm_slli_si128(x1, 4), x1);
            x1 = _mm_cvtsi32_si128((S32)(bit & 7));
            x9 = x0;
            x1 = _mm_shuffle_epi8(x1, x3);
            x9 = _mm_add_epi8(_mm_slli_si128(x9, 8), x0);
            bit += (U32)_mm_extract_epi16(x9, 7) >> 8;
            x1 = _mm_add_epi8(x1, _mm_slli_si128(x9, 1));
            x0 = _mm_and_si128(_mm_srli_epi16(x1, 3), _mm_load_si128(&DAT_1800d1080));
            x8 = _mm_shuffle_epi8(x8, x0);
            x7 = _mm_shuffle_epi8(x7, x0);
            x0 = _mm_add_epi8(_mm_and_si128(_mm_load_si128(&DAT_1800d1060), x1), x2);
            x6 = _mm_shuffle_epi8(x6, x0);
            x4 = _mm_shuffle_epi8(x4, x0);
            x2 = x5;
            x0 = x7;
            x1 = _mm_unpacklo_epi8(x6, x4);
            x6 = _mm_unpackhi_epi8(x6, x4);
            x2 = _mm_unpacklo_epi8(x2, x3);
            x5 = _mm_unpackhi_epi8(x5, x3);
            x0 = _mm_unpacklo_epi8(x0, x8);
            x7 = _mm_unpackhi_epi8(x7, x8);
            x1 = _mm_mulhi_epu16(x1, x0);
            x6 = _mm_mulhi_epu16(x6, x7);
            x1 = _mm_add_epi16(_mm_add_epi16(_mm_and_si128(x1, x2), x2), _mm_load_si128(&DAT_1800cd3e0));
            x6 = _mm_add_epi16(_mm_add_epi16(_mm_and_si128(x6, x5), x5), _mm_load_si128(&DAT_1800cd3e0));
            _mm_storeu_si128((__m128i *)(out - 0x10), x1);
            _mm_storeu_si128((__m128i *)(out - 8), x6);
        } while (i < pairs);
    }
    if (_mm_movemask_epi8(_mm_cmpeq_epi8(x11, x10)) != 0xffff) {
        return 0;
    }
    bit -= (U32)(-(S32)pairs) & 7;
    if (avail < (U64)((bit + 7) >> 3)) {
        return 0;
    }
    r->p += bit >> 3;
    r->bit = bit & 7;
    return 1;
}

extern const __m128i DAT_1800d08c0; /* sixteen 11s */

/* The two lookup halves by code order, from the code lengths: tab[0..0x800) the length of each 11-bit prefix and
 * tab[0x810..) its symbol (lengths 1 to 10 fill 2^(11-len) slots each, 11 one). Stores are 16 bytes wide, the
 * rest aligned, so up to 15 bytes past a span are written too. Returns 1 if the codes fill the table exactly. */
// 180045780  newlz_arrays_huff.cpp
U8 FUN_180045780(U32 *first, U32 *next, U8 *tab, U8 *syms)
{
    U32 pos = 0, len, c, s, span, step, k;
    U8 *d, *e, *a, *sp;
    __m128i x;
    for (len = 1; len < 0xb; len++) {
        s = first[len];
        c = next[len] - s;
        if (c == 0) {
            continue;
        }
        span = c << ((0xb - len) & 0x1f);
        step = 1u << ((0xb - len) & 0x1f);
        if (0x800 < span + pos) {
            return 0;
        }
        x = _mm_set1_epi8((char)len);
        d = tab + pos;
        e = d + span;
        _mm_storeu_si128((__m128i *)d, x);
        if (0x10 < (S64)span) {
            a = (U8 *)((U64)(d + 0x10) & 0xfffffffffffffff0ull);
            do {
                _mm_store_si128((__m128i *)a, x);
                a += 0x10;
            } while (a < e);
        }
        sp = syms + s;
        for (k = c; k != 0; k--) {
            x = _mm_set1_epi8((char)*sp);
            d = tab + 0x810 + pos;
            e = d + step;
            _mm_storeu_si128((__m128i *)d, x);
            if (0x10 < (S64)step) {
                a = (U8 *)((U64)(d + 0x10) & 0xfffffffffffffff0ull);
                do {
                    _mm_store_si128((__m128i *)a, x);
                    a += 0x10;
                } while (a < e);
            }
            pos += step;
            sp++;
        }
    }
    s = first[0xb];
    c = next[0xb] - s;
    if (c != 0) {
        U32 np = c + pos;
        if (0x800 < np) {
            return 0;
        }
        x = _mm_load_si128(&DAT_1800d08c0);
        d = tab + pos;
        e = d + c;
        _mm_storeu_si128((__m128i *)d, x);
        if (0x10 < (S64)c) {
            a = (U8 *)((U64)(d + 0x10) & 0xfffffffffffffff0ull);
            do {
                _mm_store_si128((__m128i *)a, x);
                a += 0x10;
            } while (a < e);
        }
        FUN_1800bf540(tab + 0x810 + pos, syms + s, c);
        pos = np;
    }
    return pos == 0x800;
}

extern U16 DAT_1800cf7a0[]; /* 11-bit bit reversal, in steps */

/* The 11-bit lookup itself: interleaves length and symbol into 16-bit entries, indexed by the bit-reversed code
 * (the streams are read LSB first), 64 entries per round by unpacking 8 rows of 8. */
// 180044C90  newlz_arrays_huff.cpp
void FUN_180044c90(U16 *table, U8 *tab)
{
    U8 *o = (U8 *)table + 0x400;
    U64 i = 0;
    __m128i x0, x1, x2, x3, x4, x5, x6, x7, x8, x9, x10, x11;
#define L(off) _mm_loadl_epi64((const __m128i *)(t + (off)))
    do {
        U8 *t = tab + DAT_1800cf7a0[i];
        i += 8;
        o += 0x10;
        x0 = L(0x810);
        x11 = L(0);
        x10 = L(0x400);
        x8 = L(0x200);
        x9 = L(0x600);
        x1 = L(0x100);
        x2 = L(0x500);
        x3 = L(0x300);
        x4 = L(0x700);
        x11 = _mm_unpacklo_epi8(x11, x0);
        x0 = L(0xc10);
        x7 = x11;
        x10 = _mm_unpacklo_epi8(x10, x0);
        x0 = L(0xa10);
        x6 = x10;
        x8 = _mm_unpacklo_epi8(x8, x0);
        x0 = L(0xe10);
        x9 = _mm_unpacklo_epi8(x9, x0);
        x0 = L(0x910);
        x1 = _mm_unpacklo_epi8(x1, x0);
        x0 = L(0xd10);
        x2 = _mm_unpacklo_epi8(x2, x0);
        x0 = L(0xb10);
        x7 = _mm_unpacklo_epi16(x7, x1);
        x5 = x7;
        x3 = _mm_unpacklo_epi8(x3, x0);
        x0 = L(0xf10);
        x11 = _mm_unpackhi_epi16(x11, x1);
        x1 = x9;
        x4 = _mm_unpacklo_epi8(x4, x0);
        x6 = _mm_unpacklo_epi16(x6, x2);
        x10 = _mm_unpackhi_epi16(x10, x2);
        x0 = _mm_unpacklo_epi16(x8, x3);
        x1 = _mm_unpacklo_epi16(x1, x4);
        x9 = _mm_unpackhi_epi16(x9, x4);
        x4 = x11;
        x5 = _mm_unpacklo_epi16(x5, x0);
        x7 = _mm_unpackhi_epi16(x7, x0);
        x8 = _mm_unpackhi_epi16(x8, x3);
        x0 = x6;
        x3 = x10;
        x2 = x5;
        x0 = _mm_unpacklo_epi16(x0, x1);
        x6 = _mm_unpackhi_epi16(x6, x1);
        x4 = _mm_unpacklo_epi16(x4, x8);
        x1 = x7;
        x2 = _mm_unpacklo_epi16(x2, x0);
        x5 = _mm_unpackhi_epi16(x5, x0);
        x3 = _mm_unpacklo_epi16(x3, x9);
        x0 = x4;
        _mm_store_si128((__m128i *)(o - 0x410), x2);
        _mm_store_si128((__m128i *)(o + 0x3f0), x5);
        x0 = _mm_unpacklo_epi16(x0, x3);
        x11 = _mm_unpackhi_epi16(x11, x8);
        x10 = _mm_unpackhi_epi16(x10, x9);
        x1 = _mm_unpacklo_epi16(x1, x6);
        x7 = _mm_unpackhi_epi16(x7, x6);
        x4 = _mm_unpackhi_epi16(x4, x3);
        _mm_store_si128((__m128i *)(o - 0x10), x1);
        _mm_store_si128((__m128i *)(o + 0x7f0), x7);
        _mm_store_si128((__m128i *)(o - 0x210), x0);
        _mm_store_si128((__m128i *)(o + 0x5f0), x4);
        x0 = x11;
        x11 = _mm_unpackhi_epi16(x11, x10);
        x0 = _mm_unpacklo_epi16(x0, x10);
        _mm_store_si128((__m128i *)(o + 0x1f0), x0);
        _mm_store_si128((__m128i *)(o + 0x9f0), x11);
    } while (i < 0x100);
#undef L
}

/* The bit reader the length decoders share: rd = {position, end, bits (MSB first), count used of the next byte}. */
static void huff_refill(U8 **p, U8 *end, U64 *v, S64 *pos)
{
    S64 adv = *pos >> 3;
    U64 w;
    if (end - *p < 8) {
        w = FUN_180046da0(*p, end);
    }
    else {
        w = __builtin_bswap64(*(U64u *)*p);
    }
    *p += adv;
    *v |= w >> ((U8)(0x3f - (U8)*pos) & 0x3f);
    *pos -= adv * 8;
}

/* A gamma-coded value minus 1: with z leading zero bits, the window's top 2(z + 1) bits; 0x1FF when the top byte
 * is zero (more than 7 zeros). */
static U32 huff_gamma(U64 *v, S64 *pos)
{
    U32 nb, x;
    if ((*v & 0xff00000000000000ull) == 0) {
        return 0x1ff;
    }
    nb = (U32)(0x40 - (63 - __builtin_clzll(*v))) * 2;
    x = (U32)(*v >> ((0x40 - nb) & 0x3f)) - 1;
    *v <<= nb & 0x3f;
    *pos += nb;
    return x;
}

/* The older code-length encoding. Its first bit picks: 0, a symbol list (count, then each symbol with its length
 * in up to 4 bits + 1; a single symbol has no length); 1, runs over the alphabet (a gamma start, then gamma run
 * lengths and gaps) with each length coded as an adaptive zigzag delta from a running average. Fills syms per
 * length and returns the symbol count, or -1. */
// 180045D20  newlz_arrays_huff.cpp
S32 FUN_180045d20(U64 *rd, U8 *syms, U32 *next)
{
    U64 v = rd[2], limit, t;
    U8 *p = (U8 *)rd[0], *end = (U8 *)rd[1];
    S64 pos = (S64)rd[3];
    U32 cnt = 0, k1, run, sh;
    S32 total = 0, avg, flag;
    flag = (S64)v < 0;
    v += v;
    if (flag) {
        t = v >> 0x3e;
        pos += 3;
        v <<= 2;
        sh = 0x14u >> (t & 0x1f);
        k1 = (U32)t + 1;
        limit = 1ull << ((0x3f - sh) & 0x3f);
        avg = 0x20;
        huff_refill(&p, end, &v, &pos);
        flag = (S64)v < 0;
        v += v;
        pos += 1;
        if (!flag) {
            if ((v & 0xff00000000000000ull) == 0) {
                total = -1;
                goto done;
            }
            cnt = huff_gamma(&v, &pos);
            if (0xff < cnt) {
                total = -1;
                goto done;
            }
        }
        do {
            huff_refill(&p, end, &v, &pos);
            run = huff_gamma(&v, &pos);
            if (0x100 < cnt + run) {
                return -1;
            }
            huff_refill(&p, end, &v, &pos);
            total += (S32)run;
            do {
                U32 lz, nbits, code, slot;
                S32 d, len;
                if (v < limit) {
                    return -1;
                }
                lz = (U32)__builtin_clzll(v);
                nbits = k1 + lz;
                code = (U32)(v >> ((0x40 - nbits) & 0x3f));
                v <<= nbits & 0x3f;
                pos += nbits;
                code = ((lz - 1) << (t & 0x1f)) + code;
                d = (S32)((code >> 1) ^ (U32)(-(S32)(code & 1)));
                len = d + ((avg + 2) >> 2);
                if (len < 1 || 0xb < len) {
                    return -1;
                }
                avg = ((avg * 3 + 2) >> 2) + len;
                slot = next[len];
                huff_refill(&p, end, &v, &pos);
                syms[slot] = (U8)cnt;
                cnt++;
                next[len] = slot + 1;
            } while (--run != 0);
            if (0xff < cnt) {
                break;
            }
            cnt += huff_gamma(&v, &pos);
        } while (cnt < 0x100);
        if (cnt != 0x100 || total < 2) {
            total = -1;
        }
    }
    else {
        U32 n = (U32)(v >> 0x38), k;
        v <<= 8;
        if (n == 0) {
            return -1;
        }
        if (n == 1) {
            *syms = (U8)(v >> 0x38);
            v <<= 8;
            pos += 0x11;
            total = 1;
            goto done;
        }
        k = (U32)(v >> 0x3d);
        v <<= 3;
        pos += 0xc;
        if (4 < (S32)k) {
            return -1;
        }
        total = (S32)n;
        do {
            U64 sym, len;
            U32 slot;
            S64 adv = pos >> 3;
            U64 w;
            if (end - p < 8) {
                w = FUN_180046da0(p, end);
            }
            else {
                w = __builtin_bswap64(*(U64u *)p);
            }
            p += adv;
            v |= w >> ((U8)(0x3f - (U8)pos) & 0x3f);
            sym = v >> 0x38;
            v <<= 8;
            len = (v >> 1) >> ((0x3f - k) & 0x3f);
            v <<= k & 0x3f;
            pos += (S64)k - adv * 8 + 8;
            if (0xb < (S32)len + 1) {
                return -1;
            }
            cnt++;
            slot = next[(S32)len + 1];
            syms[slot] = (U8)sym;
            next[(S32)len + 1] = slot + 1;
        } while ((S32)cnt < (S32)n);
    }
done:
    rd[2] = v;
    rd[3] = (U64)pos;
    rd[0] = (U64)p;
    rd[1] = (U64)end;
    return total;
}

/* The fast loop for type 4 (two groups of three streams, decoded together): 30 symbols per round, 5 per stream.
 * Each refill reads 8 bytes with a sentinel top bit (the backward streams byte-swapped), so after the round the
 * bits used are the sentinel's leading zeros plus the last code's length. Hand-written assembly in the original;
 * it leaves each stream byte-aligned with its partial byte in bits/cnt for FUN_1800469b0, and fails if a group's
 * streams crossed. */
static U8 huff_sym_r(U64 *x, const U16 *table)
{
    U16 e = table[*x & 0x7ff];
    *x >>= (e & 0xff);
    return (U8)(e >> 8);
}

static U64 huff_last(U64 x, const U16 *table)
{
    /* the round's last symbol: its entry plus the sentinel's leading zeros (only the low byte is used) */
    U16 e = table[x & 0x7ff];
    return (U64)__builtin_clzll(x) + e;
}

// 180001540  newlz_arrays_huff.cpp
U8 FUN_180001540(HuffState *s)
{
    U8 *f1, *b, *f3, *f1b, *bb, *f3b, *dst, *dst2;
    U64 c[6], x[6];
    const U16 *t = s->table;
    S32 k;
    c[0] = c[1] = c[2] = c[3] = c[4] = c[5] = 0;
    if ((U64)(s->end2 - s->dst2) < 0xf) {
        return 1;
    }
    f1 = s->f1;
    b = s->b;
    f3 = s->f3;
    if ((U64)(b - f3) < 8) {
        return 1;
    }
    b -= 8;
    f1b = s->f1b;
    bb = s->bb;
    f3b = s->f3b;
    if ((U64)(bb - f3b) < 8) {
        return 1;
    }
    bb -= 8;
    s->end2 -= 0xe;
    dst = s->dst;
    dst2 = s->dst2;
    for (;;) {
        if (f3 < f1 || b < f3) {
            break;
        }
        dst += 0xf;
        dst2 += 0xf;
        if (f3b < f1b || bb < f3b) {
            dst -= 0xf;
            dst2 -= 0xf;
            break;
        }
        x[0] = (*(U64u *)f1 | 0x8000000000000000ull) >> (c[0] & 0x3f);
        x[1] = __builtin_bswap64(*(U64u *)b | 0x80) >> (c[1] & 0x3f);
        x[2] = (*(U64u *)f3 | 0x8000000000000000ull) >> (c[2] & 0x3f);
        x[3] = (*(U64u *)f1b | 0x8000000000000000ull) >> (c[3] & 0x3f);
        x[4] = __builtin_bswap64(*(U64u *)bb | 0x80) >> (c[4] & 0x3f);
        x[5] = (*(U64u *)f3b | 0x8000000000000000ull) >> (c[5] & 0x3f);
        for (k = -0xf; k < -3; k += 3) {
            dst[k] = huff_sym_r(&x[0], t);
            dst[k + 1] = huff_sym_r(&x[1], t);
            dst[k + 2] = huff_sym_r(&x[2], t);
            dst2[k] = huff_sym_r(&x[3], t);
            dst2[k + 1] = huff_sym_r(&x[4], t);
            dst2[k + 2] = huff_sym_r(&x[5], t);
        }
        c[0] = huff_last(x[0], t);
        dst[-3] = (U8)(t[x[0] & 0x7ff] >> 8);
        c[1] = huff_last(x[1], t);
        dst[-2] = (U8)(t[x[1] & 0x7ff] >> 8);
        c[2] = huff_last(x[2], t);
        dst[-1] = (U8)(t[x[2] & 0x7ff] >> 8);
        c[3] = huff_last(x[3], t);
        dst2[-3] = (U8)(t[x[3] & 0x7ff] >> 8);
        c[4] = huff_last(x[4], t);
        dst2[-2] = (U8)(t[x[4] & 0x7ff] >> 8);
        c[5] = huff_last(x[5], t);
        dst2[-1] = (U8)(t[x[5] & 0x7ff] >> 8);
        f1 = s->f1 + ((U8)c[0] >> 3);
        c[0] &= 7;
        b -= (U8)c[1] >> 3;
        c[1] &= 7;
        f3 += (U8)c[2] >> 3;
        c[2] &= 7;
        s->f1 = f1;
        f1b += (U8)c[3] >> 3;
        c[3] &= 7;
        bb -= (U8)c[4] >> 3;
        c[4] &= 7;
        f3b += (U8)c[5] >> 3;
        c[5] &= 7;
        if (s->end2 <= dst2) {
            break;
        }
    }
    s->dst = dst;
    s->dst2 = dst2;
    s->end2 += 0xe;
    b += 8;
    if (f3 < f1) {
        return 0;
    }
    if (b <= f3 && (f3 != b || (c[1] | c[2]) != 0)) {
        return 0;
    }
    bb += 8;
    if (f3b < f1b) {
        return 0;
    }
    if (bb <= f3b && (f3b != bb || (c[4] | c[5]) != 0)) {
        return 0;
    }
    {
        U32 n = (U32)c[0];
        if (c[0] != 0) {
            s->bits[0] = (U32)*f1 >> (n & 0x1f);
            f1++;
            n = 8 - n;
        }
        s->f1 = f1;
        s->cnt[0] = n;
        n = (U32)c[1];
        if (c[1] != 0) {
            s->bits[1] = (U32)b[-1] >> (n & 0x1f);
            b--;
            n = 8 - n;
        }
        s->b = b;
        s->cnt[1] = n;
        n = (U32)c[2];
        if (c[2] != 0) {
            s->bits[2] = (U32)*f3 >> (n & 0x1f);
            f3++;
            n = 8 - n;
        }
        s->f3 = f3;
        s->cnt[2] = n;
        n = (U32)c[3];
        if (c[3] != 0) {
            s->bits[3] = (U32)*f1b >> (n & 0x1f);
            f1b++;
            n = 8 - n;
        }
        s->f1b = f1b;
        s->cnt[3] = n;
        n = (U32)c[4];
        if (c[4] != 0) {
            s->bits[4] = (U32)bb[-1] >> (n & 0x1f);
            bb--;
            n = 8 - n;
        }
        s->bb = bb;
        s->cnt[4] = n;
        n = (U32)c[5];
        if (c[5] != 0) {
            s->bits[5] = (U32)*f3b >> (n & 0x1f);
            f3b++;
            n = 8 - n;
        }
        s->f3b = f3b;
        s->cnt[5] = n;
    }
    return 1;
}
