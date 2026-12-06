/* Shared declarations for the reconstructed Oodle 2.7 decompressor (oo2core_7_win64.dll as shipped with Modern
 * Warfare 2019). Built for the MSVC x64 ABI (tools/recon/build_oodle.py). Functions not reconstructed yet are
 * declared here by their address name (FUN_<va>) and reach the original through the hybrid link; globals are the
 * original's, as DAT_<va> / PTR_<name>_<va>. */
#ifndef OODLE_H
#define OODLE_H

typedef signed char S8;
typedef unsigned char U8;
typedef short S16;
typedef unsigned short U16;
typedef int S32;
typedef unsigned int U32;
typedef long long S64;
typedef unsigned long long U64;
typedef U64 __attribute__((aligned(1))) U64u;   /* an unaligned 8-byte load or store */

/* oodlelzcompressors.cpp: OODLE ERROR reporting (log callback, then the break callback) */
typedef void (*OodlePrintf)(int verbosity, const char *file, int line, const char *fmt, ...);
extern OodlePrintf PTR_OodleCore_Plugin_Printf_Default_1800f43b0;
void FUN_180092bc0(void);
void FUN_180092bb0(void);

/* rrlzh_lzhlw_shared.cpp: the block header parser */
U8 *FUN_1800a3010(U32 *header, const U8 *comp);

/* plugins: callbacks the host can install (all null in the game's use, so these return their defaults) */
typedef U64 (*OodleCallback)(void);
extern OodleCallback DAT_1800f5f10, DAT_1800f5f18, DAT_1800f5f38, DAT_1800f5f40;
typedef void *(*OodleMallocAligned)(S64 bytes, S32 alignment);
extern OodleMallocAligned PTR_OodleCore_Plugin_MallocAligned_Default_1800f4398;
extern U32 DAT_1800f5f50;            /* CPU feature bits, set once */

void FUN_1800bf190(void *dst, int value, U64 n);   /* memset (C runtime) */
void FUN_1800b4390(void *dst, U64 n);
void FUN_1800b46f0(void);
U64 FUN_1800b46d0(void);
void FUN_1800b46c0(void);
S32 FUN_18009b650(S32 a, S32 b);
U64 FUN_18006d030(void);
U64 FUN_180084a90(void);
U64 FUN_180091830(void);
void FUN_180097130(S64 bytes);
U8 *FUN_180098720(U8 *p, U8 *end, S64 *out, S32 a, S32 b);

typedef void (*OodleFree)(void *p);
extern OodleFree PTR_OodleCore_Plugin_Free_Default_1800f43a0;
extern S32 DAT_1800f4390;            /* largest decoder memory taken from the stack */
S32 FUN_180002cc0(void);             /* is a debugger attached */
U8 *FUN_1800933c0(U64 unused, S64 raw_len, S64 memory, S64 memory_size, S32 size, S32 base_size);
S32 FUN_1800934c0(S32 compressor, S64 raw_len, S32 *base_size);
U64 FUN_180093d60(U32 decoder_type);
U32 FUN_180093e60(const U8 *comp, U32 *flag);
typedef S32 (*OodleDecompressCallback)(void *user, const U8 *raw, S64 raw_len, const U8 *comp, S64 comp_size,
                                       S64 done, S64 comp_used);
U64 OodleLZDecoder_DecodeSome(U8 *decoder, S32 *out, U8 *dec_base, S64 pos, S64 dec_size, S64 dec_avail,
                              const U8 *comp, S64 comp_avail, S32 fuzz_safe, S32 check_crc, S32 verbosity,
                              U32 thread_phase);

/* DecodeSome's callees (reached through the hybrid link until reconstructed) */
U8 *FUN_1800a3010(U32 *header, const U8 *comp);
S32 FUN_1800a33b0(U8 *p, U8 *end, U32 *q, S32 has_check, U32 raw_len);
S32 FUN_1800a3630(U8 *p, U8 *end, U32 *q, S32 has_check, U32 raw_len);
U64 FUN_180097a40(const U8 *p, S64 n);                       /* checksum */
void FUN_1800bf540(void *dst, const void *src, U64 n);       /* memcpy (C runtime) */
void FUN_1800b4380(void *dst, int value, U64 n);             /* memset thunk */
void FUN_1800a3a20(U8 *dst, S64 offset, U64 n);              /* overlapping match copy */
const char *OodleLZ_Compressor_GetName(U32 compressor);
U64 FUN_180092f80(U64 *dec, U8 *p, U8 *end, S32 *used);
U64 FUN_180093240(U64 *dec, U8 *p, U8 *end, S32 *used);
S32 FUN_18002f460(U8 *dst, U8 *dst_end, U8 *comp, U32 comp_len, U8 *comp_end, S64 window, U8 *scratch, U64 scratch_size, U32 phase);
S32 FUN_1800094f0(U8 *dst, U8 *dst_end, U8 *comp, S32 comp_len, U8 *comp_end, S64 window, U8 *scratch, U64 scratch_size, U32 phase);
S32 FUN_180016fc0(U8 *dst, U8 *dst_end, U8 *comp, U32 comp_len, U8 *comp_end, S64 window, U8 *scratch, U64 scratch_size, U32 phase);
S32 FUN_180074ff0(U8 *dst, U8 *dst_end, U8 *comp, U8 *comp_end, U32 *q, U8 *dec_base, S64 dec_size, U32 sliding, U8 *window_start);
S64 FUN_18008c8b0(U8 *dst, U8 *dst_end, U8 *comp, U8 *comp_end, U32 *q, U8 *dec_base, S64 dec_size, U32 sliding);
S32 FUN_1800b1d60(U8 *dst, U8 *dst_end, U8 *comp, U8 *comp_end, U8 *dec_base, S64 dec_size, U64 h0, U64 h1, U64 h2);
S32 FUN_1800b2f80(U8 *dst, U8 *dst_end, U8 *comp, U8 *comp_end, U8 *dec_base, S64 dec_size, U64 h0, U64 h1, U64 h2);
S32 FUN_1800a9ab0(U8 *dst, U8 *dst_end, U8 *comp, U8 *comp_end, U8 *dec_base, S64 dec_size, S64 sub, U64 h0);
S32 FUN_1800a9b80(U8 *dst, U8 *dst_end, U8 *comp, U8 *comp_end, U8 *dec_base, S64 dec_size, S64 sub, U64 h0);
void FUN_18006d020(U64 state);
void FUN_180084a80(U64 state);
S32 FUN_1800663a0(U8 *dst, U8 *dst_end, U8 *comp, U8 *comp_end, U8 *dec_base, S64 dec_size, U64 state, S32 zero, S64 window, U32 sliding);
S32 FUN_180069b50(U8 *dst, U8 *dst_end, U8 *comp, U8 *comp_end, U8 *dec_base, S64 dec_size, U64 state, S32 zero, S64 window, U32 sliding);
S32 FUN_180080b50(U8 *dst, U8 *dst_end, U8 *comp, U8 *comp_end, U8 *dec_base, S64 dec_size, U64 state, S32 zero, S64 window, U32 sliding);
void FUN_1800917a0(U64 state);
U64 FUN_180091660(U64 state, U8 *dst, U8 *dst_end, U8 *comp, U32 comp_len, U8 *comp_end, S64 window);
S32 FUN_180077c60(U8 *dst, U8 *dst_end, U8 *comp, U8 *comp_end);

/* newlz.cpp (Kraken) */
S64 FUN_180093c30(S32 compressor, S64 raw_len);
U8 *FUN_180043f40(U8 *comp, U8 *comp_end, U64 *raw_len, S64 max_len);
S64 FUN_180048e10(U8 **out, U8 *comp, U8 *comp_end, U64 *raw_len, S64 max_len, char force_copy, U8 *scratch,
                  U8 *scratch_end);
S64 FUN_18000a840(S32 mode, U8 *comp, U8 *comp_end, U8 *dst, S64 len, S64 window, U8 *scratch, U8 *scratch_end,
                  U8 *parsed);
S64 FUN_18000ad50(S32 mode, U8 *dst, S64 len, S64 window, U8 *parsed);
S32 FUN_180002cc0(void);                                     /* assertion report: nonzero means break */
U8 FUN_18000ae00(U8 *parsed, U8 *dst, U8 *dst_start, U8 *dst_end, U8 *window_start);
U8 FUN_18000b500(U8 *parsed, U8 *dst, U8 *dst_start, U8 *dst_end, U8 *window_start);
extern const char *DAT_1800f4000[];                          /* names of the literal modes: sub, raw, lamsub */
void FUN_18003c5f0(const char *fmt, ...);                    /* a log call compiled out: does nothing */
S32 FUN_1800550a0(U8 *p, U8 *end, U8 *offs8, U8 *offs8_low, S64 noffs, U32 scaling, U8 *lens8, S64 nlens,
                  U32 *offs32, U32 *lens32, S64 end_pos, U8 flags, U32 excess);

/* newlz_offsets.cpp */
typedef struct {
    U8 *offs8, *offs8_end; /* the offsets' byte array */
    U32 *offs32;           /* their decoded values */
    U8 *f, *b;             /* the forward and backward bit streams between which the extra bits sit */
    U32 fbit, bbit;        /* bits already used of f[0] and b[-1] */
} OffsetsIn;
extern U32 DAT_1800d2560[32];                                /* (1 << n) - 1 */
U8 FUN_180055dd0(OffsetsIn *in);
U8 FUN_180055950(OffsetsIn *in);
U8 FUN_1800564e0(OffsetsIn *in);
U8 FUN_180057bb0(OffsetsIn *in);
U8 FUN_1800560b0(OffsetsIn *in);
U8 FUN_180058090(OffsetsIn *in);
void FUN_1800430f0(U32 *offs32, S64 n, U32 scaling, U8 *low);
S64 FUN_180054b60(U64 *fwd, U64 *bwd, U32 *out, U32 *out_end, S64 count);

/* newlz_arrays.cpp: byte arrays (raw, or one of the entropy coders) */
S64 FUN_180043d40(U32 type, U8 **out, U8 *p, U8 *end, U64 *len, S64 max_len, U8 *scratch, U8 *scratch_end);
S64 FUN_180046510(U8 *p, S64 comp, U8 *dst, U64 raw, U8 type4);
S64 FUN_180048330(U8 *p, S64 comp, U8 *dst, S64 raw, U8 *scratch, U8 *scratch_end);
S64 FUN_180048fc0(U8 *p, S64 comp, U8 *dst, U64 raw, U8 *scratch, U8 *scratch_end);
S64 FUN_18004c700(U8 *p, S64 comp, U8 *dst, S64 raw, U8 *scratch, U8 *scratch_end);
S64 FUN_18004c8c0(U8 *p, U8 *end, U8 *dst, U8 *dst_end, U8 **parts, U64 *len, S64 count, U64 *x, U8 copy,
                  U8 *scratch, U8 *scratch_end);

/* newlz_arrays_huff.cpp: Huffman arrays, decoded from three streams (type 2) or two groups of three (type 4) */
typedef struct {
    U8 *dst, *dst2;          /* where each group's output starts */
    U8 *end, *end2;          /* and ends */
    U8 *f1_end, *f1_end2;    /* where each group's first stream ends (its third starts) */
    U8 *f1, *b, *f3;         /* the streams: forward, backward from the group's end, forward */
    U8 *f1b, *bb, *f3b;      /* the second group's */
    U32 bits[6], cnt[6];     /* bits held and their count, per stream */
    U16 table[0x800];        /* 11-bit lookup: low byte code length, high byte symbol */
} HuffState;
U64 FUN_180046da0(U8 *p, U8 *end);
typedef struct {
    U8 *p, *end;
    U32 bit;                 /* bits of *p already used */
} ByteReader;
S64 FUN_18004a6a0(U8 *out, S64 n, ByteReader *r);
S64 FUN_18004a380(U8 *out, S64 n, U32 mode, ByteReader *r);
S32 FUN_18004a040(U16 *runs, S32 n, S32 extra, U8 *lens, U64 *rd);
U8 FUN_18004ac90(U16 *out, ByteReader *r, U8 *lens, U32 pairs);
S32 FUN_180045930(U64 *rd, U8 *syms, U32 *counts);
S32 FUN_180045d20(U64 *rd, U8 *syms, U32 *counts);
U8 FUN_180045780(U32 *first, U32 *next, U8 *tab, U8 *syms);
void FUN_180044c90(U16 *table, U8 *tab);
U8 FUN_180001000(HuffState *s);
U8 FUN_180001290(HuffState *s);
U8 FUN_180001540(HuffState *s);
U8 FUN_180001a80(HuffState *s);
U8 FUN_1800469b0(HuffState *s, U16 *table, U8 type4);

/* newlz_arrays_tans.cpp / newlz_tans.cpp: tANS arrays (type 1) */
typedef struct {
    U32 size, bits;          /* 1 << bits table entries */
    U8 *entries;             /* 8 bytes each, 16-aligned */
} TansTable;
typedef struct {
    U8 *entries;             /* the decode table */
    U8 *dst;
    U8 *dst_end5;            /* the output end - 5 */
    U8 *f, *b;               /* the forward and backward streams */
    U32 fbits, bbits;        /* their buffered bits (beyond the bit position) */
    U32 fbit, bbit;          /* bits used of the current byte */
    U32 state[5];            /* the five interleaved states: forward, backward, forward, backward, forward */
} TansState;
U8 FUN_180052550(U64 *rd, U32 bits, S32 *counts);
U64 FUN_180051b30(U8 bits);
TansTable *FUN_180051af0(TansTable *t, S64 size, S32 bits);
void FUN_1800517a0(TansTable *t, S32 *counts);
U8 FUN_180002420(TansState *s);
U8 FUN_180002680(TansState *s);
U8 FUN_180048870(TansState *s);

#endif
