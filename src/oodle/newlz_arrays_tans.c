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
