/* oodlelzcompressors.cpp: OodleLZDecoder_DecodeSome, the step OodleLZ_Decompress repeats: read a block header when
 * at a 256 KB block boundary, then one chunk (its header, then stored data, a fill, a whole-block match, or one
 * quantum decoded by the block's decoder). Kept in its own file only for size; its log lines name
 * oodlelzcompressors.cpp. */
#include "oodle.h"

#define LZ_FILE "v:\\devel\\projects\\oodle2\\core\\oodlelzcompressors.cpp"

static void some_error(int line, const char *msg)
{
    FUN_180092bc0();
    if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
        PTR_OodleCore_Plugin_Printf_Default_1800f43b0(0, LZ_FILE, line, msg);
    }
    FUN_180092bb0();
}

/* The decoder object (FUN_1800933c0), as u64 words: [0] position decoded to, [1] total, [2] position of the last
 * block header, [3] position where the current window starts, +0x28 calls without progress, [6..] the block header
 * (u32 x 6: +0x34 decoder type, +0x38 sub-type, +0x3C stored block, +0x40 reset, +0x44 checksums present), +0x4C
 * decoder memory left, [10]/[11] scratch memory and size, [0xC..0xE] Huffman tables, byte [0xF] reset pending,
 * [0x10..0x12] per-codec state. out: [0] raw bytes decoded, [1] compressed bytes used, [2] chunk raw size, [3] chunk
 * compressed size. Returns 0 on corruption. */
// 180094010  oodlelzcompressors.cpp
U64 OodleLZDecoder_DecodeSome(U8 *decoder, S32 *out, U8 *dec_base, S64 pos, S64 dec_size, S64 dec_avail,
                              const U8 *comp, S64 comp_avail, S32 fuzz_safe, S32 check_crc, S32 verbosity,
                              U32 thread_phase)
{
    U64 *d = (U64 *)decoder;
    U32 *h;
    U64 total, p0, inblock;
    S64 window, cap, len, back;
    U32 sliding, dsz, n, chunk, used_hdr;
    S32 dt, ct, r, cp_lo, comp_lo, qend_lo, dst_lo;
    U8 *end, *cp, *cpd, *dst, *qend, *qe;
    U32 q[8];
    U64 used_lo = (U64)pos;
    if (out == 0) {
        return 0;
    }
    FUN_1800b4390(out, 0x10);
    *(S32 *)(d + 5) = *(S32 *)(d + 5) + 1;
    if (999 < *(S32 *)(d + 5)) {
        some_error(0x2b8, "OODLE ERROR : 1000 calls without progress!\n");
        return 0;
    }
    total = d[1];
    window = dec_size - pos;
    sliding = (U32)(dec_size < (S64)total);
    cap = window;
    if (0x40000 < window) {
        cap = 0x40000;
    }
    dsz = (U32)dec_size;
    if (cap < dec_avail) {
        if (window < 0x40001) {
            dec_avail = (S64)(U64)(U32)(dsz - (S32)pos);
        }
        else {
            dec_avail = 0x40000;
        }
    }
    n = (U32)dec_avail;
    p0 = d[0];
    inblock = p0;
    if (total != 0x3fffffffffffffffull) {
        U32 off = (U32)p0 & 0x3ffff;
        inblock = off;
        if ((S64)(0x40000 - inblock) <= (S64)(S32)n) {
            n = 0x40000 - off;
        }
        if ((S64)(total - p0) <= (S64)(S32)n) {
            n = (U32)(total - p0);
        }
    }
    if (n == 0 || comp_avail == 0) {
        return 1;
    }
    end = (U8 *)comp + comp_avail;
    cp = (U8 *)comp;
    if (inblock == 0 && d[2] != p0) {
        U64 compressor;
        S32 size;
        if (comp_avail < 2) {
            return 1;
        }
        d[0xc] = 0;
        d[0xd] = 0;
        d[0xe] = 0;
        d[2] = p0;
        cp = FUN_1800a3010((U32 *)(d + 6), comp);
        if (cp == 0) {
            some_error(0x31a, "OODLE ERROR : LZ corruption : invalid header..\n");
            return 0;
        }
        if (*(S32 *)(d + 8) != 0) {
            *(U8 *)(d + 0xf) = 1;
            d[3] = d[0];
        }
        compressor = FUN_180093d60(*(U32 *)((U8 *)d + 0x34));
        if (fuzz_safe == 1 && ((0x3f10u >> ((U8)compressor & 0x1f)) & 1) == 0) {
            some_error(0x32e, "OODLE ERROR : Requested Fuzz Safety, saw a compressor that can't decode Safe\n");
            return 0;
        }
        size = FUN_1800934c0((S32)(U32)compressor, (S64)(S32)n, 0);
        if (*(S32 *)((U8 *)d + 0x4c) < size) {
            some_error(0x337, "OODLE ERROR : Heterogenous compressor file with insufficient decoder memory size!\n");
            return 0;
        }
        if (2 < verbosity && PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
            OodlePrintf log = PTR_OodleCore_Plugin_Printf_Default_1800f43b0;
            const char *reset = *(S32 *)((U8 *)d + 0x40) != 0 ? "reset" : "";
            const char *copy = *(S32 *)((U8 *)d + 0x3c) != 0 ? "memcpy" : "";
            log(1, LZ_FILE, 0x342, "CHUNK header @ %I64d  , compressor %d=%s %s %s\n", (S64)d[2], (S32)compressor,
                OodleLZ_Compressor_GetName((U32)compressor), reset, copy);
        }
    }
    h = (U32 *)(d + 6);
    dt = (S32)h[1];
    if (d[2] == 0 && h[4] == 0 && (dsz & (dsz - 1)) == 0) {
        sliding = 1;
    }
    else if (sliding == 0) {
        goto decode;
    }
    /* a window smaller than the whole buffer: only some decoders can slide */
    if ((dsz & (dsz - 1)) != 0) {
        some_error(0x36a, "OODLE ERROR : sliding window must be pow2!\n");
        return 0;
    }
    ct = (S32)FUN_180093d60((U32)dt);
    if (ct == -1) {
        some_error(0x371, "OODLE ERROR : invalid decodeType!\n");
        return 0;
    }
    if (ct == 0) {
        if (0x1ffff < dec_size) {
            goto decode;
        }
        some_error(0x379, "OODLE ERROR : you didn't give me enough window!\n");
        return 0;
    }
    if (ct == 4) {
        if (dec_size < 0x10000) {
            some_error(0x381, "OODLE ERROR : you didn't give me enough window!\n");
            return 0;
        }
        if (fuzz_safe != 1) {
            goto decode;
        }
        some_error(0x389, "OODLE ERROR : compressor not compatible with sliding window!\n");
        return 0;
    }
    if ((((U32)ct - 2u) & 0xfffffffau) == 0 && ct != 3) {
        if (0xffff < dec_size) {
            goto decode;
        }
        some_error(0x393, "OODLE ERROR : you didn't give me enough window!\n");
        return 0;
    }
    some_error(0x399, "OODLE ERROR : compressor not compatible with sliding window!\n");
    return 0;

decode:
    dst = dec_base + used_lo;
    cp_lo = (S32)(S64)cp;
    comp_lo = (S32)(S64)comp;
    if (h[3] != 0) {
        /* a stored block */
        S64 nn = (S64)(S32)n;
        out[2] = (S32)n;
        out[3] = (S32)n;
        if (cp + nn <= end) {
            if (2 < verbosity && PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
                PTR_OodleCore_Plugin_Printf_Default_1800f43b0(1, LZ_FILE, 0x3c6, " decoder memcpy %d\n", n);
            }
            if ((thread_phase & 1) != 0) {
                FUN_1800bf540(dst, cp, (U64)nn);
            }
            d[0] = d[0] + (U64)nn;
            *(S32 *)(d + 5) = 0;
            out[0] = (S32)n;
            out[1] = (cp_lo - comp_lo) + (S32)n;
            *(U8 *)(d + 0xf) = 1;
            return 1;
        }
        out[0] = 0;
        out[1] = cp_lo - comp_lo;
        return 1;
    }
    if ((((U32)dt - 6u) & 0xfffffff9u) != 0 || (chunk = n, dt == 8)) {
        chunk = 0x4000;
        if ((S32)n < 0x4000) {
            chunk = n;
        }
    }
    qend = dst + (S32)chunk;
    if ((((U32)dt - 6u) & 0xfffffff9u) == 0 && dt != 8) {
        r = FUN_1800a33b0(cp, end, q, (S32)h[5], chunk);
    }
    else {
        r = FUN_1800a3630(cp, end, q, (S32)h[5], chunk);
    }
    if (r < 1) {
        if (0xf < end - cp) {
            return 0;
        }
        out[0] = 0;
        out[1] = cp_lo - comp_lo;
        return 1;
    }
    out[2] = (S32)chunk;
    cpd = cp + r;
    out[3] = ((S32)(S64)cpd - cp_lo) + (S32)q[0];
    if (2 < verbosity && PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
        PTR_OodleCore_Plugin_Printf_Default_1800f43b0(1, LZ_FILE, 0x43e, "QH : %d , %d , %08X\n", chunk, q[0], q[1]);
    }
    if (chunk < q[0]) {
        some_error(0x44e, "OODLE ERROR : LZ corruption : qh.compLen > qh_rawLen!\n");
        return 0;
    }
    qe = cpd + (S32)q[0];
    if (end < qe) {
        out[0] = 0;
        out[1] = cp_lo - comp_lo;
        return 1;
    }
    if (check_crc != 0 && 0 < (S32)q[0] && *(S32 *)((U8 *)d + 0x44) != 0 &&
        ((U32)FUN_180097a40(cpd, (S64)(S32)q[0]) & 0xffffff) != q[1]) {
        some_error(0x475, "OODLE ERROR : LZ corruption : crc check fail.\n");
        return 0;
    }
    /* Huffman tables before the data (LZH / LZHLW chunks), else none */
    used_lo = used_lo & 0xffffffff00000000ull;
    used_hdr = 0;
    if (q[6] != 0) {
        S32 skip = 0;
        if (dt == 0) {
            if ((S32)FUN_180092f80(d, cpd, end, (S32 *)&used_lo) == 0) {
                some_error(0x485, "OODLE ERROR : LZ corruption : invalid huffmans..\n");
                return 0;
            }
            skip = (S32)(U32)used_lo;
        }
        else if (dt != 7) {
            if (dt == 4 || dt == 5 || dt == 0xb) {
                *(U8 *)(d + 0xf) = 1;
            }
        }
        else {
            if ((S32)FUN_180093240(d, cpd, end, (S32 *)&used_lo) == 0) {
                some_error(0x48e, "OODLE ERROR : LZ corruption : invalid huffmans..\n");
                return 0;
            }
            skip = (S32)(U32)used_lo;
        }
        cpd = cpd + skip;
        used_hdr = (U32)used_lo;
    }
    qend_lo = (S32)(S64)qend;
    dst_lo = (S32)(S64)dst;
    if (q[0] == chunk) {
        /* stored chunk */
        U32 k = (U32)(qend_lo - dst_lo);
        if (k != chunk) {
            some_error(0x4b5, "OODLE ERROR : LZ corruption : memcpy invalid size!\n");
            return 0;
        }
        if ((thread_phase & 1) != 0) {
            FUN_1800bf540(dst, cpd, (U64)(S64)(S32)k);
        }
        d[0] = d[0] + (U64)(S64)(S32)k;
        cpd = cpd + (S32)k;
        if ((S64)d[1] < (S64)d[0]) {
            some_error(0x4ca, "OODLE ERROR : LZ corruption : overrun!\n");
            return 0;
        }
        goto progress;
    }
    if (q[0] == used_hdr) {
        /* nothing but the chunk header: a fill or a match against earlier output */
        len = (S64)(qend_lo - dst_lo);
        if ((S64)d[1] < (S64)((U64)len + d[0])) {
            some_error(0x4e2, "OODLE ERROR : LZ corruption : overrun!\n");
            return 0;
        }
        if (q[2] == 0) {
            if (q[0] != 0) {
                U64 huff = d[0xc];
                if (huff == 0 || *(S32 *)(huff + 0x288) != 1) {
                    some_error(0x523, "OODLE ERROR : LZ corruption : huffman->gotNumSymbols != 1!\n");
                    return 0;
                }
                q[1] = (q[1] & 0xffffff00u) | (U8) * (U32 *)(huff + 0x290);
            }
            if ((thread_phase & 1) != 0) {
                FUN_1800b4380(dst, (U8)q[1], (U64)len);
            }
        }
        else if ((thread_phase & 2) != 0) {
            back = *(S64 *)(q + 4);
            if (back < 2) {
                some_error(0x4f1, "OODLE ERROR : corruption : matchOff > 1\n");
                return 0;
            }
            if ((S64)(d[0] - d[3]) < back) {
                some_error(0x4fd, "OODLE ERROR : LZ corruption : wholematch offset too large!\n");
                return 0;
            }
            if (back < len) {
                FUN_1800a3a20(dst, back, (U64)len);
            }
            else {
                FUN_1800bf540(dst, dst - back, (U64)len);
            }
        }
        d[0] = d[0] + (U64)len;
        goto progress;
    }
    {
        /* one quantum, by the block's decoder */
        S64 wnd = (S64)(d[0] - d[3]);
        U32 phase_flags = thread_phase;
        if (dt == 10) {
            r = FUN_18002f460(dst, qend, cpd, q[0], end, wnd, (U8 *)d[10], d[11], phase_flags);
        }
        else if (dt == 6) {
            r = FUN_1800094f0(dst, qend, cpd, q[0], end, wnd, (U8 *)d[10], d[11], phase_flags);
        }
        else if (dt == 0xc) {
            r = FUN_180016fc0(dst, qend, cpd, q[0], end, wnd, (U8 *)d[10], d[11], phase_flags);
        }
        else if (dt == 2) {
            r = FUN_180074ff0(dst, qend, cpd, end, q, dec_base, dec_size, sliding, dst - wnd);
        }
        else if (dt == 1) {
            r = (S32)FUN_18008c8b0(dst, qend, cpd, end, q, dec_base, dec_size, sliding);
        }
        else if (dt == 0) {
            U64 huff = d[0xc];
            if (huff == 0) {
                some_error(0x576, "OODLE ERROR : LZ corruption : LZHLW no Huff before data\n");
                return 0;
            }
            if (end - qe < 0x10 && (S64)(((U64)end + 0xfff) & 0xfffffffffffff000ull) - (S64)qe < 0x10) {
                r = FUN_1800b1d60(dst, qend, cpd, end, dec_base, dec_size, huff, d[0xd], d[0xe]);
            }
            else {
                r = FUN_1800b2f80(dst, qend, cpd, end, dec_base, dec_size, huff, d[0xd], d[0xe]);
            }
        }
        else if (dt == 7) {
            U64 huff = d[0xc];
            if (huff == 0) {
                some_error(0x58e, "OODLE ERROR : LZ corruption : LZH no Huff before data\n");
                return 0;
            }
            if (end - qe < 0x10 && (S64)(((U64)end + 0xfff) & 0xfffffffffffff000ull) - (S64)qe < 0x10) {
                r = FUN_1800a9ab0(dst, qend, cpd, end, dec_base, dec_size, (S64)(S32)d[7], huff);
            }
            else {
                r = FUN_1800a9b80(dst, qend, cpd, end, dec_base, dec_size, (S64)(S32)d[7], huff);
            }
        }
        else if (dt == 4) {
            if (*(U8 *)(d + 0xf) != 0) {
                U64 st = ((U64)d + 0xa7) & 0xfffffffffffffff0ull;
                d[0x10] = st;
                FUN_18006d020(st);
                *(U8 *)(d + 0xf) = 0;
            }
            if (d[0x10] == 0) {
                some_error(0x5ab, "OODLE ERROR : LZ corruption : no LZA reset before data\n");
                return 0;
            }
            if (end - qe < 0x10 && (S64)(((U64)end + 0xfff) & 0xfffffffffffff000ull) - (S64)qe < 0x10) {
                r = FUN_1800663a0(dst, qend, cpd, end, dec_base, dec_size, d[0x10], 0, wnd, sliding);
            }
            else {
                r = FUN_180069b50(dst, qend, cpd, end, dec_base, dec_size, d[0x10], 0, wnd, sliding);
            }
        }
        else if (dt == 5) {
            if (*(U8 *)(d + 0xf) != 0) {
                U64 st = ((U64)d + 0xa7) & 0xfffffffffffffff0ull;
                d[0x11] = st;
                FUN_180084a80(st);
                *(U8 *)(d + 0xf) = 0;
            }
            if (d[0x11] == 0) {
                some_error(0x5ca, "OODLE ERROR : LZ corruption : no LZNA reset before data\n");
                return 0;
            }
            r = FUN_180080b50(dst, qend, cpd, cpd + (S32)q[0], dec_base, dec_size, d[0x11], 0, wnd, sliding);
        }
        else if (dt == 0xb) {
            if (*(U8 *)(d + 0xf) != 0) {
                if (d[0x12] == 0) {
                    d[0x12] = ((U64)d + 0xa7) & 0xfffffffffffffff0ull;
                }
                *(U8 *)(d + 0xf) = 0;
                FUN_1800917a0(d[0x12]);
            }
            if (d[0x12] == 0) {
                some_error(0x5ea, "OODLE ERROR : LZ corruption : no BitKnit reset before data\n");
                return 0;
            }
            r = (S32)FUN_180091660(d[0x12], dst, qend, cpd, q[0], end, wnd);
        }
        else if (dt == 3) {
            r = FUN_180077c60(dst, qend, cpd, end);
        }
        else {
            some_error(0x5f8, "OODLE ERROR : LZ corruption : DecodeOneQ invalid decodeType!\n");
            return 0;
        }
        if (r < 0) {
            some_error(0x5fe, "OODLE ERROR : LZ corruption : DecodeOneQuantum fail!\n");
            return 0;
        }
        d[0] = d[0] + (U64)(S64)(qend_lo - dst_lo);
        if ((S64)d[1] < (S64)d[0]) {
            some_error(0x60c, "OODLE ERROR : LZ corruption : overrun!\n");
            return 0;
        }
        if ((U32)used_lo + (U32)r != q[0]) {
            some_error(0x613, "OODLE ERROR : LZ corruption : not complen!\n");
            return 0;
        }
        *(S32 *)(d + 5) = 0;
        out[0] = qend_lo - dst_lo;
        out[1] = ((S32)(S64)cpd - comp_lo) + r;
        return 1;
    }

progress:
    *(S32 *)(d + 5) = 0;
    out[0] = (S32)chunk;
    out[1] = (S32)(S64)cpd - comp_lo;
    return 1;
}
