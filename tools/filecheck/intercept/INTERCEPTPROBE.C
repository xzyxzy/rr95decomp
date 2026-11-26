// Paired probe for the geometry helper @ 0x00422c70 in the anniversary image.
// No game entry point or I/O routine is called. Zero-slope conversion differences
// are reported separately, not hidden by changing the reconstructed function.
#include "../../../tests/RETAIL.H"
#include <float.h>
#include <limits.h>

int __fastcall FUN_00422c70(int nX1, int nY1, int nX2, int nY2);
typedef int (__fastcall *InterceptFunction)(int, int, int, int);
static InterceptFunction g_pfnReference;
static DWORD g_dwSeed = 0x19960923;
static int g_nCases, g_nMismatches, g_nZeroSlope, g_nZeroMismatches;

static DWORD Next(void)
{
    g_dwSeed = g_dwSeed * 1664525 + 1013904223;
    return g_dwSeed;
}

static void Check(int nX1, int nY1, int nX2, int nY2)
{
    int nReference, nRebuilt;
    int bZero = nX1 != nX2 && (nY2 - nY1) / (nX2 - nX1) == 0;

    nReference = g_pfnReference(nX1, nY1, nX2, nY2);
    nRebuilt = FUN_00422c70(nX1, nY1, nX2, nY2);
    ++g_nCases;
    g_nZeroSlope += bZero;
    if (nReference != nRebuilt) {
        ++g_nMismatches;
        g_nZeroMismatches += bZero;
        if (g_nMismatches <= 8) {
            printf("DIFF %d,%d,%d,%d: secondary=%d VC4=%d\n",
                   nX1, nY1, nX2, nY2, nReference, nRebuilt);
        }
    }
}

int main(int argc, char **argv)
{
    BYTE *pImage;
    int nX, nY, nDx, nDy, i;

    if (argc != 2) Fail("Expected anniversary image path");
    pImage = MapTestImage(argv[1], 0);
    g_pfnReference = (InterceptFunction)(pImage + 0x22c70);
    printf("control-word=%x\n", _controlfp(0, 0));
    for (nX = -12; nX <= 12; ++nX) {
        for (nY = -12; nY <= 12; ++nY) {
            for (nDx = -8; nDx <= 8; ++nDx) {
                for (nDy = -8; nDy <= 8; ++nDy) Check(nX, nY, nX + nDx, nY + nDy);
            }
        }
    }
    for (i = 0; i < 200000; ++i) {
        nX = (int)(Next() % 2000001) - 1000000;
        nY = (int)(Next() % 2000001) - 1000000;
        nDx = (int)(Next() % 1001) - 500;
        nDy = (int)(Next() % 20001) - 10000;
        Check(nX, nY, nX + nDx, nY + nDy);
    }
    Check(INT_MAX, INT_MIN, INT_MAX, INT_MAX);
    Check(INT_MIN, INT_MAX, INT_MIN, INT_MIN);
    printf("cases=%d mismatches=%d zero-slope=%d zero-mismatches=%d\n",
           g_nCases, g_nMismatches, g_nZeroSlope, g_nZeroMismatches);
    printf("defined-cases=%d defined-mismatches=%d\n",
           g_nCases - g_nZeroSlope, g_nMismatches - g_nZeroMismatches);
    VirtualFree(pImage, 0, MEM_RELEASE);
    // The bounded cases avoid integer overflow and out-of-range finite casts.
    // Zero slopes produce Inf/NaN, outside C's defined float-to-int conversion.
    return g_nMismatches != g_nZeroMismatches ? 1 : 0;
}
