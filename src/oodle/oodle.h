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

/* oodlelzcompressors.cpp: OODLE ERROR reporting (log callback, then the break callback) */
typedef void (*OodlePrintf)(int verbosity, const char *file, int line, const char *fmt, ...);
extern OodlePrintf PTR_OodleCore_Plugin_Printf_Default_1800f43b0;
void FUN_180092bc0(void);
void FUN_180092bb0(void);

/* the LZ block header parser (oodlelzcompressors.cpp) */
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

#endif
