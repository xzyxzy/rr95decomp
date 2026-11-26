#include "RETAIL.H"
#include "../src/RENDERDD.H"

void __fastcall InitializePixelFormatTable(DDPIXELFORMAT *);
extern BYTE g_bPixelFormatTableReady;
extern WORD g_awRgb555ToPixel[32768];
IDirectDrawSurface *g_pMenuFrontSurface;

typedef void (__fastcall *PixelInitFn)(DDPIXELFORMAT *);
static void (WINAPI *g_aVtable[22])(void);
static IDirectDrawSurface g_surface;
static DDPIXELFORMAT g_format;
static HRESULT g_result;
static int g_calls;

static HRESULT WINAPI GetFormat(IDirectDrawSurface *pSurface, DDPIXELFORMAT *pFormat)
{
    if (pSurface != &g_surface || pFormat->dwSize != 0x20) Fail("Incorrect COM call or format size");
    ++g_calls;
    *pFormat = g_format;
    return g_result;
}

static int ShiftFor(DWORD dwMask)
{
    DWORD dwBit = 0x8000;
    int nShift = 11;
    while (!(dwMask & dwBit)) {
        dwBit >>= 1;
        --nShift;
    }
    return nShift;
}

int main(int argc, char **argv)
{
    DWORD aMasks[3][3] = {{0xf800, 0x07e0, 0x001f}, {0x7c00, 0x03e0, 0x001f}, {0x001f, 0x07e0, 0xf800}};
    BYTE *pImage;
    BYTE *pOriginalFlag;
    WORD *pOriginalTable;
    PixelInitFn pOriginal;
    DDPIXELFORMAT originalFormat;
    DDPIXELFORMAT currentFormat;
    int nFormat, nFlag, nError, i, nCases = 0;
    int nRedShift, nGreenShift, nBlueShift;
    DWORD dwExpected;

    if (argc != 2) Fail("Usage: PIXELPROBE retail.exe");
    pImage = MapRetail(argv[1]);
    pOriginal = (PixelInitFn)(pImage + 0x1e090);
    pOriginalFlag = pImage + 0x68964;
    pOriginalTable = (WORD *)(pImage + 0x85df8);
    g_aVtable[21] = (void (WINAPI *)(void))GetFormat;
    g_surface.lpVtbl = (IDirectDrawSurfaceVtbl *)g_aVtable;
    g_pMenuFrontSurface = &g_surface;
    *(IDirectDrawSurface **)(pImage + 0x75404) = &g_surface;

    for (nFormat = 0; nFormat < 3; ++nFormat) {
        memset(&g_format, 0, sizeof(g_format));
        g_format.dwSize = sizeof(g_format);
        g_format.dwFlags = 0x40;
        g_format.dwRGBBitCount = 16;
        g_format.dwRBitMask = aMasks[nFormat][0];
        g_format.dwGBitMask = aMasks[nFormat][1];
        g_format.dwBBitMask = aMasks[nFormat][2];
        nRedShift = ShiftFor(g_format.dwRBitMask);
        nGreenShift = ShiftFor(g_format.dwGBitMask);
        nBlueShift = ShiftFor(g_format.dwBBitMask);
        for (nFlag = 0; nFlag < 3; ++nFlag) {
            for (nError = 0; nError < 2; ++nError) {
                g_result = nError ? E_FAIL : S_OK;
                *pOriginalFlag = g_bPixelFormatTableReady = (BYTE)nFlag;
                memset(pOriginalTable, 0xa5, sizeof(g_awRgb555ToPixel));
                memset(g_awRgb555ToPixel, 0xa5, sizeof(g_awRgb555ToPixel));
                memset(&originalFormat, 0xcc, sizeof(originalFormat));
                memset(&currentFormat, 0xcc, sizeof(currentFormat));
                g_calls = 0;
                pOriginal(&originalFormat);
                if (g_calls != 1) Fail("Unexpected retail COM call count");
                g_calls = 0;
                InitializePixelFormatTable(&currentFormat);
                if (g_calls != 1 || memcmp(&originalFormat, &currentFormat, sizeof(currentFormat)) ||
                    *pOriginalFlag != g_bPixelFormatTableReady || memcmp(pOriginalTable, g_awRgb555ToPixel, sizeof(g_awRgb555ToPixel))) {
                    Fail("Retail and C pixel tables differ");
                }
                for (i = 0; i < 32768; ++i) {
                    dwExpected = nFlag ? 0xa5a5 :
                        ((((DWORD)i >> 10) << nRedShift) & g_format.dwRBitMask) |
                        (((((DWORD)i >> 5) & 31) << nGreenShift) & g_format.dwGBitMask) |
                        ((((DWORD)i & 31) << nBlueShift) & g_format.dwBBitMask);
                    if (g_awRgb555ToPixel[i] != (WORD)dwExpected) Fail("Unexpected RGB conversion or cache behavior");
                }
                ++nCases;
            }
        }
    }
    printf("PASS: %d paired pixel-table runs; 32768 entries, flags and COM results checked per run\n", nCases);
    VirtualFree(pImage, 0, MEM_RELEASE);
    return 0;
}
