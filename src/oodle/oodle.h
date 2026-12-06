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

#endif
