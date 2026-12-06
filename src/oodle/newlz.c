/* newlz.cpp: the Kraken quantum decoder. A quantum (up to 256 KB of output) is split into chunks of at most
 * 128 KB, each with a 3-byte big-endian header: bit 23 set means LZ-coded, with the mode in bits 19..22 and the
 * compressed length in bits 0..18; otherwise the chunk is a raw-or-entropy-coded byte array (FUN_180048e10).
 * Decoding of an LZ chunk runs in two phases, which the caller may run on two threads: phase 1 (bit 0) parses
 * the chunk's streams into the scratch area (FUN_18000a840), phase 2 (bit 1) runs the LZ copy (FUN_18000ad50). */
#include "oodle.h"

#define NEWLZ_FILE "v:\\devel\\projects\\oodle2\\core\\newlz.cpp"

/* Returns the compressed bytes used, or -1. scratch_size is also the out-parameter of the array decoders. */
// 1800094F0  newlz.cpp
S32 FUN_1800094f0(U8 *dst, U8 *dst_end, U8 *comp, S32 comp_len, U8 *comp_end, S64 window, U8 *scratch,
                  U64 scratch_size, U32 phase)
{
    U8 *scratch_end = scratch + scratch_size;
    U8 *end = comp + comp_len;
    U8 *out = dst;
    U8 *cp = comp;
    (void)comp_end;
    while (out < dst_end) {
        S64 len = dst_end - out;
        S64 wnd, used;
        U32 hdr;
        if (0x20000 < len) {
            len = 0x20000;
        }
        wnd = (out - dst) + window;
        if (end < cp + 4) {
            return -1;
        }
        hdr = (U32)cp[0] << 16 | (U32)cp[1] << 8 | cp[2];
        if (hdr < 0x800000) {
            /* a byte array: raw output bytes */
            U8 *r;
            if ((phase & 1) == 0) {
                r = FUN_180043f40(cp, end, &scratch_size, len);
            }
            else if (cp > out + len || end < out) {
                U8 *o = out;
                r = (U8 *)FUN_180048e10(&o, cp, end, &scratch_size, len, 0, scratch, scratch_end);
                if (o != out) {
                    return -1;
                }
            }
            else {
                /* the source overlaps the output: decode to scratch, then copy */
                U8 *o = scratch;
                r = (U8 *)FUN_180048e10(&o, cp, end, &scratch_size, len, 0, scratch, scratch_end);
                if (o != scratch) {
                    return -1;
                }
                FUN_1800bf540(out, scratch, (U64)len);
            }
            used = (S64)r;
            if (used < 0 || len <= used || (S64)scratch_size != len) {
                return -1;
            }
        }
        else {
            S32 mode = (S32)(hdr >> 19) & 0xf;
            cp += 3;
            used = hdr & 0x7ffff;
            if (end < cp + used) {
                return -1;
            }
            if (used < len) {
                S64 need;
                U8 *limit, *streams;
                if (len < 0x80) {
                    FUN_180092bc0();
                    if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
                        PTR_OodleCore_Plugin_Printf_Default_1800f43b0(0, NEWLZ_FILE, 0xc95,
                                                                      "OODLE ERROR : corruption : chunk_len >= 128\n");
                    }
                    FUN_180092bb0();
                    return -1;
                }
                need = FUN_180093c30(8, len);
                limit = scratch_end;
                if (scratch + need < scratch_end) {
                    limit = scratch + need;
                }
                streams = scratch + 0x60;
                if (limit <= streams) {
                    return -1;
                }
                if ((phase & 1) != 0) {
                    FUN_1800b4390(scratch, 0x60);
                    if (FUN_18000a840(mode, cp, cp + used, out, len, wnd, streams, limit, scratch) < 0) {
                        *(U64 *)scratch = 0;
                        return -1;
                    }
                }
                if ((phase & 2) != 0) {
                    if (*(U8 **)scratch != out) {
                        return -1;
                    }
                    if (FUN_18000ad50(mode, out, len, wnd, scratch) < 0) {
                        return -1;
                    }
                }
                /* both phases here: the next chunk reuses this scratch; one phase: keep this chunk's parse */
                scratch = phase != 3 ? limit : streams;
            }
            else {
                if (len < used || mode != 0) {
                    return -1;
                }
                if ((phase & 1) != 0) {
                    FUN_1800bf540(out, cp, (U64)len);
                }
            }
        }
        out += len;
        cp += used;
    }
    return (S32)(S64)cp - (S32)(S64)comp;
}

/* Phase 2 of an LZ chunk: the copy, by literal mode (0 delta literals, 1 raw literals). The first 8 bytes of a
 * stream (no window yet) are literals the parse already placed. */
// 18000AD50  newlz.cpp
S64 FUN_18000ad50(S32 mode, U8 *dst, S64 len, S64 window, U8 *parsed)
{
    S32 skip;
    if (1 < mode) {
        return -1;
    }
    skip = 0;
    if (window == 0) {
        skip = 8;
    }
    if (mode == 1) {
        if (!FUN_18000ae00(parsed, dst + skip, dst, dst + len, dst - window)) {
            return -1;
        }
    }
    else if (mode == 0) {
        if (!FUN_18000b500(parsed, dst + skip, dst, dst + len, dst - window)) {
            return -1;
        }
    }
    else if (FUN_180002cc0() != 0) {
        __debugbreak();
    }
    return 1;
}

/* The two copiers are one routine in two forms, raw or delta literals (a delta literal is added to the byte at the
 * last match offset). The parse (FUN_18000a840) leaves its streams in `parsed`: +0x10 new offsets (u32, one per
 * command that takes a new offset), +0x18 their count, +0x20 long lengths (u32), +0x28 count, +0x30 commands
 * (bytes), +0x38 count, +0x40 literals, +0x48 count, +0x50/+0x58 a stream that must be empty here. A command byte
 * is: bits 0-1 literal run (3: the next long length), bits 2-5 match length - 2 (15: the next long length + 14),
 * bits 6-7 which offset (0-2 a recent one, 3 a new one). Copies move 8 bytes at a time and may write up to 16 bytes
 * past a match, so the loop runs unchecked only while 0x150 bytes from the end, then checks each command. */
typedef U64 __attribute__((aligned(1))) U64u;

static U64 add8(U64 a, U64 b)
{
    /* eight byte-wise additions (paddb) */
    return ((a & 0x7f7f7f7f7f7f7f7full) + (b & 0x7f7f7f7f7f7f7f7full)) ^ ((a ^ b) & 0x8080808080808080ull);
}

static U8 lz_copy(U8 *parsed, U8 *d, U8 *dst_start, U8 *dst_end, U8 *window_start, S32 delta)
{
    U32 *offs, *offs0, *lens, *lens_end;
    U8 *cmd, *cmd_end, *lit, *lit_end, *lit_tail, *p50, *p50_end, *safe, *stop, *tail_base;
    S64 noffs, n, litlen, last, mlen, k;
    S32 recent[7];
    U8 tail[400];
    if (dst_end - dst_start < 0x10) {
        return 0;
    }
    p50 = *(U8 **)(parsed + 0x50);
    offs = offs0 = *(U32 **)(parsed + 0x10);
    noffs = *(S64 *)(parsed + 0x18);
    cmd = *(U8 **)(parsed + 0x30);
    lens = *(U32 **)(parsed + 0x20);
    lit = *(U8 **)(parsed + 0x40);
    n = *(S64 *)(parsed + 0x48);
    p50_end = p50 + *(S64 *)(parsed + 0x58) * 4;
    cmd_end = cmd + *(S64 *)(parsed + 0x38);
    recent[0] = recent[1] = recent[2] = 0;
    recent[3] = recent[4] = recent[5] = -8;
    safe = dst_start;
    if (0x14f < dst_end - dst_start) {
        safe = dst_end - 0x150;
    }
    lens_end = lens + *(S64 *)(parsed + 0x28);
    for (k = 0; k < 16; k++) {
        lens_end[k] = 3; /* lets the last commands read lengths without a check */
    }
    lit_end = lit + n;
    if (200 < n) {
        n = 200;
    }
    /* the last literals, copied before 200 zero bytes, so reads past the end of the literals stay in bounds */
    tail_base = tail + 200;
    lit_tail = lit_end - n;
    FUN_1800bf540(tail_base - n, lit_tail, (U64)n);
    FUN_1800bf190(tail_base, 0, 200);
    last = -8;
    if (cmd_end <= cmd) {
        goto done;
    }
    for (;;) {
        if (safe <= d) {
            break;
        }
        if (lit_tail <= lit) {
            if (lit_end < lit) {
                return 0;
            }
            lit = lit + (tail_base - lit_end);
            lit_tail = tail_base;
            lit_end = tail_base;
        }
        stop = cmd + 8;
        if (cmd_end - cmd < 8) {
            stop = cmd_end;
        }
        while (cmd < stop) {
            U8 c = *cmd;
            U32 next_len = *lens;
            S64 i, off;
            U8 *src;
            recent[6] = (S32)*offs;
            cmd++;
            litlen = c & 3;
            i = c >> 6;
            mlen = (c >> 2) & 0xf;
            if (litlen == 3) {
                lens++;
                litlen = next_len;
            }
            if (delta) {
                *(U64u *)d = add8(*(U64u *)(d + last), *(U64u *)lit);
            }
            else {
                *(U64u *)d = *(U64u *)lit;
            }
            if (8 < litlen) {
                if (delta) {
                    *(U64u *)(d + 8) = add8(*(U64u *)(d + 8 + last), *(U64u *)(lit + 8));
                }
                else {
                    *(U64u *)(d + 8) = *(U64u *)(lit + 8);
                }
                if (0x10 < litlen) {
                    if (delta) {
                        *(U64u *)(d + 0x10) = add8(*(U64u *)(d + 0x10 + last), *(U64u *)(lit + 0x10));
                    }
                    else {
                        *(U64u *)(d + 0x10) = *(U64u *)(lit + 0x10);
                    }
                    if (0x18 < litlen) {
                        S64 rem;
                        if (lit_tail - lit <= litlen && lit_end - lit < litlen) {
                            return 0;
                        }
                        if (safe - d < litlen && (dst_end - 0x10) - d < litlen) {
                            return 0;
                        }
                        rem = litlen - 0x18;
                        k = 0x18;
                        do {
                            rem -= 8;
                            if (delta) {
                                *(U64u *)(d + k) = add8(*(U64u *)(d + k + last), *(U64u *)(lit + k));
                            }
                            else {
                                *(U64u *)(d + k) = *(U64u *)(lit + k);
                            }
                            k += 8;
                        } while (0 < rem);
                    }
                }
            }
            d += litlen;
            lit += litlen;
            off = recent[3 + i];
            recent[3 + i] = recent[2 + i];
            recent[2 + i] = recent[1 + i];
            recent[1 + i] = recent[i];
            recent[3] = (S32)off;
            if (delta) {
                last = off;
            }
            offs = (U32 *)((U8 *)offs + ((i + 1) & 4));
            if ((U64)off < (U64)(window_start - d)) {
                return 0;
            }
            src = d + off;
            if (mlen == 0xf) {
                U64 total = (U32)(*lens + 0xe);
                U8 *m_end, *q;
                U64 words, w;
                lens++;
                if ((dst_end - 8) - d < (S64)total) {
                    return 0;
                }
                m_end = d + total;
                *(U64u *)d = *(U64u *)src;
                *(U64u *)(d + 8) = *(U64u *)(src + 8);
                *(U64u *)(d + 0x10) = *(U64u *)(src + 0x10);
                q = d + 0x18;
                src += 0x18;
                words = (U64)(m_end - q + 7) >> 3;
                if (m_end < q) {
                    words = 0;
                }
                for (w = 0; w < words; w++) {
                    *(U64u *)q = *(U64u *)src;
                    q += 8;
                    src += 8;
                }
                d = m_end;
                if (safe <= d) {
                    break;
                }
            }
            else {
                *(U64u *)d = *(U64u *)src;
                *(U64u *)(d + 8) = *(U64u *)(src + 8);
                d += mlen + 2;
            }
        }
        if (lens_end < offs || lens_end < lens) {
            return 0;
        }
        if (cmd_end <= cmd) {
            goto done;
        }
    }
    /* near the end: one command at a time, each checked */
    if (cmd_end <= cmd) {
        goto done;
    }
    do {
        U8 c;
        U32 next_len;
        S64 i, off;
        U8 *src;
        if (lit_tail <= lit) {
            if (lit_end < lit) {
                return 0;
            }
            lit = lit + (tail_base - lit_end);
            lit_tail = tail_base;
            lit_end = tail_base;
        }
        c = *cmd;
        next_len = *lens;
        recent[6] = (S32)*offs;
        cmd++;
        litlen = c & 3;
        i = c >> 6;
        mlen = (c >> 2) & 0xf;
        if (litlen == 3) {
            lens++;
            litlen = next_len;
        }
        if ((dst_end - 0x10) - d < litlen) {
            return 0;
        }
        if (delta) {
            *(U64u *)d = add8(*(U64u *)(d + last), *(U64u *)lit);
        }
        else {
            *(U64u *)d = *(U64u *)lit;
        }
        if (8 < litlen) {
            if (delta) {
                *(U64u *)(d + 8) = add8(*(U64u *)(d + 8 + last), *(U64u *)(lit + 8));
            }
            else {
                *(U64u *)(d + 8) = *(U64u *)(lit + 8);
            }
            if (0x10 < litlen) {
                if (delta) {
                    *(U64u *)(d + 0x10) = add8(*(U64u *)(d + 0x10 + last), *(U64u *)(lit + 0x10));
                }
                else {
                    *(U64u *)(d + 0x10) = *(U64u *)(lit + 0x10);
                }
                if (0x18 < litlen) {
                    S64 rem;
                    if (lit_tail - lit <= litlen && lit_end - lit < litlen) {
                        return 0;
                    }
                    rem = litlen - 0x18;
                    k = 0x18;
                    do {
                        rem -= 8;
                        if (delta) {
                            *(U64u *)(d + k) = add8(*(U64u *)(d + k + last), *(U64u *)(lit + k));
                        }
                        else {
                            *(U64u *)(d + k) = *(U64u *)(lit + k);
                        }
                        k += 8;
                    } while (0 < rem);
                }
            }
        }
        d += litlen;
        lit += litlen;
        off = recent[3 + i];
        recent[3 + i] = recent[2 + i];
        recent[2 + i] = recent[1 + i];
        recent[1 + i] = recent[i];
        recent[3] = (S32)off;
        if (delta) {
            last = off;
        }
        offs = (U32 *)((U8 *)offs + ((i + 1) & 4));
        if ((U64)off < (U64)(window_start - d)) {
            return 0;
        }
        src = d + off;
        if (mlen == 0xf) {
            U64 total = (U32)(*lens + 0xe);
            U8 *m_end, *q;
            U64 words, w;
            lens++;
            if ((dst_end - 8) - d < (S64)total) {
                return 0;
            }
            m_end = d + total;
            *(U64u *)d = *(U64u *)src;
            *(U64u *)(d + 8) = *(U64u *)(src + 8);
            *(U64u *)(d + 0x10) = *(U64u *)(src + 0x10);
            q = d + 0x18;
            src += 0x18;
            words = (U64)(m_end - q + 7) >> 3;
            if (m_end < q) {
                words = 0;
            }
            for (w = 0; w < words; w++) {
                *(U64u *)q = *(U64u *)src;
                q += 8;
                src += 8;
            }
            d = m_end;
        }
        else {
            *(U64u *)d = *(U64u *)src;
            *(U64u *)(d + 8) = *(U64u *)(src + 8);
            d += mlen + 2;
        }
        if (lens_end < offs || lens_end < lens) {
            return 0;
        }
    } while (cmd < cmd_end);

done:
    if (offs != offs0 + noffs || lens != lens_end || p50 != p50_end) {
        return 0;
    }
    if (d < dst_end) {
        n = dst_end - d;
        if (lit_end - lit != n) {
            return 0;
        }
        if (delta) {
            for (; 8 <= n; n -= 8) {
                *(U64u *)d = add8(*(U64u *)(d + last), *(U64u *)lit);
                d += 8;
                lit += 8;
            }
            for (; n != 0; n--) {
                *d = (U8)(d[last] + *lit);
                d++;
                lit++;
            }
        }
        else {
            for (; 0x40 <= n; n -= 0x40) {
                for (k = 0; k < 0x40; k += 8) {
                    *(U64u *)(d + k) = *(U64u *)(lit + k);
                }
                d += 0x40;
                lit += 0x40;
            }
            for (; 8 <= n; n -= 8) {
                *(U64u *)d = *(U64u *)lit;
                d += 8;
                lit += 8;
            }
            for (; n != 0; n--) {
                *d++ = *lit++;
            }
        }
    }
    return d == dst_end;
}

// 18000AE00  newlz.cpp
U8 FUN_18000ae00(U8 *parsed, U8 *dst, U8 *dst_start, U8 *dst_end, U8 *window_start)
{
    return lz_copy(parsed, dst, dst_start, dst_end, window_start, 0);
}

// 18000B500  newlz.cpp
U8 FUN_18000b500(U8 *parsed, U8 *dst, U8 *dst_start, U8 *dst_end, U8 *window_start)
{
    return lz_copy(parsed, dst, dst_start, dst_end, window_start, 1);
}

/* A logging helper the release build compiled to nothing; its arguments are still evaluated. */
// 18003C5F0  newlz.cpp
void FUN_18003c5f0(const char *fmt, ...)
{
    (void)fmt;
}

static S64 parse_error(int line, const char *msg)
{
    FUN_180092bc0();
    if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
        PTR_OodleCore_Plugin_Printf_Default_1800f43b0(0, NEWLZ_FILE, line, msg);
    }
    FUN_180092bb0();
    return -1;
}

/* Phase 1 of an LZ chunk: decode its streams into scratch and fill `parsed` (see lz_copy). The chunk is an
 * optional flags byte (0x80 | excess count, with a second byte when the count is 32 or more), then the literals
 * and command bytes as byte arrays, then the offsets: a byte array (or, after a first byte >= 0x80 giving a
 * scaling, two: high and low parts) and the lengths as a byte array, then the bit-packed extras FUN_1800550a0
 * decodes into 32-bit offsets and lengths. Returns 1, or -1 on corruption. */
// 18000A840  newlz.cpp
S64 FUN_18000a840(S32 mode, U8 *comp, U8 *comp_end, U8 *dst, S64 len, S64 window, U8 *scratch, U8 *scratch_end,
                  U8 *parsed)
{
    U64 *pr = (U64 *)parsed;
    U8 *p, *s, *lits, *cmds, *offs8, *offs8_low, *lens8, *offs32;
    U64 nlits, ncmds, noffs, noffs2, nlens;
    S64 r, r2, cap;
    U32 excess, scaling;
    U8 flags;
    char in_place;
    if (1 < mode) {
        return -1;
    }
    FUN_18003c5f0("newlz chunk type %d = %s [%d->%d]\n", mode, DAT_1800f4000[mode], len,
                  (S32)(S64)comp_end - (S32)(S64)comp);
    in_place = !(comp > dst + len || dst > comp_end);
    pr[0] = (U64)dst;
    pr[1] = (U64)scratch;
    if (comp_end - comp < 0xd) {
        return -1;
    }
    if (window == 0) {
        *(U64 *)dst = *(U64 *)comp;
        comp += 8;
    }
    flags = 0;
    p = comp;
    excess = 0;
    if (comp < comp_end && 0x7f < *comp) {
        U8 b = *comp;
        flags = b;
        p = comp + 1;
        if ((b & 0xc0) != 0x80) {
            return parse_error(0xa92, "OODLE ERROR : corruption : excess reserved flag bit nonzero\n");
        }
        excess = b & 0x3f;
        if (0x1f < excess) {
            if (p == comp_end) {
                return parse_error(0xa9b, "OODLE ERROR : corruption : truncated excess byte count\n");
            }
            excess = excess + (U32)*p * 0x20;
            p = comp + 2;
        }
    }
    /* literals */
    lits = scratch;
    cap = scratch_end - scratch;
    if (len < cap) {
        cap = len;
    }
    r = FUN_180048e10(&lits, p, comp_end, &nlits, cap, in_place, scratch, scratch_end);
    if (r < 0) {
        return -1;
    }
    s = scratch + nlits;
    pr[8] = (U64)lits;
    pr[9] = nlits;
    /* commands */
    cap = scratch_end - s;
    if (len < cap) {
        cap = len;
    }
    ncmds = 0;
    cmds = s;
    r2 = FUN_180048e10(&cmds, p + r, comp_end, &ncmds, cap, in_place, s, scratch_end);
    if (r2 < 0) {
        return -1;
    }
    p = p + r + r2;
    offs8_low = 0;
    noffs = 0;
    scaling = 0;
    s = s + ncmds;
    if (comp_end - p < 3) {
        return -1;
    }
    offs8 = s;
    if (*p < 0x80) {
        cap = scratch_end - s;
        if ((S64)ncmds < cap) {
            cap = (S64)ncmds;
        }
        r = FUN_180048e10(&offs8, p, comp_end, &noffs, cap, 0, s, scratch_end);
        if (r < 0) {
            return -1;
        }
        p = p + r;
        s = s + noffs;
    }
    else {
        scaling = (U32)*p - 0x7f;
        cap = scratch_end - s;
        if ((S64)ncmds < cap) {
            cap = (S64)ncmds;
        }
        r = FUN_180048e10(&offs8, p + 1, comp_end, &noffs, cap, 0, s, scratch_end);
        if (r < 0) {
            return -1;
        }
        p = p + 1 + r;
        s = s + noffs;
        if (scaling != 1) {
            cap = scratch_end - s;
            if ((S64)noffs < cap) {
                cap = (S64)noffs;
            }
            noffs2 = 0;
            offs8_low = s;
            r = FUN_180048e10(&offs8_low, p, comp_end, &noffs2, cap, 0, s, scratch_end);
            if (r < 0) {
                return -1;
            }
            p = p + r;
            s = s + noffs;
            if (noffs != noffs2) {
                return parse_error(0xb55, "OODLE ERROR : corruption : offsets_count == offsets_count_2\n");
            }
        }
    }
    /* lengths: at most one per four bytes of output */
    cap = scratch_end - s;
    if (len / 4 < cap) {
        cap = len / 4;
    }
    nlens = 0;
    lens8 = s;
    r = FUN_180048e10(&lens8, p, comp_end, &nlens, cap, 0, s, scratch_end);
    if (r < 0) {
        return -1;
    }
    offs32 = (U8 *)((U64)(s + nlens + 0xf) & 0xfffffffffffffff0ull);
    s = (U8 *)((U64)(offs32 + noffs * 4 + 0xf) & 0xfffffffffffffff0ull);
    if ((S64)(nlens * 4 + 0x40) <= scratch_end - s) {
        U64 *z = (U64 *)(s + nlens * 4);
        z[0] = 0;
        z[1] = 0;
        z[2] = 0;
        z[3] = 0;
        z[4] = 0;
        z[5] = 0;
        z[6] = 0;
        z[7] = 0;
        if (FUN_1800550a0(p + r, comp_end, offs8, offs8_low, (S64)noffs, scaling, lens8, (S64)nlens, (U32 *)offs32,
                          (U32 *)s, len + window, flags, excess) < 0) {
            return -1;
        }
        pr[2] = (U64)offs32;
        pr[4] = (U64)s;
        pr[3] = noffs;
        pr[5] = nlens;
        pr[6] = (U64)cmds;
        pr[7] = ncmds;
        return 1;
    }
    return parse_error(0xb9c, "OODLE ERROR : newlz scratch overflow\n");
}
