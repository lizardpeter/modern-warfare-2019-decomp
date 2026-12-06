/* newlz_arrays.cpp (and newlz_arrays.inl, included by newlz.cpp): byte arrays. A header gives the type and sizes:
 * type 0 is stored bytes; 1 to 5 are entropy-coded (2 and 4 Huffman, 1, 3 and 5 the other coders) and decode into
 * the destination, using scratch past it when the destination is the scratch area itself. */
#include "oodle.h"

static S64 arrays_error(const char *file, int line, const char *msg)
{
    FUN_180092bc0();
    if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
        PTR_OodleCore_Plugin_Printf_Default_1800f43b0(0, file, line, msg);
    }
    FUN_180092bb0();
    return -1;
}

#define ARRAYS_INL "v:\\devel\\projects\\oodle2\\core\\newlz_arrays.inl"
#define ARRAYS_CPP "v:\\devel\\projects\\oodle2\\core\\newlz_arrays.cpp"

/* Decodes the array at p into *out (or, for stored bytes that need no copy, points *out at them) and sets *len.
 * Returns the bytes used, or -1. Headers: byte 0 >= 0x80 with type (bits 4-6) 0: 12-bit length, 2 bytes;
 * byte 0 < 0x80, type 0: 18-bit length, 3 bytes; three zero bytes alone: an empty array. */
// 180048E10  newlz_arrays.inl
S64 FUN_180048e10(U8 **out, U8 *p, U8 *end, U64 *raw_len, S64 max_len, char copy, U8 *scratch, U8 *scratch_end)
{
    U8 *data = p + 2;
    U8 b0;
    U32 type, len;
    if (end < data) {
        return arrays_error(ARRAYS_INL, 0x2f, "OODLE ERROR : corruption : from_ptr+2 <= from_end\n");
    }
    b0 = *p;
    type = b0 >> 4;
    if (b0 < 0x80) {
        if (end < p + 4) {
            if (p + 3 != end) {
                return -1;
            }
            if (((U32)b0 << 16 | (U32)p[1] << 8 | p[2]) != 0) {
                return arrays_error(ARRAYS_INL, 0x72, "OODLE ERROR : corruption : header == 0\n");
            }
            *out = 0;
            *raw_len = 0;
            return 3;
        }
        if (type != 0) {
            return FUN_180043d40(type, out, p, end, raw_len, max_len, scratch, scratch_end);
        }
        data = p + 3;
        len = (U32)(b0 & 3) << 16 | (U32)p[1] << 8 | p[2];
        if ((b0 & 0xfc) != 0) {
            return -1;
        }
    }
    else {
        type = type & 7;
        if (type != 0) {
            return FUN_180043d40(type, out, p, end, raw_len, max_len, scratch, scratch_end);
        }
        len = ((U32)b0 << 8 | p[1]) & 0xfff;
    }
    if ((S64)len <= max_len && data + len <= end) {
        if (copy == 0) {
            *out = data;
            *raw_len = len;
            return data + len - p;
        }
        FUN_1800bf540(*out, data, len);
        *raw_len = len;
        return data + len - p;
    }
    return -1;
}

/* An entropy-coded array. Headers: byte 0 < 0x80: 5 bytes, a 40-bit big-endian {type 4, raw size - 1 18,
 * compressed size 18}; else 3 bytes, {1, type 3, raw - compressed - 1 10, compressed size 10}. */
// 180043D40  newlz_arrays.cpp
S64 FUN_180043d40(U32 type, U8 **out, U8 *p, U8 *end, U64 *len, S64 max_len, U8 *scratch, U8 *scratch_end)
{
    U8 *data, *dst;
    S64 comp, raw, used;
    if (5 < type) {
        return -1;
    }
    if (*p < 0x80) {
        if (end < p + 5) {
            return arrays_error(ARRAYS_CPP, 0x3c2, "OODLE ERROR : corruption : from_ptr+5 <= from_end\n");
        }
        data = p + 5;
        comp = (S64)((U32)(p[2] & 3) << 16 | (U32)p[3] << 8 | p[4]);
        if (end < data + comp) {
            return -1;
        }
        raw = (S64)(((U32)(p[0] & 0xf) << 14 | (U32)p[1] << 6 | p[2] >> 2) + 1);
        if (max_len < raw) {
            return -1;
        }
        if (raw <= comp) {
            return -1;
        }
    }
    else {
        if (end < p + 4) {
            return arrays_error(ARRAYS_CPP, 0x3a2, "OODLE ERROR : corruption : from_ptr+4 <= from_end\n");
        }
        data = p + 3;
        comp = (S64)((U32)(p[1] & 3) << 8 | p[2]);
        if (end < data + comp) {
            return -1;
        }
        raw = comp + (S64)((U32)(p[0] & 0xf) << 6 | p[1] >> 2) + 1;
        if (max_len < raw) {
            return -1;
        }
    }
    dst = *out;
    if (dst == scratch) {
        if (scratch_end - scratch < raw) {
            return -1;
        }
        scratch = scratch + raw;
    }
    if (type == 5) {
        used = FUN_18004c700(data, comp, dst, raw, scratch, scratch_end);
    }
    else if (type == 3) {
        used = FUN_180048fc0(data, comp, dst, (U64)raw, scratch, scratch_end);
    }
    else if (type == 1) {
        used = FUN_180048330(data, comp, dst, raw, scratch, scratch_end);
    }
    else {
        used = FUN_180046510(data, comp, dst, (U64)raw, type == 4);
    }
    if (comp != used) {
        return -1;
    }
    *len = (U64)raw;
    return data + comp - p;
}

/* Type 5: several arrays, concatenated into the destination (count in the low 7 bits of the first byte, at least
 * 2), or with the top bit set the indexed form (FUN_18004c8c0). Returns the bytes used, or -1. */
// 18004C700  newlz_arrays.cpp
S64 FUN_18004c700(U8 *p, S64 comp, U8 *dst, S64 raw, U8 *scratch, U8 *scratch_end)
{
    U8 *end = p + comp, *q, *dend;
    U32 n;
    S32 i;
    U64 len, x;
    U8 *parts;
    S64 r;
    if (comp < 6) {
        return -1;
    }
    n = *p & 0x7f;
    if ((S32)n < 2) {
        return -1;
    }
    if ((*p & 0x80) != 0) {
        r = FUN_18004c8c0(p, end, dst, dst + raw, &parts, &len, 1, &x, 1, scratch, scratch_end);
        if (r < 0) {
            return -1;
        }
        return len != (U64)raw ? -1 : r;
    }
    q = p + 1;
    dend = dst + raw;
    for (i = 0; i < (S32)n; i++) {
        r = FUN_180048e10(&dst, q, end, &len, dend - dst, 1, scratch, scratch_end);
        if (r < 0) {
            return -1;
        }
        q += r;
        dst = dst + len;
    }
    if (dst != dend) {
        return -1;
    }
    return q - p;
}

#include <emmintrin.h>

/* Type 3, run-length arrays: commands are read backwards from the end, literal bytes
 * forwards from the start (after an optional entropy-coded prefix of the command bytes, decoded into scratch).
 * A command byte c: 0 or >= 0x30, up to 15 literals then up to 15 fill bytes (~c & 15, c >> 4); 0x10-0x2F with the
 * byte before it, up to 63 literals and up to 127 fill bytes; 1, the next literal becomes the fill byte; 2-8 with
 * the byte before it, (n - 0x1FF) * 64 literals; 9-15 likewise, (n - 0x8FF) * 128 fill bytes. Copies move 16 or 64
 * bytes at a time; near either end the loop switches to padded copies on the stack. Returns comp, or -1. */
static void rle_short(U8 c, U8 **lit, U8 **d, __m128i fill)
{
    U64 n = (U32)(-1 - (S32)c) & 0xf;
    __m128i x = _mm_loadu_si128((const __m128i *)*lit);
    *lit += n;
    _mm_storeu_si128((__m128i *)*d, x);
    *d += n;
    _mm_storeu_si128((__m128i *)*d, fill);
    *d += (U64)c >> 4;
}

static void rle_long(U8 **cmd, U8 **lit, U8 **d, __m128i fill)
{
    U32 w = (U32) * (U16 *)(*cmd - 2) - 0x1000;
    U64 n = w & 0x3f, run = (U64)w >> 6;
    *cmd -= 2;
    _mm_storeu_si128((__m128i *)*d, _mm_loadu_si128((const __m128i *)*lit));
    _mm_storeu_si128((__m128i *)(*d + 0x10), _mm_loadu_si128((const __m128i *)(*lit + 0x10)));
    _mm_storeu_si128((__m128i *)(*d + 0x20), _mm_loadu_si128((const __m128i *)(*lit + 0x20)));
    _mm_storeu_si128((__m128i *)(*d + 0x30), _mm_loadu_si128((const __m128i *)(*lit + 0x30)));
    *lit += n;
    *d += n;
    _mm_storeu_si128((__m128i *)*d, fill);
    _mm_storeu_si128((__m128i *)(*d + 0x10), fill);
    _mm_storeu_si128((__m128i *)(*d + 0x20), fill);
    if (0x30 < run) {
        U8 *a = (U8 *)((U64)(*d + 0xf) & 0xfffffffffffffff0ull);
        S32 k;
        for (k = 0x20; k < 0x80; k += 0x10) {
            _mm_store_si128((__m128i *)(a + k), fill);
        }
    }
    *d += run;
}

static void rle_fill(U8 **d, U64 run, __m128i fill)
{
    U8 *a = (U8 *)((U64)(*d + 0xf) & 0xfffffffffffffff0ull), *e, *q;
    _mm_storeu_si128((__m128i *)*d, fill);
    *d += run;
    e = *d - 0x40;
    _mm_storeu_si128((__m128i *)e, fill);
    _mm_storeu_si128((__m128i *)(*d - 0x30), fill);
    _mm_storeu_si128((__m128i *)(*d - 0x20), fill);
    _mm_storeu_si128((__m128i *)(*d - 0x10), fill);
    q = a + 0x20;
    do {
        _mm_store_si128((__m128i *)(q - 0x20), fill);
        _mm_store_si128((__m128i *)(q - 0x10), fill);
        _mm_store_si128((__m128i *)q, fill);
        _mm_store_si128((__m128i *)(q + 0x10), fill);
        q += 0x40;
    } while (q - 0x20 < e);
}

static void rle_copy(U8 **lit, U8 **d, U32 blocks, U64 len)
{
    U64 al = (U64)(-(S64)*d) & 0xf, off;
    U8 *d2 = *d + al;
    _mm_storeu_si128((__m128i *)*d, _mm_loadu_si128((const __m128i *)*lit));
    _mm_store_si128((__m128i *)d2, _mm_loadu_si128((const __m128i *)(*lit + al)));
    _mm_store_si128((__m128i *)(d2 + 0x10), _mm_loadu_si128((const __m128i *)(*lit + al + 0x10)));
    _mm_store_si128((__m128i *)(d2 + 0x20), _mm_loadu_si128((const __m128i *)(*lit + al + 0x20)));
    for (off = al + 0x30; --blocks != 0; off += 0x40) {
        _mm_store_si128((__m128i *)(*d + off), _mm_loadu_si128((const __m128i *)(*lit + off)));
        _mm_store_si128((__m128i *)(*d + off + 0x10), _mm_loadu_si128((const __m128i *)(*lit + off + 0x10)));
        _mm_store_si128((__m128i *)(*d + off + 0x20), _mm_loadu_si128((const __m128i *)(*lit + off + 0x20)));
        _mm_store_si128((__m128i *)(*d + off + 0x30), _mm_loadu_si128((const __m128i *)(*lit + off + 0x30)));
    }
    *d += len;
    *lit += len;
    _mm_storeu_si128((__m128i *)(*d - 0x10), _mm_loadu_si128((const __m128i *)(*lit - 0x10)));
}

#define RLE_SHORT(c) ((U32)(c)-1 >= 0x2f)

// 180048FC0  newlz_arrays.cpp
S64 FUN_180048fc0(U8 *p, S64 comp, U8 *dst, U64 raw, U8 *scratch, U8 *scratch_end)
{
    U8 *lit, *cmd, *d, *lim, *dend;
    U64 pad = 0, tail = 0;
    __m128i fill;
    U8 tmp_in[0x90];
    U8 tmp_out[0x1a0];
    U8 c;
    if (comp < 2) {
        if (comp == 1) {
            FUN_1800bf190(dst, *p, raw);
            return 1;
        }
        return -1;
    }
    if ((S64)raw < 1) {
        return -1;
    }
    lit = p + 1;
    cmd = p + comp;
    if (*p != 0) {
        U8 *o = scratch;
        U64 n = 0;
        S64 r, rest, room = scratch_end - scratch;
        r = FUN_180048e10(&o, p, cmd, &n, room, 1, scratch, scratch_end);
        if (r < 1) {
            return -1;
        }
        rest = comp - r;
        if (room < rest + (S64)n) {
            return -1;
        }
        FUN_1800bf540(o + n, p + r, (U64)rest);
        lit = o;
        cmd = o + n + rest;
    }
    d = dst;
    lim = dst + (0x126 < raw ? raw - 0x127 : 0);
    dend = dst + raw;
    fill = _mm_setzero_si128();
    if (0x70 < cmd - lit) {
        do {
            if (lim <= d) {
                break;
            }
            c = cmd[-1];
            if (RLE_SHORT(c)) {
                rle_short(c, &lit, &d, fill);
                c = cmd[-2];
                if (!RLE_SHORT(c)) {
                    cmd -= 1;
                    goto other;
                }
                rle_short(c, &lit, &d, fill);
                c = cmd[-3];
                if (!RLE_SHORT(c)) {
                    cmd -= 2;
                    goto other;
                }
                rle_short(c, &lit, &d, fill);
                cmd -= 4;
                c = *cmd;
                if (!RLE_SHORT(c)) {
                    cmd += 1;
                    goto other;
                }
                rle_short(c, &lit, &d, fill);
                continue;
            }
        other:
            if (0xf < c) {
                rle_long(&cmd, &lit, &d, fill);
            }
            else if (c == 1) {
                fill = _mm_set1_epi8((char)*lit);
                cmd--;
                lit++;
            }
            else {
                U32 w;
                cmd -= 2;
                w = *(U16 *)cmd;
                if (8 < c) {
                    U64 run = (U32)((w - 0x8ff) << 7);
                    if (dend - d < (S64)run) {
                        return -1;
                    }
                    rle_fill(&d, run, fill);
                }
                else {
                    U32 n = w - 0x1ff;
                    U64 len = (U32)(n << 6);
                    if (cmd - lit < (S64)len || dend - d < (S64)len) {
                        return -1;
                    }
                    rle_copy(&lit, &d, n, len);
                }
            }
        } while (0x70 < cmd - lit);
    }
    {
        S32 k;
        for (k = 0; k < 0x80; k += 0x10) {
            _mm_store_si128((__m128i *)(tmp_in + k), _mm_setzero_si128());
        }
        _mm_storeu_si128((__m128i *)(tmp_in + 0x72), _mm_setzero_si128());
    }
    lim = dst + (0xcd < raw ? raw - 0xce : 0);
    for (;;) {
        S64 n = cmd - lit;
        if (n < 0x41) {
            if (pad != 0) {
                return -1;
            }
            FUN_1800bf540(tmp_in, lit, (U64)n);
            FUN_1800bf540(tmp_in + 0x82 - n, lit, (U64)n);
            lit = tmp_in;
            cmd = tmp_in + 0x82;
            pad = 0x82 - (U64)n;
        }
        if (lim <= d) {
            if (d == dend) {
                break;
            }
            if (tail != 0) {
                return -1;
            }
            tail = (U64)(dend - d);
            d = tmp_out;
            dend = tmp_out + tail;
            lim = dend;
        }
        c = cmd[-1];
        if (RLE_SHORT(c)) {
            rle_short(c, &lit, &d, fill);
            cmd--;
        }
        else if (0xf < c) {
            rle_long(&cmd, &lit, &d, fill);
        }
        else if (c == 1) {
            fill = _mm_set1_epi8((char)*lit);
            cmd--;
            lit++;
        }
        else {
            U32 w;
            cmd -= 2;
            w = *(U16 *)cmd;
            if (8 < c) {
                U64 run = (U32)((w - 0x8ff) << 7);
                if (dend - d < (S64)run) {
                    return -1;
                }
                rle_fill(&d, run, fill);
            }
            else {
                U32 m = w - 0x1ff;
                U64 len = (U32)(m << 6);
                if (cmd - lit < (S64)len || dend - d < (S64)len) {
                    return -1;
                }
                rle_copy(&lit, &d, m, len);
            }
        }
    }
    if ((U64)(cmd - lit) != pad) {
        return -1;
    }
    if (tail != 0) {
        FUN_1800bf540(dst + raw - tail, tmp_out, tail);
    }
    return comp;
}
