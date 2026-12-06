/* The host callbacks (OodleCore_Plugins_*): each wrapper calls the installed callback, or returns its default when
 * none is installed (the game installs none). Their source file is not named by the DLL. */
#include "oodle.h"

/* the error break: called after an OODLE ERROR is logged */
// 180092BB0  plugins
void FUN_180092bb0(void)
{
    if (DAT_1800f5f18 != 0) {
        DAT_1800f5f18();
    }
}

/* called before an OODLE ERROR is logged */
// 180092BC0  plugins
void FUN_180092bc0(void)
{
    if (DAT_1800f5f10 != 0) {
        DAT_1800f5f10();
    }
}

// 1800B46C0  plugins
void FUN_1800b46c0(void)
{
    if (DAT_1800f5f40 != 0) {
        DAT_1800f5f40();
    }
}

// 1800B46D0  plugins
U64 FUN_1800b46d0(void)
{
    if (DAT_1800f5f38 != 0) {
        return DAT_1800f5f38();
    }
    return 0xffffffffffffffffull;
}

/* memset(dst, 0, n) */
// 1800B4390  plugins
void FUN_1800b4390(void *dst, U64 n)
{
    FUN_1800bf190(dst, 0, n);
}

static void cpuid(U32 leaf, U32 out[4])
{
    __asm__ volatile("cpuid" : "=a"(out[0]), "=b"(out[1]), "=c"(out[2]), "=d"(out[3]) : "a"(leaf), "c"(0));
}

/* CPU features, read once into DAT_1800f5f50: 1 done, 2 SSE2, 4 SSSE3, 8 SSE4.1, 0x10 SSE4.2, 0x20 AVX, 0x40 BMI1,
 * 0x80 BMI2, 0x100 AVX2 (the last three only with AVX). */
// 1800B46F0  plugins
void FUN_1800b46f0(void)
{
    U32 basic[4], info[4], ext[4];
    if ((DAT_1800f5f50 & 1) == 0) {
        cpuid(0, basic);
        cpuid(1, info);
        if ((info[3] >> 0x1a & 1) != 0) {
            DAT_1800f5f50 = DAT_1800f5f50 | 2;
        }
        if ((info[2] >> 9 & 1) != 0) {
            DAT_1800f5f50 = DAT_1800f5f50 | 4;
        }
        if ((info[2] >> 0x13 & 1) != 0) {
            DAT_1800f5f50 = DAT_1800f5f50 | 8;
        }
        if ((info[2] >> 0x14 & 1) != 0) {
            DAT_1800f5f50 = DAT_1800f5f50 | 0x10;
        }
        if ((info[2] >> 0x1c & 1) != 0) {
            DAT_1800f5f50 = DAT_1800f5f50 | 0x20;
        }
        if (6 < basic[0]) {
            cpuid(7, ext);
            if ((DAT_1800f5f50 & 0x20) != 0) {
                if ((ext[1] & 8) != 0) {
                    DAT_1800f5f50 = DAT_1800f5f50 | 0x40;
                }
                if ((ext[1] >> 8 & 1) != 0) {
                    DAT_1800f5f50 = DAT_1800f5f50 | 0x80;
                }
                if ((ext[1] & 0x20) != 0) {
                    DAT_1800f5f50 = DAT_1800f5f50 | 0x100;
                }
            }
        }
        DAT_1800f5f50 = DAT_1800f5f50 | 1;
    }
}
