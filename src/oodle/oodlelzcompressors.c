/* oodlelzcompressors.cpp (v:\devel\projects\oodle2\core\oodlelzcompressors.cpp): the OodleLZ_* entry points and
 * the compressor tables. Line numbers are those the original passes to its error log. */
#include "oodle.h"

/* The compressor of an LZ block header's decoder type (the "decoder type" byte of the block header, measured as
 * 6 for every block in the game's zones and packs): 0->1, 1->2, 2->4, ..., 10->9, 11->10, 12->13; anything else -1. */
// 180093D60  oodlelzcompressors.cpp
U64 FUN_180093d60(U32 decoder_type)
{
    switch (decoder_type) {
    case 0: return 1;
    case 1: return 2;
    case 2: return 4;
    case 3: return 5;
    case 4: return 6;
    case 5: return 7;
    case 6: return 8;
    case 7: return 0;
    case 10: return 9;
    case 11: return 10;
    case 12: return 13;
    default: return 0xffffffff;
    }
}

/* Decoder memory a compressor needs beyond its base size, for compressors that decode thread-phased
 * (bits of 0x3B00); 9 and 11 need 2 bytes per raw byte, the others 3; capped at 0x6C000. */
// 180093C30  oodlelzcompressors.cpp
S64 FUN_180093c30(S32 compressor, S64 raw_len)
{
    S64 need = raw_len * 2 + 0x20;
    S64 total;
    if ((((U32)compressor - 9u) & 0xfffffffdu) != 0) {
        need = need + raw_len;
    }
    total = 0x6c000;
    if (need + 0xd000 < 0x6c000) {
        total = need + 0xd000;
    }
    return total;
}

/* Decoder memory a compressor needs at its base (0xA8 for the thread-phased ones in 0x3B00, Kraken included). */
// 180093570  oodlelzcompressors.cpp
S32 FUN_180093570(S32 compressor)
{
    if (((0x3b00u >> ((U8)compressor & 0x1f)) & 1) == 0 && ((0xfffff7cbu >> ((U8)compressor & 0x1f)) & 1) != 0) {
        if (compressor == 0) {
            return FUN_18009b650(0x2c9, 10) + 0xa8;
        }
        if (compressor == 1) {
            S32 a = FUN_18009b650(0x244, 10);
            S32 b = FUN_18009b650(0xa0, 10);
            S32 c = FUN_18009b650(0x80, 10);
            return c + 0xa8 + a + b;
        }
        if (compressor == 6) {
            return (S32)FUN_18006d030() + 0xa8;
        }
        if (compressor == 7) {
            return (S32)FUN_180084a90() + 0xa8;
        }
        if (compressor == 10) {
            return (S32)FUN_180091830() + 0xa8;
        }
    }
    return 0xa8;
}

/* A decoder object, 0x98 bytes at 16-byte alignment, in the caller's memory or (memory == 0) allocated. */
// 1800933C0  oodlelzcompressors.cpp
U8 *FUN_1800933c0(U64 unused, S64 raw_len, S64 memory, S64 memory_size, S32 size, S32 base_size)
{
    U8 *d;
    S64 avail;
    FUN_1800b46f0();
    if (memory == 0) {
        avail = (S64)size;
        d = (U8 *)PTR_OodleCore_Plugin_MallocAligned_Default_1800f4398(avail, 0x10);
        if (d == 0) {
            FUN_180097130(avail);
        }
        FUN_1800b4390(d, 0x98);
        *(U32 *)(d + 0x2c) = 1;
    }
    else {
        avail = memory_size - 0x10;
        if (avail < size) {
            return 0;
        }
        d = (U8 *)((memory + 0xfu) & 0xfffffffffffffff0ull);
        FUN_1800b4390(d, 0x98);
    }
    if (raw_len < 0) {
        raw_len = 0x3fffffffffffffffll;
    }
    *(U64 *)(d + 0x00) = 0;
    *(U64 *)(d + 0x18) = 0;
    *(U32 *)(d + 0x28) = 0;
    *(S32 *)(d + 0x4c) = (S32)avail;
    *(S64 *)(d + 0x08) = raw_len;
    *(U64 *)(d + 0x20) = 0xabadf00dc0cac01aull;
    *(U64 *)(d + 0x10) = 0xffffffffffffffffull;
    *(S32 *)(d + 0x48) = base_size;
    *(U8 **)(d + 0x50) = d + 0x98;
    *(S64 *)(d + 0x58) = avail - base_size;
    return d;
}

// 1800934C0  oodlelzcompressors.cpp
S32 FUN_1800934c0(S32 compressor, S64 raw_len, S32 *base_size)
{
    int unknown = 0;
    S32 size;
    if (compressor == -1 || 0xd < compressor) {
        unknown = 1;
        compressor = 6;
    }
    size = FUN_180093570(compressor);
    if (base_size != 0) {
        *base_size = size;
    }
    if (unknown || ((0x3b00u >> ((U8)compressor & 0x1f)) & 1) != 0) {
        S64 extra;
        if (raw_len < 1) {
            extra = 0x6c000;
        }
        else {
            S64 need = raw_len * 2 + 0x20;
            if ((((U32)compressor - 9u) & 0xfffffffdu) != 0) {
                need = need + raw_len;
            }
            extra = 0x6c000;
            if (need + 0xd000 < 0x6c000) {
                extra = need + 0xd000;
            }
        }
        size = (S32)extra + size;
    }
    return size;
}

/* The compressor named by a compressed block's header (FUN_1800a3010 fills a 6 x u32 header: [0] format, [1] decoder
 * type, [2] its sub-type, [3] bit 6 of the first byte, [4] bit 7, [5] bit 7 of the second); writes [4] to *flag. */
// 180093E60  oodlelzcompressors.cpp:1778
U32 FUN_180093e60(const U8 *comp, U32 *flag)
{
    U32 header[6];
    if (FUN_1800a3010(header, comp) == 0) {
        FUN_180092bc0();
        if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
            PTR_OodleCore_Plugin_Printf_Default_1800f43b0(0, "v:\\devel\\projects\\oodle2\\core\\oodlelzcompressors.cpp", 0x6f2,
                                                          "OODLE ERROR : LZ corruption : invalid header..\n");
        }
        FUN_180092bb0();
        return 0xffffffff;
    }
    if (flag != 0) {
        *flag = header[4];
    }
    return header[1];
}

static void lz_error(int line, const char *msg)
{
    FUN_180092bc0();
    if (PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
        PTR_OodleCore_Plugin_Printf_Default_1800f43b0(0, "v:\\devel\\projects\\oodle2\\core\\oodlelzcompressors.cpp", line, msg);
    }
    FUN_180092bb0();
}

/* Decompress a whole buffer: the decoder object (in decoder memory, on the stack when none is given and it is small
 * enough, else allocated), then OodleLZDecoder_DecodeSome over the compressed data until raw_len bytes are out.
 * Returns the bytes decoded, or 0. The game calls it with fuzz_safe 1, check_crc 0, verbosity 0, its own decoder
 * memory (0x6C0B8 bytes) and thread phase 3 (142DEF43B). */
// 180095A90  oodlelzcompressors.cpp:1592
S64 OodleLZ_Decompress(const U8 *comp, S64 comp_size, U8 *raw, S64 raw_len, S32 fuzz_safe, S32 check_crc,
                       S32 verbosity, U8 *dec_base, S64 dec_size, OodleDecompressCallback callback, void *user,
                       S64 decoder_memory, S64 decoder_memory_size, S32 thread_phase)
{
    U64 backup = 0;
    S64 used = 0;
    S64 done;
    S64 end;
    U32 compressor;
    S32 size, base_size;
    U8 *dec;
    S32 some[4];
    FUN_1800b46d0();
    if (raw == 0) {
        lz_error(0x638, "OODLE ERROR : bad parameter : decodeTo != 0\n");
        goto fail;
    }
    if (comp == 0) {
        lz_error(0x639, "OODLE ERROR : bad parameter : compBuf != 0\n");
        goto fail;
    }
    if (dec_base == 0) {
        dec_base = raw;
    }
    else {
        backup = (U64)(raw - dec_base);
        if ((backup & 0x3ffff) != 0) {
            lz_error(0x650, "OODLE ERROR : dictionary backup distance must be a multiple of OODLELZ_BLOCK_LEN\n");
            goto fail;
        }
    }
    if (dec_size < 1) {
        dec_size = raw_len + (S64)backup;
    }
    if (comp_size < 2) {
        goto fail;
    }
    compressor = (U32)FUN_180093d60(FUN_180093e60(comp, 0));
    if (fuzz_safe == 1 && ((0x3f10u >> ((U8)compressor & 0x1f)) & 1) == 0) {
        lz_error(0x669, "OODLE ERROR : Requested Fuzz Safety, saw a compressor that can't decode Safe\n");
        goto fail;
    }
    if (thread_phase != 3) {
        if (thread_phase == 0) {
            thread_phase = 3;
        }
        else {
            if (1 < (U32)thread_phase - 1u && FUN_180002cc0() != 0) {
                __debugbreak();
            }
            if (((0x3b00u >> ((U8)compressor & 0x1f)) & 1) == 0) {
                lz_error(0x67c, "OODLE ERROR : asked for threaded decode but !OodleLZ_Compressor_CanDecodeThreadPhased\n");
                goto fail;
            }
            if (decoder_memory == 0 || decoder_memory_size <= 0xd7fff) {
                lz_error(0x682, "OODLE ERROR : asked for threaded decode but decoderMemory < OodleLZ_ThreadPhased_BlockDecoderMemorySizeNeeded\n");
                goto fail;
            }
        }
    }
    size = FUN_1800934c0((S32)compressor, raw_len + (S64)backup, &base_size);
    if (decoder_memory == 0) {
        if (size < DAT_1800f4390) {
            decoder_memory_size = (S64)(size + 0x10);
            decoder_memory = (S64)__builtin_alloca((U64)decoder_memory_size);
        }
    }
    else if (decoder_memory_size < (S64)(size + 0x10)) {
        lz_error(0x699, "OODLE ERROR : decoder memory given, but too small!\n");
        goto fail;
    }
    end = raw_len + (S64)backup;
    dec = FUN_1800933c0(compressor, end, decoder_memory, decoder_memory_size, size, base_size);
    *(U64 *)dec = backup;
    done = (S64)backup;
    if (0 < (S64)backup) {
        *(U64 *)(dec + 0x18) = 0;
    }
    for (;;) {
        for (;;) {
            if (end <= done) {
                goto finished;
            }
            if (comp_size <= used) {
                lz_error(0x6ae, "OODLE ERROR : LZ corruption : not enough comp buf\n");
                goto finished;
            }
            if (2 < verbosity && PTR_OodleCore_Plugin_Printf_Default_1800f43b0 != 0) {
                PTR_OodleCore_Plugin_Printf_Default_1800f43b0(1, "v:\\devel\\projects\\oodle2\\core\\oodlelzcompressors.cpp", 0x6b4,
                                                              "Decompress (%d -> %d)\n", (S32)used, (S32)done);
            }
            if ((S32)OodleLZDecoder_DecodeSome(dec, some, dec_base, done, dec_size, dec_size - done, comp + used,
                                               comp_size - used, fuzz_safe, check_crc, verbosity,
                                               (U32)thread_phase) == 0) {
                goto finished;
            }
            if (some[0] == 0) {
                lz_error(0x6c7, "OODLE ERROR : LZ corruption : DecodeSome wanted more\n");
                goto finished;
            }
            done = done + some[0];
            used = used + some[1];
            if (callback != 0) {
                break;
            }
        }
        if (callback(user, raw, raw_len, comp, comp_size, done - (S64)backup, used) == 1) {
            break;
        }
    }
finished:
    if (*(S32 *)(dec + 0x2c) != 0) {
        PTR_OodleCore_Plugin_Free_Default_1800f43a0(dec);
    }
    if (done == end) {
        FUN_1800b46c0();
        return done;
    }
    lz_error(0x6e0, "OODLE ERROR : LZ corruption : bad decode len\n");
fail:
    FUN_1800b46c0();
    return 0;
}
