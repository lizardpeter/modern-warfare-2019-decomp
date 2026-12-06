/* rrlzh_lzhlw_shared.cpp (v:\devel\projects\oodle2\core\rrlzh_lzhlw_shared.cpp): block and chunk headers shared by
 * the LZ decoders. Line numbers are those the original passes to its error log. */
#include "oodle.h"

static void oodle_error(int line, const char *msg)
{
    FUN_180092bc0();
    if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
        PTR_OodleCore_Plugin_Printf_Default_1800f43b0(0, "v:\\devel\\projects\\oodle2\\core\\rrlzh_lzhlw_shared.cpp", line, msg);
    }
    FUN_180092bb0();
}

/* The block header at comp, into h[6]: [0] format, [1] decoder type, [2] its sub-type, [3]..[5] flags. Returns the
 * byte after the header, or 0 for an invalid one. The game's blocks are all the two-byte form (low nibble 0xC):
 * 0x8C or 0xCC, then decoder type 6. */
// 1800A3010  rrlzh_lzhlw_shared.cpp
U8 *FUN_1800a3010(U32 *h, const U8 *comp)
{
    U8 b = comp[0];
    U32 v, t, n;
    if ((b & 0xf) == 0xc) {
        v = (b >> 4 & 3) + 4;
        h[0] = v;
        if (4 < v) {
            return 0;
        }
        h[4] = (U32)(b >> 7);
        h[3] = b >> 6 & 1;
        b = comp[1];
        h[2] = 0;
        v = b & 0x7f;
        h[5] = (U32)(b >> 7);
        h[1] = v;
        if (v - 7 < 3) {
            h[1] = 7;
            h[2] = v - 7;
        }
        if (0xc < (S32)h[1]) {
            return 0;
        }
        return (U8 *)comp + 2;
    }
    v = b & 3;
    h[0] = v;
    if (v == 0) {
        U8 kind = b >> 2 & 3;
        h[2] = b >> 4 & 3;
        if (kind == 0) {
            h[1] = 7;
            h[3] = 1;
        }
        else if (kind == 1) {
            h[1] = 7;
            h[3] = 0;
        }
        else {
            if (kind != 2) {
                return 0;
            }
            h[1] = 0;
        }
    }
    else if (v != 1) {
        b = b >> 2;
        t = b;
        n = 1;
        h[2] = 0;
        if (v != 2) {
            v = b;
            if (v < 0x10) {
                h[3] = 1;
                h[5] = 0;
                h[1] = v & 7;
                h[4] = (U32)(7 < v);
            }
            else {
                v = v - 0x10;
                h[3] = 0;
                h[4] = v & 1;
                t = v >> 2;
                h[1] = t;
                h[5] = v >> 1 & 1;
                if (6 < t) {
                    h[2] = t - 7;
                    if (3 < (S32)(t - 7)) {
                        return 0;
                    }
                    h[1] = 7;
                }
            }
            switch (h[1]) {
            case 0: h[1] = 0; return (U8 *)comp + 1;
            case 1: h[1] = 1; return (U8 *)comp + 1;
            case 2: h[1] = 2; return (U8 *)comp + 1;
            case 3: h[1] = 3; return (U8 *)comp + 1;
            case 4: h[1] = 4; return (U8 *)comp + 1;
            case 5: h[1] = 5; return (U8 *)comp + 1;
            case 7:
            case 8:
            case 9:
                h[1] = 7;
                h[2] = 0;
                return (U8 *)comp + 1;
            default:
                oodle_error(0x1da, "OODLE ERROR : invalid V3 decodetype\n");
                return (U8 *)comp + 1;
            }
        }
        if (b < 0xc) {
            h[3] = 1;
            h[4] = 1;
            h[5] = 0;
        }
        else {
            v = b - 0xc;
            h[3] = 0;
            h[4] = v & 1;
            t = v >> 2;
            h[5] = v >> 1 & 1;
        }
        if (t < 4) {
            h[2] = t;
            h[1] = 7;
            return (U8 *)comp + 1;
        }
        if (t == 4) {
            n = 0;
        }
        else if (t != 5) {
            if (t == 6) {
                h[1] = 2;
                return (U8 *)comp + 1;
            }
            if (t != 7) {
                return 0;
            }
            h[1] = 3;
            return (U8 *)comp + 1;
        }
        h[1] = n;
        return (U8 *)comp + 1;
    }
    else {
        v = b >> 2 & 7;
        if (v < 4) {
            h[1] = 7;
            h[2] = v;
        }
        else {
            if (v == 4) {
                v = 0;
            }
            else {
                if (v != 5) {
                    return 0;
                }
                v = 1;
            }
            h[1] = v;
            h[2] = 0;
        }
        h[3] = b >> 5 & 1;
    }
    h[4] = b >> 6 & 1;
    h[5] = (U32)(b >> 7);
    return (U8 *)comp + 1;
}

/* A chunk header (the start of each compressed chunk in a block), into q[8] (0x20 bytes): [0] compressed size
 * (or a special kind), [1] checksum, [2] memset flag, [3] the "whole match" flag; [4..5] a 64-bit count for the
 * special form. Returns the header's length, or -1. */
// 1800A33B0  rrlzh_lzhlw_shared.cpp
S32 FUN_1800a33b0(U8 *p, U8 *end, U32 *q, S32 has_check, U32 raw_len)
{
    U8 *at;
    U32 hi, kind, v;
    if (p + 0x10 <= end) {
        end = p + 0x10;
    }
    FUN_1800b4390(q, 0x20);
    if (end < p + 3) {
        return -1;
    }
    at = p + 3;
    hi = (U32)p[0] << 0x10;
    kind = (U32)(p[0] >> 2);
    v = (hi & 0x3ffff) | (U32)p[1] << 8 | (U32)p[2];
    if (v == 0x3ffff) {
        if ((hi & kind << 0x12) == 0) {
            q[0] = kind;
            q[2] = 1;
            at = FUN_180098720(at, end, (S64 *)(q + 4), (S32)(U8)kind + 0xf, 7);
            if (at != 0 && (*(S64 *)(q + 4) = *(S64 *)(q + 4) + 1, 1 < *(S64 *)(q + 4))) {
                return (S32)(at - p);
            }
            return -1;
        }
        if (kind != 1) {
            if (kind != 2) {
                oodle_error(0x35e, "OODLE ERROR : invalid QH ; unused special value\n");
                return -1;
            }
            q[0] = raw_len;
        }
        else {
            if (p + 4 <= end) {
                U8 c = *at;
                q[0] = 0;
                q[1] = (U32)c;
                return (S32)((p + 4) - p);
            }
            return -1;
        }
    }
    else {
        q[0] = v + 1;
        q[7] = (hi & 0x80000) >> 0x12;
        q[6] = (hi & 0x40000) >> 0x12;
    }
    if (has_check != 0) {
        if (end < p + 6) {
            return -1;
        }
        q[1] = (U32)*at << 0x10;
        q[1] = (U32)p[4] << 8 | (U32)*at << 0x10;
        q[1] = q[1] | (U32)p[5];
        at = p + 6;
    }
    return (S32)(at - p);
}
