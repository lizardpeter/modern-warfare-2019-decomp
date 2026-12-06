/* newlz_offsets.cpp: the extra bits of Kraken offsets and lengths. After the byte arrays, a chunk carries a
 * forward bit stream and a backward one (read from the end towards the middle), then `excess` bytes of large
 * lengths. The offsets decoders take the low bits of each offset from those streams; the lengths are the byte
 * array + 3, with 255 meaning "take the next large length + 255". */
#include "oodle.h"

#define OFFSETS_FILE "v:\\devel\\projects\\oodle2\\core\\newlz_offsets.cpp"

static S32 offsets_error(int line, const char *msg)
{
    FUN_180092bc0();
    if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
        PTR_OodleCore_Plugin_Printf_Default_1800f43b0(0, OFFSETS_FILE, line, msg);
    }
    FUN_180092bb0();
    return -1;
}

/* Returns 1, or -1 on corruption. flags is the chunk's flags byte: 0 means the backward stream starts with the
 * count of large lengths (an Elias-gamma code); otherwise the large lengths are the trailing `excess` bytes. */
// 1800550A0  newlz_offsets.cpp
S32 FUN_1800550a0(U8 *p, U8 *end, U8 *offs8, U8 *offs8_low, S64 noffs, U32 scaling, U8 *lens8, S64 nlens,
                  U32 *offs32, U32 *lens32, S64 end_pos, U8 flags, U32 excess_u)
{
    S64 excess = (S32)excess_u;
    /* one block, as on the original's stack: the large lengths (512 and a little slack the decoder may write
     * before it checks), and the safe space short streams are copied into so 8-byte reads stay in bounds */
    U8 area[0x8c0];
    U32 *large = (U32 *)area;
    U32 *large_end = (U32 *)(area + 0x800);
    U8 *buf = area + 0x850;
    U8 *e, *f, *b, *flim, *blim;
    U64 fwd, bwd;
    S64 fpos, bpos, count, len, pre, post, delta;
    U64 sf[4], sb[4];
    U32 *dend;
    S32 small;
    OffsetsIn in;
    U8 ok;
    (void)end_pos;
    if (end <= p && flags == 0) {
        return -1;
    }
    if (end - p < excess) {
        return offsets_error(0x5fa, "OODLE ERROR : corruption : excess_stream_bytes > comp_bytes\n");
    }
    e = end - excess;
    count = 0;
    small = 0;
    f = p;
    b = e;
    if (e <= p + 0x40) {
        small = 1;
        if (e < p) {
            return offsets_error(0x623, "OODLE ERROR : corruption : b >= f\n");
        }
        post = end - e;
        if (0x30 <= post) {
            post = 0x30;
        }
        len = e - p;
        FUN_1800bf540(buf, p, (U64)(post + len));
        b = buf + len;
        f = buf;
    }
    fwd = __builtin_bswap64(*(U64u *)f);
    bwd = *(U64u *)(b - 8);
    f += 7;
    b -= 7;
    bpos = 7;
    if (flags == 0) {
        S64 nb, nbytes;
        U64 next;
        if (bwd < 0x200000000000ull) {
            return -1;
        }
        nb = (S64)__builtin_clzll(bwd) * 2 + 1;
        bpos = nb + 7;
        nbytes = bpos >> 3;
        count = (S64)(bwd >> ((0x40 - nb) & 0x3f)) - 1;
        next = *(U64u *)(b - 8);
        b -= nbytes;
        bwd = (next >> ((0x3f - bpos) & 0x3f)) | (bwd << (nb & 0x3f));
        bpos -= nbytes * 8;
    }
    if (0 < noffs) {
        in.offs8 = offs8;
        in.offs8_end = offs8 + noffs;
        in.offs32 = offs32;
        in.f = f - 7;
        in.b = b + ((0x3f - bpos + 7) >> 3);
        in.fbit = 0;
        in.bbit = (U32)(-(0x3f - bpos)) & 7;
        if (scaling == 0) {
            ok = (DAT_1800f5f50 & 8) != 0 ? FUN_180057bb0(&in) : FUN_180055950(&in);
        }
        else {
            ok = (DAT_1800f5f50 & 8) != 0 ? FUN_180058090(&in) : FUN_1800560b0(&in);
        }
        if (ok == 0) {
            return -1;
        }
        f = in.f;
        b = in.b;
        if (b <= f + 0x40) {
            if (small == 0) {
                if (b < f) {
                    return offsets_error(0x6aa, "OODLE ERROR : corruption : b >= f\n");
                }
                pre = f - p;
                if (0x30 <= pre) {
                    pre = 0x30;
                }
                post = end - b;
                if (0x30 <= post) {
                    post = 0x30;
                }
                len = b - f;
                f -= pre;
                FUN_1800bf540(buf - pre, f, (U64)(post + pre + len));
                b = buf + len;
                f = buf;
            }
            else {
                if (b < f - 0x10) {
                    return offsets_error(0x6aa, "OODLE ERROR : corruption : b >= f-16\n");
                }
                if (b < buf - 0x10) {
                    return offsets_error(0x6aa, "OODLE ERROR : corruption : b >= safe_space+(32)\n");
                }
                if (buf + 0x50 < f) {
                    return offsets_error(0x6aa,
                                         "OODLE ERROR : corruption : f <= safe_space + sizeof(safe_space) -(32)\n");
                }
            }
        }
        fpos = (S64)in.fbit + 7;
        fwd = __builtin_bswap64(*(U64u *)f) << in.fbit;
        f += 7;
        bpos = (S64)in.bbit + 7;
        bwd = *(U64u *)(b - 8) << in.bbit;
        b -= 7;
        if (1 < scaling) {
            FUN_1800430f0(offs32, noffs, scaling, offs8_low);
        }
    }
    else {
        fpos = 7;
    }
    flim = e;
    blim = e;
    if (flags != 0) {
        delta = f - b - (0x3f - fpos) / 8 - (0x3f - bpos) / 8;
        if (delta != 0) {
            return offsets_error(0x6f4, "OODLE ERROR : corruption : ptr_delta == 0\n");
        }
        if (excess != 0) {
            /* the large lengths are the trailing bytes: read them forward */
            fwd = 0;
            fpos = 0x3f;
            f = e;
            bwd = 0;
            bpos = 0x3f;
            b = end;
            flim = end;
            blim = end;
        }
    }
    dend = lens32 + nlens;
    if (count == 0 && excess < 1) {
        delta = f - b - (0x3f - fpos) / 8 - (0x3f - bpos) / 8;
        if (delta != 0) {
            return offsets_error(0x815, "OODLE ERROR : corruption : ptr_delta == 0\n");
        }
        while (lens32 < dend - 7) {
            S32 k;
            for (k = 0; k < 8; k++) {
                lens32[k] = (U32)lens8[k] + 3;
            }
            lens32 += 8;
            lens8 += 8;
        }
        if (lens32 <= dend) {
            U64 n = (U64)((U8 *)dend - (U8 *)lens32 + 3) >> 2, i;
            for (i = 0; i < n; i++) {
                *lens32++ = (U32)*lens8++ + 3;
            }
        }
        return 1;
    }
    {
        S64 nlarge;
        U32 *x, *xend;
        sf[0] = (U64)f;
        sf[1] = (U64)flim;
        sf[2] = fwd;
        sf[3] = (U64)fpos;
        sb[0] = (U64)b;
        sb[1] = (U64)blim;
        sb[2] = bwd;
        sb[3] = (U64)bpos;
        nlarge = FUN_180054b60(sf, sb, large, large_end, count);
        if (nlarge < 0) {
            return offsets_error(0x717, "OODLE ERROR : corruption : invalid excess stream\n");
        }
        if (nlens < nlarge) {
            return offsets_error(0x71e, "OODLE ERROR : corruption : excess_u32_count > excesses_count\n");
        }
        x = large;
        xend = large + nlarge;
        while (lens32 < dend - 7) {
            U32 mask = 0;
            S32 k;
            for (k = 0; k < 8; k++) {
                if (lens8[k] == 0xff) {
                    mask |= 1u << k;
                }
                lens32[k] = (U32)lens8[k] + 3;
            }
            if (mask != 0) {
                do {
                    lens32[__builtin_ctz(mask)] = *x + 0x102;
                    x++;
                    mask &= mask - 1;
                } while (mask != 0);
                if (xend < x) {
                    return offsets_error(0x782,
                                         "OODLE ERROR : corruption : excesses_u32_ptr <= excesses_u32_end\n");
                }
            }
            lens32 += 8;
            lens8 += 8;
        }
        while (lens32 < dend) {
            U32 v = *lens8++;
            if (v == 0xff) {
                if (xend <= x) {
                    return offsets_error(0x7f1, "OODLE ERROR : corruption : excesses_u32_ptr < excesses_u32_end\n");
                }
                v = *x + 0xff;
                x++;
            }
            *lens32++ = v + 3;
        }
        if (x != xend) {
            return offsets_error(0x7f8, "OODLE ERROR : corruption : excesses_u32_ptr == excesses_u32_end\n");
        }
        return 1;
    }
}

/* One offset: its code byte c, and bits from one stream. c < 0xF0: (c >> 4) + 4 bits, offset
 * ((1 << n | bits) << 4) + (c & 15) - 248; else c - 0xE0 bits (at most 29), offset (1 << n | bits) - 1 + 0x7EFF01.
 * Stored negated. Returns 0 when the code is invalid. */
static S32 offset_value(U8 c, U64 window, U32 *bit, S32 *out)
{
    U32 n, total, bits;
    S32 v;
    if (c < 0xf0) {
        n = (c >> 4) + 4;
        total = *bit + n;
        bits = (U32)(window >> ((0x40 - total) & 0x3f)) & DAT_1800d2560[n];
        v = (S32)(((U32)(c & 0xf) - 0xe8) + bits * 0x10 + DAT_1800d2560[n] * 0x10);
    }
    else {
        n = (U32)c - 0xe0;
        if (0x1d < n) {
            return 0;
        }
        total = *bit + n;
        bits = (U32)(window >> ((0x40 - total) & 0x3f)) & DAT_1800d2560[n];
        v = (S32)(DAT_1800d2560[n] + 0x7eff01 + bits);
        if (0x3fffffff < v) {
            return 0;
        }
    }
    *bit = total;
    *out = -v;
    return 1;
}

/* The plain decoder (and the tail of the SIMD ones): offsets alternate between the forward and the backward
 * stream. When fewer than 8 bytes lie between them, both readers move to a 16-byte copy (the bytes at its start
 * for the forward reader, at its end for the backward one), so neither reads past the chunk. */
// 180055DD0  newlz_offsets.cpp
U8 FUN_180055dd0(OffsetsIn *in)
{
    U8 *f = in->f, *b = in->b, *c = in->offs8, *cend = in->offs8_end, *orig = 0;
    S32 *out = (S32 *)in->offs32;
    U32 fbit = in->fbit, bbit = in->bbit;
    S64 pad = 0;
    U64 local[2];
    local[0] = 0;
    local[1] = 0;
    if (b < f) {
        return 0;
    }
    while (c != cend) {
        U64 n = (U64)(b - f), fw, bw;
        U32 ftotal, btotal;
        if ((S64)n < 8) {
            if (pad != 0) {
                return 0;
            }
            orig = f;
            FUN_1800bf540(local, f, n);
            FUN_1800bf540((U8 *)local + 0x10 - n, f, n);
            f = (U8 *)local;
            b = (U8 *)(local + 2);
            pad = 0x10 - (S64)n;
        }
        fw = __builtin_bswap64(*(U64u *)f);
        bw = *(U64u *)(b - 8);
        ftotal = fbit;
        if (!offset_value(*c, fw, &ftotal, out)) {
            return 0;
        }
        c++;
        out++;
        btotal = bbit;
        if (c != cend) {
            if (!offset_value(*c, bw, &btotal, out)) {
                return 0;
            }
            c++;
            out++;
        }
        fbit = ftotal & 7;
        f += ftotal >> 3;
        bbit = btotal & 7;
        b -= btotal >> 3;
    }
    if (b - (S64)(fbit != 0) - (S64)(bbit != 0) - f < pad) {
        return 0;
    }
    if (pad == 0) {
        in->f = f;
        in->b = b;
    }
    else {
        in->f = orig + (f - (U8 *)local);
        in->b = orig + (b - (U8 *)local) - pad;
    }
    in->fbit = fbit;
    in->bbit = bbit;
    return 1;
}

/* The SSE4.1 decoder: eight offsets at a time, four from each stream, while at least 8 codes and 16 bytes
 * between the streams remain; then the plain decoder finishes. Byte lanes carry each offset's bit count, prefix
 * sums give each one's bit position, and the bits are gathered by byte shuffles and multiplies; 1 << n comes from
 * a float's exponent (n << 23 plus 1.0f, truncated). A group with any large offset (code >= 0xF0) takes the second
 * path, with 16-bit multiplies; a code above 0xFD fails. */
#include <smmintrin.h>

extern const __m128i DAT_1800d08a0, DAT_1800d1060, DAT_1800d29b0, DAT_1800d29e0, DAT_1800d29f0, DAT_1800d2a00,
    DAT_1800d2a10, DAT_1800d2a50, DAT_1800d2a70, DAT_1800d2aa0, DAT_1800d2ac0, DAT_1800d2ae0, DAT_1800d2b00,
    DAT_1800d2b10, DAT_1800d2b20, DAT_1800d2b30, DAT_1800d2b40, DAT_1800d2b50, DAT_1800d2b60;

#define K(name) _mm_load_si128(&name)

__attribute__((target("sse4.1"))) U8 FUN_180057bb0(OffsetsIn *in);

// 180057BB0  newlz_offsets.cpp
U8 FUN_180057bb0(OffsetsIn *in)
{
    U8 *c = in->offs8, *cend = in->offs8_end, *f, *b;
    U8 *out;
    __m128i x0, x1, x2, x3, x4, x5, x6, x8, x9, x10, x12, x13, x14, x15, x11;
    U32 pos;
    if (cend - c < 8) {
        return FUN_180055dd0(in);
    }
    b = in->b;
    f = in->f;
    if (b - f < 0x10) {
        return FUN_180055dd0(in);
    }
    out = (U8 *)in->offs32;
    x14 = K(DAT_1800d2b60);
    x15 = K(DAT_1800d29b0);
    x11 = K(DAT_1800d2ae0);
    cend -= 7;
    b -= 0x10;
    x13 = _mm_cvtsi32_si128((S32)(in->bbit << 8 | in->fbit));
    if (c < cend) {
        do {
            if (b < f) {
                break;
            }
            x0 = _mm_loadl_epi64((const __m128i *)c);
            x5 = _mm_loadu_si128((const __m128i *)f);
            x10 = _mm_loadu_si128((const __m128i *)b);
            x4 = _mm_and_si128(x0, x11);
            x9 = _mm_andnot_si128(x11, x0); /* low nibbles */
            x8 = _mm_cmpeq_epi8(x4, x11);   /* large codes */
            x4 = _mm_srli_epi16(x4, 4);
            x4 = _mm_add_epi8(x4, K(DAT_1800d29f0)); /* bit counts */
            if (_mm_testz_si128(x8, x8)) {
                x0 = _mm_add_epi8(x4, x13);
                x1 = _mm_add_epi8(_mm_slli_epi64(x0, 0x10), x0);
                x0 = _mm_add_epi8(_mm_slli_epi64(x1, 0x20), x1);
                x2 = _mm_shuffle_epi8(K(DAT_1800d2aa0), x0);
                x13 = x0;
                x3 = _mm_and_si128(_mm_srli_epi16(x0, 3), K(DAT_1800d2a50));
                x1 = x2;
                x2 = _mm_shuffle_epi8(x2, K(DAT_1800d2b50));
                pos = (U32)_mm_extract_epi16(x3, 3);
                x0 = _mm_shuffle_epi8(x3, K(DAT_1800d2a00));
                x1 = _mm_shuffle_epi8(x1, K(DAT_1800d2b40));
                x3 = _mm_shuffle_epi8(x3, K(DAT_1800d2a10));
                f += pos & 0xff;
                b -= (U64)pos >> 8;
                x0 = _mm_sub_epi8(x0, K(DAT_1800d29e0));
                x13 = _mm_and_si128(_mm_srli_epi64(x13, 0x30), K(DAT_1800d1060));
                x5 = _mm_shuffle_epi8(x5, x0);
                x0 = _mm_sub_epi8(K(DAT_1800d2a70), x3);
                x5 = _mm_mullo_epi32(x5, x1);
                x10 = _mm_shuffle_epi8(x10, x0);
                x0 = _mm_cvtepu8_epi32(x4);
                x5 = _mm_srli_epi32(x5, 8);
                x0 = _mm_slli_epi32(x0, 0x17);
                x10 = _mm_mullo_epi32(x10, x2);
                x4 = _mm_shuffle_epi8(x4, x14);
                x0 = _mm_add_epi32(x0, K(DAT_1800d2ac0));
                x10 = _mm_srli_epi32(x10, 8);
                x4 = _mm_slli_epi32(x4, 0x17);
                x4 = _mm_add_epi32(x4, K(DAT_1800d2ac0));
                x2 = _mm_cvttps_epi32(_mm_castsi128_ps(x0));
                x0 = _mm_unpacklo_epi32(x5, x10);
                x3 = _mm_cvttps_epi32(_mm_castsi128_ps(x4));
                x5 = _mm_unpackhi_epi32(x5, x10);
                x1 = _mm_andnot_si128(x2, x0);
                x0 = _mm_cvtepu8_epi32(x9);
                x9 = _mm_shuffle_epi8(x9, x14);
                x1 = _mm_slli_epi32(_mm_sub_epi32(x1, x2), 4);
                x6 = _mm_sub_epi32(_mm_sub_epi32(x15, x1), x0);
                x0 = _mm_slli_epi32(_mm_sub_epi32(_mm_andnot_si128(x3, x5), x3), 4);
                x2 = _mm_sub_epi32(_mm_sub_epi32(x15, x0), x9);
            }
            else {
                __m128i x7;
                x12 = K(DAT_1800d2b00);
                x0 = _mm_subs_epu8(x0, x12);
                if (!_mm_testz_si128(x0, x0)) {
                    return 0;
                }
                x6 = K(DAT_1800d2a70);
                x12 = _mm_add_epi8(x12, x9);
                x12 = _mm_and_si128(x12, x8);
                x12 = _mm_add_epi8(x12, x4);
                x7 = x5;
                x0 = _mm_add_epi8(x12, x13);
                x1 = _mm_add_epi8(_mm_slli_epi64(x0, 0x10), x0);
                x2 = _mm_add_epi8(_mm_slli_epi64(x1, 0x20), x1);
                x3 = _mm_shuffle_epi8(K(DAT_1800d2aa0), x2);
                x1 = _mm_and_si128(_mm_srli_epi16(x2, 3), K(DAT_1800d2a50));
                x13 = x2;
                x2 = K(DAT_1800d2b30);
                x13 = _mm_and_si128(_mm_srli_epi64(x13, 0x30), K(DAT_1800d1060));
                pos = (U32)_mm_extract_epi16(x1, 3);
                x4 = x1;
                x0 = x1;
                x1 = x3;
                f += pos & 0xff;
                x0 = _mm_shuffle_epi8(x0, K(DAT_1800d2a10));
                x4 = _mm_shuffle_epi8(x4, K(DAT_1800d2a00));
                x3 = _mm_shuffle_epi8(x3, K(DAT_1800d2b20));
                b -= (U64)pos >> 8;
                x4 = _mm_sub_epi8(x4, K(DAT_1800d29e0));
                x1 = _mm_shuffle_epi8(x1, K(DAT_1800d2b10));
                x6 = _mm_sub_epi8(x6, x0);
                x0 = _mm_sub_epi8(x4, K(DAT_1800d08a0));
                x5 = _mm_shuffle_epi8(x5, x4);
                x5 = _mm_mullo_epi16(x5, x1);
                x7 = _mm_shuffle_epi8(x7, x0);
                x5 = _mm_srli_epi32(x5, 8);
                x0 = _mm_add_epi8(x6, K(DAT_1800d08a0));
                x7 = _mm_mullo_epi16(x7, x1);
                x7 = _mm_or_si128(x7, x5);
                x5 = _mm_shuffle_epi8(x10, x0);
                x10 = _mm_shuffle_epi8(x10, x6);
                x6 = x15;
                x0 = _mm_cvtepu8_epi32(x12);
                x12 = _mm_shuffle_epi8(x12, x14);
                x10 = _mm_mullo_epi16(x10, x3);
                x5 = _mm_mullo_epi16(x5, x3);
                x0 = _mm_slli_epi32(x0, 0x17);
                x10 = _mm_srli_epi32(x10, 8);
                x12 = _mm_slli_epi32(x12, 0x17);
                x0 = _mm_add_epi32(x0, K(DAT_1800d2ac0));
                x12 = _mm_add_epi32(x12, K(DAT_1800d2ac0));
                x5 = _mm_or_si128(x5, x10);
                x1 = _mm_cvttps_epi32(_mm_castsi128_ps(x0));
                x0 = _mm_unpacklo_epi32(x7, x5);
                x7 = _mm_unpackhi_epi32(x7, x5);
                x4 = _mm_andnot_si128(x1, x0);
                x0 = _mm_cvttps_epi32(_mm_castsi128_ps(x12));
                x4 = _mm_sub_epi32(x4, x1);
                x1 = _mm_cvtepu8_epi32(x9);
                x3 = x0;
                x2 = _mm_sub_epi32(x2, x4);
                x4 = _mm_slli_epi32(x4, 4);
                x3 = _mm_andnot_si128(x3, x7);
                x6 = _mm_sub_epi32(x6, x4);
                x3 = _mm_sub_epi32(x3, x0);
                x0 = _mm_cvtepi8_epi32(x8);
                x6 = _mm_sub_epi32(x6, x1);
                x8 = _mm_srli_epi64(x8, 0x20);
                x6 = _mm_blendv_epi8(x6, x2, x0);
                x0 = _mm_cvtepi8_epi32(x8);
                x1 = K(DAT_1800d2b30);
                x2 = x15;
                x9 = _mm_shuffle_epi8(x9, x14);
                x1 = _mm_sub_epi32(x1, x3);
                x3 = _mm_slli_epi32(x3, 4);
                x2 = _mm_sub_epi32(_mm_sub_epi32(x2, x3), x9);
                x2 = _mm_blendv_epi8(x2, x1, x0);
            }
            _mm_storeu_si128((__m128i *)out, x6);
            c += 8;
            _mm_storeu_si128((__m128i *)(out + 0x10), x2);
            out += 0x20;
        } while (c < cend);
    }
    in->offs8 = c;
    in->offs32 = (U32 *)out;
    in->b = b + 0x10;
    in->f = f;
    pos = (U32)_mm_extract_epi16(x13, 0) & 0xffff;
    in->bbit = pos >> 8;
    in->fbit = pos & 7;
    return FUN_180055dd0(in);
}

/* The decoders for scaled offsets (the chunk's offsets byte >= 0x80): a code c gives n = c >> 3 bits (at most 26)
 * and the offset is ((c & 7 | 8) << n | bits) - 8, stored negated; the scaling multiplies them afterwards
 * (FUN_1800430f0). */
// 1800564E0  newlz_offsets.cpp
U8 FUN_1800564e0(OffsetsIn *in)
{
    U8 *f = in->f, *b = in->b, *c = in->offs8, *cend = in->offs8_end, *orig = 0;
    U32 *out = in->offs32;
    U32 fbit = in->fbit, bbit = in->bbit;
    S64 pad = 0;
    U64 local[2];
    local[0] = 0;
    local[1] = 0;
    if (b < f) {
        return 0;
    }
    while (c != cend) {
        U64 n = (U64)(b - f), fw, bw;
        U32 ftotal, btotal, k;
        if ((S64)n < 8) {
            if (pad != 0) {
                return 0;
            }
            FUN_1800bf540(local, f, n);
            FUN_1800bf540((U8 *)local + 0x10 - n, f, n);
            orig = f;
            f = (U8 *)local;
            b = (U8 *)(local + 2);
            pad = 0x10 - (S64)n;
        }
        bw = *(U64u *)(b - 8);
        k = *c >> 3;
        if (0x1a < k) {
            return 0;
        }
        fw = __builtin_bswap64(*(U64u *)f);
        ftotal = fbit + k;
        *out = 8 - (((U32)(fw >> ((0x40 - ftotal) & 0x3f)) & DAT_1800d2560[k]) | ((U32)(*c & 7) | 8) << k);
        out++;
        c++;
        btotal = bbit;
        if (c != cend) {
            k = *c >> 3;
            if (0x1a < k) {
                return 0;
            }
            btotal = bbit + k;
            *out = 8 - (((U32)(bw >> ((0x40 - btotal) & 0x3f)) & DAT_1800d2560[k]) | ((U32)(*c & 7) | 8) << k);
            out++;
            c++;
        }
        fbit = ftotal & 7;
        f += ftotal >> 3;
        bbit = btotal & 7;
        b -= btotal >> 3;
    }
    if (b - (S64)(fbit != 0) - (S64)(bbit != 0) - f < pad) {
        return 0;
    }
    if (pad == 0) {
        in->f = f;
        in->b = b;
    }
    else {
        in->f = orig + (f - (U8 *)local);
        in->b = orig + (b - (U8 *)local) - pad;
    }
    in->fbit = fbit;
    in->bbit = bbit;
    return 1;
}

extern const __m128i DAT_1800cf640, DAT_1800d10a0, DAT_1800d2990, DAT_1800d29a0, DAT_1800d29c0, DAT_1800d29d0,
    DAT_1800d2a20, DAT_1800d2a30, DAT_1800d2a40, DAT_1800d2a60, DAT_1800d2a80, DAT_1800d2a90, DAT_1800d2ab0,
    DAT_1800d2ad0, DAT_1800d2af0;
extern __m128i DAT_1800f5ef0; /* a function-local static, set on first use */
extern U32 DAT_1800f5f00;     /* its guard */

__attribute__((target("sse4.1"))) U8 FUN_180058090(OffsetsIn *in);

/* SSE4.1, scaled: sixteen offsets at a time while every code has at most 15 bits (16-bit lanes suffice), else
 * eight with 32-bit assembly; a code above 0xD7 fails. */
// 180058090  newlz_offsets.cpp
U8 FUN_180058090(OffsetsIn *in)
{
    U8 *c = in->offs8, *cend = in->offs8_end, *f, *b;
    U8 *out, *out1, *out3;
    __m128i x0, x1, x2, x3, x4, x5, x6, x7, x8, x9, x10, x11, x12, x13, x14, x15;
    U32 guard, pos;
    if (cend - c < 0x10) {
        return FUN_1800564e0(in);
    }
    b = in->b;
    f = in->f;
    if (b - f < 0x10) {
        return FUN_1800564e0(in);
    }
    out = (U8 *)in->offs32;
    x14 = K(DAT_1800d2aa0);
    x15 = K(DAT_1800d2990);
    cend -= 0xf;
    b -= 0x10;
    x12 = _mm_cvtsi32_si128((S32)(in->bbit << 8 | in->fbit));
    if (c < cend) {
        guard = DAT_1800f5f00;
        x9 = _mm_load_si128(&DAT_1800f5ef0);
        out1 = out + 0x10;
        out3 = out + 0x30;
        do {
            if (b < f) {
                break;
            }
            x8 = _mm_loadu_si128((const __m128i *)c);
            x10 = _mm_loadu_si128((const __m128i *)f);
            x6 = _mm_srli_epi16(_mm_and_si128(K(DAT_1800d2af0), x8), 3);
            x11 = _mm_loadu_si128((const __m128i *)b);
            x1 = _mm_add_epi8(x6, x12);
            if (_mm_testz_si128(x8, K(DAT_1800d2ab0))) {
                x5 = K(DAT_1800d2a60);
                x7 = x10;
                x0 = _mm_add_epi8(_mm_slli_si128(x1, 2), x1);
                x1 = _mm_add_epi8(_mm_slli_si128(x0, 4), x0);
                x2 = _mm_add_epi8(_mm_slli_si128(x1, 8), x1);
                x3 = _mm_shuffle_epi8(x14, x2);
                x1 = _mm_and_si128(_mm_srli_epi16(x2, 3), K(DAT_1800d2a50));
                x12 = _mm_and_si128(_mm_srli_si128(x2, 0xe), x15);
                x2 = K(DAT_1800d08a0);
                pos = (U32)_mm_extract_epi16(x1, 7);
                x0 = _mm_shuffle_epi8(x1, K(DAT_1800d2a40));
                x4 = _mm_shuffle_epi8(x1, K(DAT_1800d2a30));
                x1 = K(DAT_1800d29d0);
                f += pos & 0xff;
                b -= (U64)pos >> 8;
                x4 = _mm_sub_epi8(x4, K(DAT_1800cf640));
                x5 = _mm_sub_epi8(x5, x0);
                x1 = _mm_and_si128(x1, x3);
                x0 = _mm_sub_epi8(x4, x2);
                x2 = _mm_add_epi8(x2, x5);
                x10 = _mm_shuffle_epi8(x10, x4);
                x10 = _mm_mullo_epi16(x10, x1);
                x7 = _mm_shuffle_epi8(x7, x0);
                x3 = _mm_srli_epi16(x3, 8);
                x10 = _mm_srli_epi16(x10, 8);
                x7 = _mm_mullo_epi16(x7, x1);
                x1 = x8;
                x0 = _mm_shuffle_epi8(x11, x2);
                x11 = _mm_shuffle_epi8(x11, x5);
                x7 = _mm_or_si128(x7, x10);
                x5 = _mm_setzero_si128();
                x13 = x7;
                x11 = _mm_mullo_epi16(x11, x3);
                x0 = _mm_mullo_epi16(x0, x3);
                x11 = _mm_srli_epi16(x11, 8);
                x2 = _mm_unpacklo_epi8(x6, x6);
                x1 = _mm_unpacklo_epi8(x1, x5);
                x0 = _mm_or_si128(x0, x11);
                x13 = _mm_unpackhi_epi16(x13, x0);
                x7 = _mm_unpacklo_epi16(x7, x0);
                if ((guard & 1) == 0) {
                    x9 = K(DAT_1800d10a0);
                    guard |= 1;
                    _mm_store_si128(&DAT_1800f5ef0, x9);
                    DAT_1800f5f00 = guard;
                }
                x10 = K(DAT_1800d2a20);
                x11 = K(DAT_1800d2a90);
                x1 = _mm_add_epi16(_mm_slli_epi16(x1, 4), x11);
                x2 = _mm_subs_epu8(x2, x10);
                x6 = _mm_unpackhi_epi8(x6, x6);
                x4 = _mm_shuffle_epi8(x9, x2);
                x0 = _mm_unpacklo_epi16(x5, x1);
                x3 = _mm_unpackhi_epi16(x5, x1);
                x4 = _mm_and_si128(x4, x7);
                x0 = _mm_cvttps_epi32(_mm_castsi128_ps(x0));
                x8 = _mm_unpackhi_epi8(x8, x5);
                x7 = K(DAT_1800d29a0);
                x2 = _mm_unpacklo_epi16(x4, x5);
                x4 = _mm_unpackhi_epi16(x4, x5);
                x2 = _mm_or_si128(x2, x0);
                x0 = _mm_cvttps_epi32(_mm_castsi128_ps(x3));
                x1 = _mm_sub_epi32(x7, x2);
                x4 = _mm_or_si128(x4, x0);
                _mm_storeu_si128((__m128i *)out, x1);
                x1 = _mm_sub_epi32(x7, x4);
                _mm_storeu_si128((__m128i *)out1, x1);
                if ((guard & 1) == 0) {
                    x9 = K(DAT_1800d10a0);
                    guard |= 1;
                    _mm_store_si128(&DAT_1800f5ef0, x9);
                    DAT_1800f5f00 = guard;
                }
                x6 = _mm_subs_epu8(x6, x10);
                x4 = _mm_shuffle_epi8(x9, x6);
                x8 = _mm_slli_epi16(x8, 4);
                out3 += 0x40;
                c += 0x10;
                out += 0x40;
                out1 += 0x40;
                x4 = _mm_and_si128(x4, x13);
                x8 = _mm_add_epi16(x8, x11);
                x0 = _mm_unpacklo_epi16(x5, x8);
                x2 = _mm_unpacklo_epi16(x4, x5);
                x3 = _mm_unpackhi_epi16(x5, x8);
                x0 = _mm_cvttps_epi32(_mm_castsi128_ps(x0));
                x4 = _mm_unpackhi_epi16(x4, x5);
                x2 = _mm_or_si128(x2, x0);
                x0 = _mm_cvttps_epi32(_mm_castsi128_ps(x3));
                x4 = _mm_or_si128(x4, x0);
                x1 = _mm_sub_epi32(x7, x2);
                x7 = _mm_sub_epi32(x7, x4);
                _mm_storeu_si128((__m128i *)(out - 0x20), x1);
                _mm_storeu_si128((__m128i *)(out3 - 0x40), x7);
            }
            else {
                x6 = _mm_subs_epu8(x6, K(DAT_1800d2a80));
                if (!_mm_testz_si128(x6, x6)) {
                    return 0;
                }
                x5 = K(DAT_1800d2a70);
                x6 = x11;
                x0 = _mm_add_epi8(_mm_slli_epi64(x1, 0x10), x1);
                x7 = x10;
                x2 = _mm_add_epi8(_mm_slli_epi64(x0, 0x20), x0);
                x3 = _mm_shuffle_epi8(x14, x2);
                x1 = _mm_srli_epi16(x2, 3);
                x12 = _mm_srli_epi64(x2, 0x30);
                x2 = K(DAT_1800d08a0);
                x1 = _mm_and_si128(x1, K(DAT_1800d2a50));
                x12 = _mm_and_si128(x12, x15);
                pos = (U32)_mm_extract_epi16(x1, 3);
                x4 = _mm_shuffle_epi8(x1, K(DAT_1800d2a00));
                x0 = x1;
                x1 = x3;
                f += pos & 0xff;
                b -= (U64)pos >> 8;
                c += 8;
                x0 = _mm_shuffle_epi8(x0, K(DAT_1800d2a10));
                x1 = _mm_shuffle_epi8(x1, K(DAT_1800d2b10));
                x4 = _mm_sub_epi8(x4, K(DAT_1800d29e0));
                x3 = _mm_shuffle_epi8(x3, K(DAT_1800d2b20));
                x5 = _mm_sub_epi8(x5, x0);
                x10 = _mm_shuffle_epi8(x10, x4);
                x0 = x4;
                x4 = K(DAT_1800d29a0);
                x10 = _mm_mullo_epi16(x10, x1);
                x0 = _mm_sub_epi8(x0, x2);
                x2 = _mm_add_epi8(x2, x5);
                x11 = _mm_shuffle_epi8(x11, x5);
                x5 = _mm_setzero_si128();
                x11 = _mm_mullo_epi16(x11, x3);
                x6 = _mm_shuffle_epi8(x6, x2);
                x7 = _mm_shuffle_epi8(x7, x0);
                x8 = _mm_unpacklo_epi8(x8, x5);
                x2 = K(DAT_1800d29c0);
                x7 = _mm_mullo_epi16(x7, x1);
                x6 = _mm_mullo_epi16(x6, x3);
                x2 = _mm_and_si128(x2, x8);
                x10 = _mm_srli_epi32(x10, 8);
                x2 = _mm_slli_epi16(x2, 4);
                x7 = _mm_or_si128(x7, x10);
                x8 = _mm_slli_epi16(x8, 4);
                x2 = _mm_add_epi16(x2, K(DAT_1800d2ad0));
                x8 = _mm_add_epi16(x8, K(DAT_1800d2a90));
                x11 = _mm_srli_epi32(x11, 8);
                x0 = _mm_unpacklo_epi16(x5, x2);
                x5 = _mm_unpackhi_epi16(x5, x2);
                x1 = _mm_unpacklo_epi16(_mm_setzero_si128(), x8);
                x2 = _mm_cvttps_epi32(_mm_castsi128_ps(x0));
                x6 = _mm_or_si128(x6, x11);
                x3 = _mm_unpackhi_epi16(_mm_setzero_si128(), x8);
                x0 = _mm_unpacklo_epi32(x7, x6);
                x7 = _mm_unpackhi_epi32(x7, x6);
                x2 = _mm_andnot_si128(x2, x0);
                x0 = _mm_cvttps_epi32(_mm_castsi128_ps(x1));
                x1 = x4;
                x2 = _mm_or_si128(x2, x0);
                x0 = _mm_cvttps_epi32(_mm_castsi128_ps(x3));
                x1 = _mm_sub_epi32(x1, x2);
                x2 = _mm_cvttps_epi32(_mm_castsi128_ps(x5));
                _mm_storeu_si128((__m128i *)out, x1);
                x2 = _mm_andnot_si128(x2, x7);
                x2 = _mm_or_si128(x2, x0);
                x4 = _mm_sub_epi32(x4, x2);
                _mm_storeu_si128((__m128i *)out1, x4);
                out += 0x20;
                out3 += 0x20;
                out1 += 0x20;
            }
        } while (c < cend);
    }
    in->offs8 = c;
    in->offs32 = (U32 *)out;
    in->b = b + 0x10;
    in->f = f;
    pos = (U32)_mm_extract_epi16(x12, 0) & 0xffff;
    in->bbit = pos >> 8;
    in->fbit = pos & 7;
    return FUN_1800564e0(in);
}

__attribute__((target("sse4.1"))) void FUN_180043610(U32 *offs32, S64 n, U32 scaling, U8 *low);

/* Scaled offsets: offset * scaling - low byte (the offsets are negative, so this adds the low part).
 * SSE4.1 form, sixteen at a time. */
// 180043610  newlz_offsets.cpp
void FUN_180043610(U32 *offs32, S64 n, U32 scaling, U8 *low)
{
    S64 i = 0;
    __m128i s = _mm_set1_epi32((S32)scaling);
    if (0xf < n) {
        do {
            __m128i *o = (__m128i *)(offs32 + i);
            _mm_storeu_si128(o, _mm_sub_epi32(_mm_mullo_epi32(_mm_loadu_si128(o), s),
                                              _mm_cvtepu8_epi32(_mm_cvtsi32_si128(*(S32 *)(low + i)))));
            _mm_storeu_si128(o + 1, _mm_sub_epi32(_mm_mullo_epi32(_mm_loadu_si128(o + 1), s),
                                                  _mm_cvtepu8_epi32(_mm_cvtsi32_si128(*(S32 *)(low + i + 4)))));
            _mm_storeu_si128(o + 2, _mm_sub_epi32(_mm_mullo_epi32(_mm_loadu_si128(o + 2), s),
                                                  _mm_cvtepu8_epi32(_mm_cvtsi32_si128(*(S32 *)(low + i + 8)))));
            _mm_storeu_si128(o + 3, _mm_sub_epi32(_mm_mullo_epi32(_mm_loadu_si128(o + 3), s),
                                                  _mm_cvtepu8_epi32(_mm_cvtsi32_si128(*(S32 *)(low + i + 12)))));
            i += 0x10;
        } while (i + 0x10 <= n);
    }
    for (; i < n; i++) {
        offs32[i] = scaling * offs32[i] - low[i];
    }
}

void FUN_1800430f0(U32 *offs32, S64 n, U32 scaling, U8 *low);

/* The same, dispatching to SSE4.1 when present; the SSE2 form here widens the low bytes by unpacking, with the
 * same results lane for lane (written per lane). */
// 1800430F0  newlz_offsets.cpp
void FUN_1800430f0(U32 *offs32, S64 n, U32 scaling, U8 *low)
{
    S64 i = 0, k;
    if ((DAT_1800f5f50 & 8) != 0) {
        FUN_180043610(offs32, n, scaling, low);
        return;
    }
    if (0xf < n) {
        do {
            for (k = 0; k < 0x10; k++) {
                offs32[i + k] = offs32[i + k] * scaling - low[i + k];
            }
            i += 0x10;
        } while (i + 0x10 <= n);
    }
    for (; i < n; i++) {
        offs32[i] = offs32[i] * scaling - low[i];
    }
}

/* Large lengths: gamma codes (n leading zero bits; the value is the top 2n + 7 bits of the window, minus 64),
 * alternating between the forward and the backward stream until the two meet. Each reader
 * is {position, limit, bits, bit count}. Returns how many were decoded (which must be `count` when that is
 * nonzero), or -1. */
static S64 gamma_bits(U64 v)
{
    return (S64)__builtin_clzll(v) * 2 + 7;
}

static S64 large_done(S32 *p, S32 *out, S32 *out_end, S64 count)
{
    S64 n;
    if (out_end < p) {
        return -1;
    }
    n = p - out;
    if (count != 0 && count != n) {
        return -1;
    }
    return n;
}

// 180054B60  newlz_offsets.cpp
S64 FUN_180054b60(U64 *fwd, U64 *bwd, U32 *out_u, U32 *out_end_u, S64 count)
{
    S32 *out = (S32 *)out_u, *out_end = (S32 *)out_end_u, *p;
    S64 bpos = (S64)bwd[3], fpos = (S64)fwd[3], nb1, nb2;
    U64 bv = bwd[2], fv = fwd[2], v1, v2, t;
    U8 *b = (U8 *)bwd[0], *f = (U8 *)fwd[0], *b2, *vb1, *vb2;
    U64 buf[8];
    S64 pre, post;
    buf[0] = buf[1] = buf[2] = buf[3] = buf[4] = buf[5] = buf[6] = buf[7] = 0;
    vb1 = f - (0x3f - fpos) / 8;
    vb2 = b + (0x3f - bpos) / 8;
    if (vb2 < vb1) {
        FUN_180092bc0();
        if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
            PTR_OodleCore_Plugin_Printf_Default_1800f43b0(0, OFFSETS_FILE, 0x4fe,
                                                          "OODLE ERROR : corruption : vb1_init <= vb2_init\n");
        }
        FUN_180092bb0();
        return -1;
    }
    p = out;
    /* four at a time while more than 32 bytes separate the streams */
    while (0x20 < b - f) {
        if (out_end < p) {
            return -1;
        }
        fv |= __builtin_bswap64(*(U64u *)f) >> ((0x3f - fpos) & 0x3f);
        f += fpos >> 3;
        bv |= *(U64u *)(b - 8) >> ((0x3f - bpos) & 0x3f);
        b2 = b - (bpos >> 3);
        if (fv < 0x8000000000000ull) {
            return -1;
        }
        nb1 = gamma_bits(fv);
        fpos = fpos + nb1 - (fpos >> 3) * 8;
        if (bv < 0x8000000000000ull) {
            return -1;
        }
        nb2 = gamma_bits(bv);
        bpos = bpos + nb2 - (bpos >> 3) * 8;
        p[0] = (S32)(fv >> ((0x40 - nb1) & 0x3f)) - 0x40;
        p[1] = (S32)(bv >> ((0x40 - nb2) & 0x3f)) - 0x40;
        t = *(U64u *)f;
        f += fpos >> 3;
        v1 = __builtin_bswap64(t) >> ((0x3f - fpos) & 0x3f) | fv << (nb1 & 0x3f);
        b = b2 - (bpos >> 3);
        v2 = *(U64u *)(b2 - 8) >> ((0x3f - bpos) & 0x3f) | bv << (nb2 & 0x3f);
        if (v1 < 0x8000000000000ull) {
            return -1;
        }
        nb1 = gamma_bits(v1);
        fpos = fpos + nb1 - (fpos >> 3) * 8;
        fv = v1 << (nb1 & 0x3f);
        if (v2 < 0x8000000000000ull) {
            return -1;
        }
        nb2 = gamma_bits(v2);
        bv = v2 << (nb2 & 0x3f);
        bpos = bpos + nb2 - (bpos >> 3) * 8;
        p[2] = (S32)(v1 >> ((0x40 - nb1) & 0x3f)) - 0x40;
        p[3] = (S32)(v2 >> ((0x40 - nb2) & 0x3f)) - 0x40;
        p += 4;
    }
    /* the rest from a zero-padded copy, checking that the streams have not crossed */
    pre = f - vb1;
    if (8 <= pre) {
        pre = 8;
    }
    post = vb2 - b;
    if (8 <= post) {
        post = 8;
    }
    FUN_1800bf540((U8 *)(buf + 3) - pre, f - pre, (U64)(post + pre + (b - f)));
    b = (U8 *)(buf + 3) + (b - f);
    f = (U8 *)(buf + 3);
    vb2 = b + (0x3f - bpos) / 8;
    for (; p <= out_end; p += 2) {
        S64 r;
        t = *(U64u *)f;
        f += fpos >> 3;
        r = fpos - (fpos >> 3) * 8;
        v1 = fv | __builtin_bswap64(t) >> ((0x3f - fpos) & 0x3f);
        if (v1 < 0x8000000000000ull) {
            if (f - (0x32 - r) / 8 <= vb2) {
                return -1;
            }
            return large_done(p, out, out_end, count);
        }
        nb1 = gamma_bits(v1);
        fpos = r + nb1;
        fv = v1 << (nb1 & 0x3f);
        vb1 = f - (0x3f - fpos) / 8;
        if (vb2 < vb1) {
            return large_done(p, out, out_end, count);
        }
        p[0] = (S32)(v1 >> ((0x40 - nb1) & 0x3f)) - 0x40;
        r = bpos - (bpos >> 3) * 8;
        v2 = bv | *(U64u *)(b - 8) >> ((0x3f - bpos) & 0x3f);
        b -= bpos >> 3;
        if (v2 < 0x8000000000000ull) {
            if (vb1 <= b + (0x32 - r) / 8) {
                return -1;
            }
            return large_done(p + 1, out, out_end, count);
        }
        nb2 = gamma_bits(v2);
        bpos = r + nb2;
        bv = v2 << (nb2 & 0x3f);
        vb2 = b + (0x3f - bpos) / 8;
        if (vb2 < vb1) {
            return large_done(p + 1, out, out_end, count);
        }
        p[1] = (S32)(v2 >> ((0x40 - nb2) & 0x3f)) - 0x40;
    }
    return -1;
}
