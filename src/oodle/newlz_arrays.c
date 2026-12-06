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
