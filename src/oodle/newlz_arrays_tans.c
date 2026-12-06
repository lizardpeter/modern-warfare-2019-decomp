/* newlz_arrays_tans.cpp and newlz_tans.cpp: tANS-coded byte arrays (type 1). The header holds the symbol counts
 * (normalized to 1 << L, L 8 to 11); the data is two bit streams, forward from the start and backward from the
 * end, feeding five interleaved states. */
#include "oodle.h"

#define TANS_FILE "v:\\devel\\projects\\oodle2\\core\\newlz_arrays_tans.cpp"

static S64 tans_error(int line, const char *msg)
{
    FUN_180092bc0();
    if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
        PTR_OodleCore_Plugin_Printf_Default_1800f43b0(0, TANS_FILE, line, msg);
    }
    FUN_180092bb0();
    return -1;
}

/* Bytes a table of 1 << bits entries needs, with room to align it. */
// 180051B30  newlz_tans.cpp
U64 FUN_180051b30(U8 bits)
{
    return (U64)((S64)(1 << (bits & 0x1f)) * 8 + 0x1f) & 0xfffffffffffffff0ull;
}

// 180051AF0  newlz_tans.cpp
TansTable *FUN_180051af0(TansTable *t, S64 size, S32 bits)
{
    S32 n = 1 << (bits & 0x1f);
    if (size < (S64)((U64)((S64)n * 8 + 0x1f) & 0xfffffffffffffff0ull)) {
        return 0;
    }
    t->size = (U32)n;
    t->bits = (U32)bits;
    t->entries = (U8 *)((U64)((U8 *)t + 0x1f) & 0xfffffffffffffff0ull);
    return t;
}

/* Returns comp, or -1. */
// 180048330  newlz_arrays_tans.cpp
S64 FUN_180048330(U8 *p, S64 comp, U8 *dst, S64 raw, U8 *scratch, U8 *scratch_end)
{
    /* the original's frame from rsp + 0x20, in its order */
    struct {
        U64 spill0;
        U64 rd[4];
        U64 spill[5];
        TansState s;
        S32 counts[0x144];
        U64 tail[3];
    } __attribute__((aligned(16))) fr;
    U8 *end = p + comp, *q, *e8, *a;
    U64 v, w, f0, b0, size;
    S64 n;
    U32 bits, mask;
    S32 fwd, bwd, flag;
    TansTable *tab;
    U8 ok;
    if (comp < 8) {
        return tans_error(0x47f, "OODLE ERROR : corruption : comp_len >= 8\n");
    }
    fr.rd[2] = 0;
    fr.rd[0] = (U64)p;
    fr.rd[1] = (U64)end;
    fr.rd[3] = 0x3f;
    v = (U64)(S64)(S32)(0 < end - p ? *p : 0) << 0x38;
    fr.rd[0] = (U64)(p + 1);
    fr.rd[2] = v;
    fr.rd[3] = 0x37;
    if (end - (p + 1) < 8) {
        w = FUN_180046da0(p + 1, end);
    }
    else {
        w = __builtin_bswap64(*(U64u *)(p + 1));
    }
    fr.rd[3] = 8;
    v |= w >> 8;
    fr.rd[0] = (U64)(p + 7);
    flag = (S64)v < 0;
    v += v;
    fr.rd[2] = v;
    if (flag) {
        return tans_error(0x490, "OODLE ERROR : corruption : flag == 0\n");
    }
    bits = (U32)(v >> 0x3e) + 8;
    v <<= 2;
    fr.rd[3] = 10;
    fr.rd[2] = v;
    ok = FUN_180052550(fr.rd, bits, fr.counts);
    if (ok == 0) {
        return -1;
    }
    q = (U8 *)fr.rd[0] - (0x3f - (S64)fr.rd[3]) / 8;
    n = end - q;
    if (n < 8) {
        if (n < 1) {
            return tans_error(0x4b2, "OODLE ERROR : corruption : tans_compLen > 0\n");
        }
        fr.tail[0] = 0;
        fr.tail[1] = 0;
        fr.tail[2] = 0;
        FUN_1800bf540(&fr.tail[1], q, (U64)n);
        end = (U8 *)&fr.tail[1] + n;
        q = (U8 *)&fr.tail[1];
    }
    size = FUN_180051b30((U8)bits);
    if (scratch_end - scratch < 0x10) {
        return -1;
    }
    a = (U8 *)((U64)(scratch + 0xf) & 0xfffffffffffffff0ull);
    if (scratch_end - a < (S64)size) {
        return -1;
    }
    tab = FUN_180051af0((TansTable *)a, (S64)size, (S32)bits);
    FUN_1800517a0(tab, fr.counts);
    f0 = *(U64u *)q;
    e8 = end - 8;
    b0 = __builtin_bswap64(*(U64u *)e8);
    mask = (1u << (bits & 0x1f)) - 1;
    fwd = 0x40 - (S32)bits * 3;
    bwd = (0x20 - (S32)bits) * 2;
    fr.s.dst = dst;
    fr.s.dst_end5 = dst - 5 + raw;
    fr.s.state[0] = mask & (U32)f0;
    f0 >>= bits;
    fr.s.state[1] = mask & (U32)b0;
    b0 >>= bits;
    fr.s.state[2] = mask & (U32)f0;
    f0 >>= bits;
    fr.s.fbit = (U32)fwd & 7;
    fr.s.f = q - ((S64)fwd >> 3) + 8;
    fr.s.bbit = (U32)bwd & 7;
    fr.s.b = e8 + ((S64)bwd >> 3);
    fr.s.fbits = (U32)(f0 >> bits);
    fr.s.bbits = (U32)(b0 >> bits);
    fr.s.entries = tab->entries;
    fr.s.state[3] = mask & (U32)b0;
    fr.s.state[4] = mask & (U32)f0;
    if ((DAT_1800f5f50 & 0x80) != 0) {
        ok = FUN_180002680(&fr.s);
    }
    else {
        ok = FUN_180002420(&fr.s);
    }
    if (ok == 0) {
        return -1;
    }
    if (FUN_180048870(&fr.s) == 0) {
        return -1;
    }
    return comp;
}

/* One tANS step: the entry for the state gives a mask (word 0), and in word 1 the bits to read (low byte), the
 * symbol (second byte) and the next state's base (top half). */
static U8 tans_step(U32 *st, U64 *x, const U8 *tab)
{
    U32 e1 = *(const U32 *)(tab + (U64)*st * 8 + 4), e0 = *(const U32 *)(tab + (U64)*st * 8);
    *st = (e0 & (U32)*x) + (e1 >> 0x10);
    *x >>= e1 & 0x3f;
    return (U8)(e1 >> 8);
}

/* The fast loop: 10 symbols per round, 5 from each stream (each state in turn), while 10 bytes of output remain
 * and the streams are 15 bytes apart. Refills read 8 bytes with a sentinel top bit; the sentinel's leading zeros
 * give the bits used. Hand-written assembly in the original. */
// 180002420  newlz_arrays_tans.cpp
U8 FUN_180002420(TansState *s)
{
    U8 *dst = s->dst, *end = s->dst_end5, *f, *b;
    const U8 *tab;
    U64 x, y;
    U32 c, lz, st0, st1, st2, st3, st4;
    if ((U64)(end - dst) < 0xa) {
        return 1;
    }
    f = s->f;
    b = s->b;
    if ((U64)(b - f) < 0xf) {
        return 1;
    }
    b -= 0xf;
    end -= 9;
    st0 = s->state[0];
    st1 = s->state[1];
    st2 = s->state[2];
    st3 = s->state[3];
    st4 = s->state[4];
    c = (U32)(-(S32)s->fbit);
    if (c != 0) {
        f -= 1;
        c += 8;
    }
    x = (*(U64u *)f | 0x8000000000000000ull) >> (c & 0x3f);
    c = (U32)(-(S32)s->bbit);
    if (c != 0) {
        b += 1;
        c += 8;
    }
    y = __builtin_bswap64(*(U64u *)(b + 7) | 0x80) >> (c & 0x3f);
    tab = s->entries;
    do {
        if (b < f) {
            break;
        }
        dst += 0xa;
        dst[-0xa] = tans_step(&st0, &x, tab);
        dst[-9] = tans_step(&st1, &x, tab);
        dst[-8] = tans_step(&st2, &x, tab);
        dst[-7] = tans_step(&st3, &x, tab);
        dst[-6] = tans_step(&st4, &x, tab);
        lz = (U32)__builtin_clzll(x);
        f += lz >> 3;
        x = (*(U64u *)f | 0x8000000000000000ull) >> (lz & 7);
        dst[-5] = tans_step(&st0, &y, tab);
        dst[-4] = tans_step(&st1, &y, tab);
        dst[-3] = tans_step(&st2, &y, tab);
        dst[-2] = tans_step(&st3, &y, tab);
        dst[-1] = tans_step(&st4, &y, tab);
        lz = (U32)__builtin_clzll(y);
        b -= lz >> 3;
        y = __builtin_bswap64(*(U64u *)(b + 7) | 0x80) >> (lz & 7);
    } while (dst < end);
    s->dst = dst;
    b += 0xf;
    s->state[0] = st0;
    s->state[1] = st1;
    s->state[2] = st2;
    s->state[3] = st3;
    s->state[4] = st4;
    lz = (U32)__builtin_clzll(x);
    c = lz;
    if (lz != 0) {
        f += 1;
        c = 8 - lz;
    }
    s->fbits = (U32)x;
    s->f = f;
    s->fbit = c;
    lz = (U32)__builtin_clzll(y);
    c = lz;
    if (lz != 0) {
        b -= 1;
        c = 8 - lz;
    }
    s->bbits = (U32)y;
    s->b = b;
    s->bbit = c;
    return 1;
}

/* A tANS step in the tail: the entry's byte 4 is the bits to read, byte 5 the symbol, the top half the base. */
static U8 tans_entry(const U8 *tab, U32 st, U32 *len, U32 *mask, U32 *base)
{
    const U8 *e = tab + (U64)st * 8;
    *len = e[4];
    *mask = *(const U32 *)e;
    *base = *(const U16 *)(e + 6);
    return e[5];
}

/* The tail, one symbol at a time with 32-bit refills, until the output end; when fewer than 10 bytes separate the
 * streams they move to a 32-byte copy. The streams must then meet exactly, and the five final states (each below
 * 256) are the last five bytes. */
// 180048870  newlz_arrays_tans.cpp
U8 FUN_180048870(TansState *s)
{
    U8 *f = s->f, *b = s->b, *dst, *end;
    const U8 *tab;
    U32 x = s->fbits, y = s->bbits, fc = s->fbit, bc = s->bbit;
    U32 st0, st1, st2, st3, st4, len, mask, base, len1;
    S64 pad = 0;
    U8 buf[0x20];
    if (b < f) {
        tans_error(0x32a, "OODLE ERROR : corruption : in1 >= in0\n");
        return 0;
    }
    st2 = s->state[2];
    st3 = s->state[3];
    st4 = s->state[4];
    tab = s->entries;
    dst = s->dst;
    st0 = s->state[0];
    st1 = s->state[1];
    end = s->dst_end5;
    while (dst < end) {
        if (b - f < 10) {
            S64 n;
            if (pad != 0) {
                tans_error(0x351, "OODLE ERROR : corruption : final_nbytes == 0\n");
        return 0;
            }
            f -= fc >> 3;
            fc &= 7;
            b += bc >> 3;
            bc &= 7;
            n = b - f;
            if (n < 0) {
                tans_error(0x357, "OODLE ERROR : corruption : in_left >= 0\n");
        return 0;
            }
            FUN_1800bf540(buf, f, (U64)n);
            b -= n;
            FUN_1800bf540(buf + 0x20 - n, b, (U64)n);
            pad = 0x20 - n;
            f = buf;
            b = buf + 0x20;
        }
        /* forward: st0, st1, st2, st3, st4 */
        x |= *(U32 *)f << (fc & 0x1f);
        f += (0x1f - fc) >> 3;
        fc |= 0x18;
        *dst++ = tans_entry(tab, st0, &len, &mask, &base);
        st0 = base + (mask & x);
        x >>= len & 0x1f;
        fc -= len;
        if (end <= dst) {
            break;
        }
        *dst++ = tans_entry(tab, st1, &len1, &mask, &base);
        fc -= len1;
        st1 = base + (x & mask);
        if (end <= dst) {
            break;
        }
        x = *(U32 *)f << (fc & 0x1f) | x >> (len1 & 0x1f);
        f += (0x1f - fc) >> 3;
        fc |= 0x18;
        *dst++ = tans_entry(tab, st2, &len, &mask, &base);
        st2 = base + (mask & x);
        x >>= len & 0x1f;
        fc -= len;
        if (end <= dst) {
            break;
        }
        *dst++ = tans_entry(tab, st3, &len1, &mask, &base);
        fc -= len1;
        st3 = base + (x & mask);
        if (end <= dst) {
            break;
        }
        x = *(U32 *)f << (fc & 0x1f) | x >> (len1 & 0x1f);
        f += (0x1f - fc) >> 3;
        fc |= 0x18;
        *dst++ = tans_entry(tab, st4, &len, &mask, &base);
        st4 = base + (mask & x);
        x >>= len & 0x1f;
        fc -= len;
        if (end <= dst) {
            break;
        }
        /* backward: the same, from the end */
        y |= __builtin_bswap32(*(U32 *)(b - 4)) << (bc & 0x1f);
        b -= (0x1f - bc) >> 3;
        bc |= 0x18;
        *dst++ = tans_entry(tab, st0, &len, &mask, &base);
        st0 = base + (mask & y);
        y >>= len & 0x1f;
        bc -= len;
        if (end <= dst) {
            break;
        }
        *dst++ = tans_entry(tab, st1, &len1, &mask, &base);
        bc -= len1;
        st1 = base + (y & mask);
        if (end <= dst) {
            break;
        }
        y = __builtin_bswap32(*(U32 *)(b - 4)) << (bc & 0x1f) | y >> (len1 & 0x1f);
        b -= (0x1f - bc) >> 3;
        bc |= 0x18;
        *dst++ = tans_entry(tab, st2, &len, &mask, &base);
        st2 = base + (mask & y);
        y >>= len & 0x1f;
        bc -= len;
        if (end <= dst) {
            break;
        }
        *dst++ = tans_entry(tab, st3, &len1, &mask, &base);
        bc -= len1;
        st3 = base + (y & mask);
        if (end <= dst) {
            break;
        }
        y = __builtin_bswap32(*(U32 *)(b - 4)) << (bc & 0x1f) | y >> (len1 & 0x1f);
        b -= (0x1f - bc) >> 3;
        bc |= 0x18;
        *dst++ = tans_entry(tab, st4, &len, &mask, &base);
        st4 = base + (mask & y);
        y >>= len & 0x1f;
        bc -= len;
    }
    if ((S64)((U64)(bc >> 3) + (U64)(fc >> 3) - (U64)f + (U64)b) != pad) {
        tans_error(0x3c6, "OODLE ERROR : corruption : rrPtrDiff(in1 - in0) == (SINTa)final_nbytes\n");
        return 0;
    }
    if (0xff < (st4 | st3 | st2 | st1 | st0)) {
        tans_error(0x3cd, "OODLE ERROR : corruption : tans_states_or <= 255\n");
        return 0;
    }
    end[0] = (U8)st0;
    end[1] = (U8)st1;
    end[2] = (U8)st2;
    end[3] = (U8)st3;
    end[4] = (U8)st4;
    return 1;
}

/* Builds the decode table from the counts (FUN_180052550's layout: [0] how many symbols have count 1, [1] how many
 * more, bytes from +8 the count-1 symbols, u32s from +0x108 count | symbol << 16). Entries are spread over four
 * lanes (the table split in quarters) in turn; count-1 symbols take the last entries. Entry: u32 mask, u8 bits,
 * u8 symbol, u16 next-state base. */
static U64 tans_template(U32 mask, U32 nb, U32 sym, U32 base)
{
    return (U64)mask | (U64)(U8)nb << 0x20 | (U64)(U8)sym << 0x28 | (U64)(U16)base << 0x30;
}

// 1800517A0  newlz_tans.cpp
void FUN_1800517a0(TansTable *t, S32 *counts)
{
    U32 L = t->size, bits = t->bits, rem, q, r, a, pos = 0;
    S64 n1 = counts[0], i;
    U8 *E = t->entries, *p, *ptr[4];
    U32 *m, *mend;
    U64 tmpl;
    rem = L - (U32)n1;
    q = rem >> 2;
    r = rem & 3;
    ptr[0] = E;
    a = q;
    if (r != 0) {
        a = q + 1;
    }
    ptr[1] = E + (U64)a * 8;
    a += q;
    if (1 < r) {
        a++;
    }
    ptr[2] = E + (U64)a * 8;
    a += q;
    if (2 < r) {
        a++;
    }
    ptr[3] = E + (U64)a * 8;
    tmpl = tans_template((U16)((1u << (bits & 0xf)) - 1), bits, 0, 0);
    p = E + (U64)rem * 8;
    for (i = 0; i < n1; i++) {
        *(U64 *)p = tmpl;
        p[5] = ((U8 *)counts)[8 + i];
        p += 8;
    }
    m = (U32 *)(counts + 0x42);
    mend = (U32 *)(counts + 0x42 + counts[1]);
    for (; m != mend; m++) {
        U32 cnt = *m & 0xffff, sym = *m >> 0x10;
        if (cnt < 5) {
            U32 msk = ((1u << cnt) - 1) << (pos & 3), k = cnt, j;
            msk |= msk >> 4;
            for (j = 0; j < cnt; j++) {
                U32 lane = (U32)__builtin_ctz(msk), nb;
                U8 *e;
                msk &= msk - 1;
                e = ptr[lane];
                ptr[lane] = e + 8;
                e[5] = (U8)sym;
                nb = bits - (U32)(31 - __builtin_clz(k));
                e[4] = (U8)nb;
                *(U32 *)e = (U16)((1u << (nb & 0xf)) - 1);
                *(U16 *)(e + 6) = (U16)((U16)k << (nb & 0xf)) & (U16)(L - 1);
                k++;
            }
        }
        else {
            U32 hb = (U32)(31 - __builtin_clz(cnt)), nb = bits - hb, lane, left, m4, mask;
            U64 inc = (U64)(U16)(1u << (nb & 0x1f)) << 0x30;
            mask = (1u << (nb & 0x1f)) - 1;
            left = (1u << ((hb + 1) & 0x1f)) - cnt;
            tmpl = tans_template((U16)mask, nb, sym, (U16)((U16)cnt << (nb & 0xf)) & (U16)(L - 1));
            for (lane = 0; lane < 4; lane++) {
                p = ptr[lane];
                m4 = (((pos - lane - 1) & 3) + cnt) >> 2;
                if ((S32)left < (S32)m4) {
                    U32 k;
                    for (k = 0; (S32)k < (S32)left; k++) {
                        *(U64 *)p = tmpl;
                        p += 8;
                        tmpl += inc;
                    }
                    nb--;
                    m4 -= left;
                    inc >>= 1;
                    tmpl = tans_template((U16)(mask >> 1), nb, sym, 0);
                    for (k = 0; (S32)k < (S32)m4; k++) {
                        *(U64 *)p = tmpl;
                        p += 8;
                        tmpl += inc;
                    }
                    left = cnt;
                }
                else {
                    U32 k;
                    for (k = 0; (S32)k < (S32)m4; k++) {
                        *(U64 *)p = tmpl;
                        p += 8;
                        tmpl += inc;
                    }
                    left -= m4;
                }
                ptr[lane] = p;
            }
        }
        pos += cnt;
    }
}

#define TANS_CORE_FILE "v:\\devel\\projects\\oodle2\\core\\newlz_tans.cpp"

static U8 tans_core_error(int line, const char *msg)
{
    FUN_180092bc0();
    if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
        PTR_OodleCore_Plugin_Printf_Default_1800f43b0(0, TANS_CORE_FILE, line, msg);
    }
    FUN_180092bb0();
    return 0;
}

/* The shared bit-reader refill (rd: position, end, bits MSB first, count used of the next byte). */
static void tans_refill(U8 **p, U8 *end, U64 *v, S64 *pos)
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

/* Reads the symbol counts (normalized to L = 1 << L_bits) into counts (see FUN_1800517a0). First bit 1: like the
 * newer Huffman lengths, a symbol count and runs (FUN_18004a6a0, FUN_18004a040), then each count as a zigzag
 * delta from a running average with 4-bit-ish extra-bit counts; 0: up to 9 symbols listed with their counts as
 * deltas of max_delta_bits each, and the last (most probable) symbol taking what is left. Returns 1, or 0. */
// 180052550  newlz_tans.cpp
U8 FUN_180052550(U64 *rd, U32 L_bits, S32 *counts)
{
    U8 *end = (U8 *)rd[1], *p = (U8 *)rd[0];
    S64 pos = (S64)rd[3];
    U64 v = rd[2];
    S32 flag;
    tans_refill(&p, end, &v, &pos);
    flag = (S64)v < 0;
    v += v;
    pos += 1;
    if (flag) {
        U8 lens[0x210];
        U16 runs[0x110];
        U64 rd2[4];
        ByteReader br;
        U32 nbase = (U32)(v >> 0x3d), n, extra = 0, L, base, sum = 0, avg = 6, tot;
        U8 *singles = (U8 *)counts + 8, *lp = lens, *e2, *p2;
        U32 *multi = (U32 *)(counts + 0x42);
        S64 c;
        S32 k, i;
        U64 t, w;
        v <<= 3;
        pos += 0xb;
        n = (U32)(v >> 0x38) + 1;
        v <<= 8;
        if (n < 2) {
            return 0;
        }
        if (n != 0x100) {
            U32 m = 0x101 - n, d, bits, thr, x;
            if ((S32)n < (S32)m) {
                m = n;
            }
            d = m * 2;
            bits = (U32)(31 - __builtin_clz(d - 1)) + 1;
            thr = (1u << (bits & 0x1f)) - d;
            x = (U32)(v >> ((0x40 - bits) & 0x3f));
            extra = (U32)((S32)x >> 1);
            if ((S32)extra < (S32)thr) {
                pos += bits - 1;
            }
            else {
                extra = x - thr;
                pos += bits;
            }
        }
        c = 0x3f - pos;
        br.end = end;
        br.bit = (U32)(-(S32)c) & 7;
        br.p = p - ((U64)(c + 7) >> 3);
        tot = extra + n;
        if (FUN_18004a6a0(lens, (S64)tot, &br) != (S64)tot) {
            return 0;
        }
        e2 = br.end;
        p2 = br.p;
        *(U64u *)(lens + tot) = 0;
        *(U64u *)(lens + tot + 8) = 0;
        rd2[2] = 0;
        rd2[3] = 0x3f;
        rd2[0] = (U64)p2;
        rd2[1] = (U64)e2;
        t = (U64)(S64)(S32)(0 < e2 - p2 ? *p2 : 0) << 0x38;
        p2++;
        rd2[0] = (U64)p2;
        rd2[2] = t;
        rd2[3] = 0x37;
        if (e2 - p2 < 8) {
            w = FUN_180046da0(p2, e2);
        }
        else {
            w = __builtin_bswap64(*(U64u *)p2);
        }
        rd2[3] = (U64)br.bit + 7;
        p2 += 6;
        t = (t | w >> 8) << (br.bit & 0x3f);
        rd2[0] = (U64)p2;
        rd2[2] = t;
        k = FUN_18004a040(runs, (S32)n, (S32)extra, lens + n, rd2);
        if (k < 0) {
            return 0;
        }
        end = (U8 *)rd2[1];
        pos = (S64)rd2[3];
        p = (U8 *)rd2[0];
        v = rd2[2];
        tans_refill(&p, end, &v, &pos);
        L = 1u << (L_bits & 0x1f);
        base = 1u << (nbase & 0x1f);
        for (i = 0; i < k; i++) {
            U32 sym = runs[i * 2], cnt = runs[i * 2 + 1], hi = sym << 0x10;
            do {
                U32 nx, val, cv, lim, a4;
                tans_refill(&p, end, &v, &pos);
                nx = (U32)*lp++ + nbase;
                a4 = (U32)((S32)avg >> 2);
                if (0xf < nx) {
                    return tans_core_error(0x480, "OODLE ERROR : corruption : nextra <= 15\n");
                }
                val = (U32)((v >> 1) >> ((0x3f - nx) & 0x3f));
                v <<= nx & 0x3f;
                pos += nx;
                cv = (1u << (nx & 0x1f)) - base + val;
                lim = a4 * 2;
                if ((S32)cv <= (S32)lim) {
                    cv = ((cv >> 1) ^ (U32)(-(S32)(cv & 1))) + a4;
                }
                if ((S32)cv < (S32)lim) {
                    lim = cv;
                }
                cv++;
                *singles = (U8)sym;
                avg += lim - a4;
                *multi = hi + cv;
                singles += cv == 1;
                multi += (S32)cv >= 2;
                sum += cv;
                sym++;
                hi += 0x10000;
            } while (--cnt != 0);
        }
        counts[0] = (S32)(singles - ((U8 *)counts + 8));
        counts[1] = (S32)(((U8 *)multi - (U8 *)(counts + 0x42)) >> 2);
        if (sum != L) {
            return tans_core_error(0x4a7, "OODLE ERROR : corruption : count_sum == L\n");
        }
    }
    else {
        U8 seen[0x100];
        U32 L = 1u << (L_bits & 0x1f), nsyms, nb, maxd, sum = 0, cur = 0, j, rest, sym;
        U8 *singles = (U8 *)counts + 8, *s0 = singles;
        U32 *multi = (U32 *)(counts + 0x42), *m0 = multi;
        S64 adv;
        U64 w;
        FUN_1800bf190(seen, 0, 0x100);
        adv = pos >> 3;
        if (end - p < 8) {
            w = FUN_180046da0(p, end);
        }
        else {
            w = __builtin_bswap64(*(U64u *)p);
        }
        p += adv;
        v |= w >> ((U8)(0x3f - (U8)pos) & 0x3f);
        pos += 3 - adv * 8;
        nsyms = (U32)(v >> 0x3d) + 2;
        v <<= 3;
        nb = L_bits != 0 ? (U32)(31 - __builtin_clz(L_bits)) + 1 : 0;
        maxd = (U32)(v >> ((0x40 - nb) & 0x3f));
        v <<= nb & 0x3f;
        pos += nb;
        if (maxd == 0) {
            return tans_core_error(0x306, "OODLE ERROR : max_delta_bits == 0\n");
        }
        if ((S32)L_bits < (S32)maxd) {
            return tans_core_error(0x30b, "OODLE ERROR : max_delta_bits > L_bits\n");
        }
        for (j = 0; (S32)j < (S32)(nsyms - 1); j++) {
            U32 d;
            adv = pos >> 3;
            if (end - p < 8) {
                w = FUN_180046da0(p, end);
            }
            else {
                w = __builtin_bswap64(*(U64u *)p);
            }
            p += adv;
            v |= w >> ((U8)(0x3f - (U8)pos) & 0x3f);
            pos += 8 - adv * 8;
            sym = (U32)(v >> 0x38);
            v <<= 8;
            if (seen[sym] != 0) {
                return tans_core_error(0x31a, "OODLE ERROR : corruption : ! seen[sym]\n");
            }
            d = (U32)(v >> ((0x40 - maxd) & 0x3f));
            v <<= maxd & 0x3f;
            pos += (S64)(S32)maxd;
            cur += d;
            if (cur == 0) {
                return tans_core_error(0x320, "OODLE ERROR : corruption : cur > 0\n");
            }
            seen[sym] = 1;
            if (cur == 1) {
                *singles++ = (U8)sym;
            }
            else {
                *multi++ = sym << 0x10 | cur;
            }
            sum += cur;
            if (L <= sum) {
                return tans_core_error(0x329, "OODLE ERROR : corruption : sum < L\n");
            }
        }
        adv = pos >> 3;
        if (end - p < 8) {
            w = FUN_180046da0(p, end);
        }
        else {
            w = __builtin_bswap64(*(U64u *)p);
        }
        p += adv;
        v |= w >> ((U8)(0x3f - (U8)pos) & 0x3f);
        pos += 8 - adv * 8;
        sym = (U32)(v >> 0x38);
        v <<= 8;
        if (seen[sym] != 0) {
            return tans_core_error(0x330, "OODLE ERROR : corruption : ! seen[mps]\n");
        }
        rest = L - sum;
        if (rest < cur || rest < 2) {
            return tans_core_error(0x339, "OODLE ERROR : last too small\n");
        }
        *multi++ = sym << 0x10 | rest;
        /* both lists sorted ascending (insertion sort) */
        if (s0 != singles) {
            U8 *a;
            for (a = s0 + 1; a != singles; a++) {
                U8 x = *a, *q = a;
                while (s0 < q && x < q[-1]) {
                    *q = q[-1];
                    q--;
                }
                *q = x;
            }
        }
        if (m0 != multi) {
            U32 *a;
            for (a = m0 + 1; a != multi; a++) {
                U32 x = *a, *q = a;
                while (m0 < q && x < q[-1]) {
                    *q = q[-1];
                    q--;
                }
                *q = x;
            }
        }
        counts[0] = (S32)(singles - ((U8 *)counts + 8));
        counts[1] = (S32)((multi - (U32 *)(counts + 0x42)));
    }
    rd[1] = (U64)end;
    rd[2] = v;
    rd[3] = (U64)pos;
    rd[0] = (U64)p;
    return 1;
}
