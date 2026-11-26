#include "RETAIL.H"
#include "../src/POLYGON.H"
#include "../src/SKINBLIT.H"

struct QuadQueueNode *g_pQuadQueueNextNode;
int g_nMaxRacerCount = 16;

// Production definitions whose header prototypes now live in build-time records.
void __fastcall BlitRemappedSkinBitmap(struct QuadQueueNode *pQuad);

static BYTE *g_pRetail;
static unsigned long g_nCases;
static unsigned long g_dwRandom = 0x921734ab;
static unsigned long g_anMasks[256];
static BYTE g_abOriginal[0x12000];
static BYTE g_abRecompiled[0x12000];
static BYTE g_abSource[0x10000];

static DWORD NextRandom(void)
{
    g_dwRandom = g_dwRandom * 1664525 + 1013904223;
    return g_dwRandom;
}

static void CheckClip(const int *pPoints, DWORD dwFlags, BYTE bFlip)
{
    typedef BYTE (__fastcall *FlagsFn)(int *);
    typedef BYTE (__fastcall *ClipFn)(int *, DWORD);
    FlagsFn pFlags = (FlagsFn)(g_pRetail + 0x4cd70);
    ClipFn pClip = (ClipFn)(g_pRetail + 0x4ce60);
    int original[8], recompiled[8];
    DWORD originalNode[16], recompiledNode[16];
    BYTE bOriginal, bRecompiled;

    memcpy(original, pPoints, sizeof(original));
    memcpy(recompiled, pPoints, sizeof(recompiled));
    bOriginal = pFlags(original);
    bRecompiled = ComputePolygonClipFlags(recompiled);
    if (bOriginal != bRecompiled || memcmp(original, pPoints, sizeof(original)) ||
        memcmp(recompiled, pPoints, sizeof(recompiled))) Fail("Corner-mask mismatch");
    ++g_anMasks[bOriginal];
    ++g_nCases;

    memset(originalNode, 0xa6, sizeof(originalNode));
    memcpy(recompiledNode, originalNode, sizeof(originalNode));
    ((BYTE *)originalNode)[0x3d] = bFlip;
    ((BYTE *)recompiledNode)[0x3d] = bFlip;
    *(DWORD **)(g_pRetail + 0xc5d88) = originalNode;
    g_pQuadQueueNextNode = (struct QuadQueueNode *)recompiledNode;
    bOriginal = pClip(original, dwFlags);
    bRecompiled = ClipPolygonEdges(recompiled, dwFlags);
    if (bOriginal != bRecompiled || memcmp(original, recompiled, sizeof(original)) ||
        memcmp(originalNode, recompiledNode, sizeof(originalNode))) {
        int i;
        fprintf(stderr, "Clip mismatch flags=%lu flip=%u case=%lu\n", dwFlags, bFlip, g_nCases);
        for (i = 0; i < 8; ++i) fprintf(stderr, "%d: in=%d retail=%d C=%d\n", i, pPoints[i], original[i], recompiled[i]);
        Fail("Polygon corner repair/orientation mismatch");
    }
    ++g_nCases;
}

static void TestClip(void)
{
    static const DWORD flags[] = {0, 4, 8, 12, 0x2000, 0xffffffff};
    static const int extremes[] = {0, 1, -1, 32767, -32768, 0x7fffffff, (int)0x80000000, 0x40000000};
    int points[8];
    int n, i, j, value;

    if (memcmp(g_abTopEdgeStartCorner, g_pRetail + 0x75628, 16) ||
        memcmp(g_abTopEdgeStartCornerReversed, g_pRetail + 0x75638, 16)) Fail("Corner-order constant mismatch");
    for (n = 0; n < 6561; ++n) {
        value = n;
        for (i = 0; i < 8; ++i) { points[i] = value % 3 - 1; value /= 3; }
        for (j = 0; j < sizeof(flags) / sizeof(flags[0]); ++j) {
            CheckClip(points, flags[j], (BYTE)(n % 3 ? n % 3 : 255));
        }
    }
    for (n = 0; n < 50000; ++n) {
        for (i = 0; i < 8; ++i) {
            DWORD dwValue = NextRandom();
            points[i] = n & 1 ? (int)dwValue : extremes[(dwValue >> 16) & 7];
        }
        CheckClip(points, flags[n % 6], (BYTE)n);
    }
    for (i = 0; i < 16; ++i) if (!g_anMasks[i]) Fail("Uncovered corner mask");
    if (!g_anMasks[255]) Fail("Uncovered all-collinear mask");
    printf("All 17 corner masks covered\n");
}

static void TestFill(void)
{
    typedef void (__fastcall *FillFn)(int, BYTE, BYTE *);
    FillFn pFill = (FillFn)(g_pRetail + 0x4db30);
    int nLength, nOffset, nColor;
    for (nLength = 0; nLength <= 257; ++nLength) {
        for (nOffset = 0; nOffset < 8; ++nOffset) {
            for (nColor = 0; nColor < 256; ++nColor) {
                memset(g_abOriginal, 0xa5, 320);
                memset(g_abRecompiled, 0xa5, 320);
                pFill(nLength, (BYTE)nColor, g_abOriginal + 16 + nOffset);
                FillBuffer(nLength, (BYTE)nColor, g_abRecompiled + 16 + nOffset);
                if (memcmp(g_abOriginal, g_abRecompiled, 320)) Fail("Aligned byte fill mismatch");
                ++g_nCases;
            }
        }
    }
}

static void CheckPolygon(const int *pPoints, BYTE bColor, int nLeft, int nTop, int nPitch)
{
    typedef void (__fastcall *DrawFn)(int *, BYTE);
    DrawFn pDraw = (DrawFn)(g_pRetail + 0x4d620);
    int original[8], recompiled[8];
    int i, nMinX = pPoints[0], nMaxX = pPoints[0];
    int nMinY = pPoints[1], nMaxY = pPoints[1];
    for (i = 1; i < 4; ++i) {
        if (pPoints[i * 2] < nMinX) nMinX = pPoints[i * 2];
        if (pPoints[i * 2] > nMaxX) nMaxX = pPoints[i * 2];
        if (pPoints[i * 2 + 1] < nMinY) nMinY = pPoints[i * 2 + 1];
        if (pPoints[i * 2 + 1] > nMaxY) nMaxY = pPoints[i * 2 + 1];
    }
    if (nMinX > 64 || nMaxX < nLeft || nMinY > 47 || nMaxY < nTop) return;
    memcpy(original, pPoints, sizeof(original));
    memcpy(recompiled, pPoints, sizeof(recompiled));
    memset(g_abOriginal, 0xa5, sizeof(g_abOriginal));
    memset(g_abRecompiled, 0xa5, sizeof(g_abRecompiled));
    g_dwRenderLeftBound = *(DWORD *)(g_pRetail + 0xb7eb0) = nLeft;
    g_dwRenderTop = *(DWORD *)(g_pRetail + 0xb7eb4) = nTop;
    g_dwRenderWidth = *(DWORD *)(g_pRetail + 0xb7eb8) = 64;
    g_dwRenderBottom = *(DWORD *)(g_pRetail + 0xb7ebc) = 47;
    g_dwRenderPitch = *(int *)(g_pRetail + 0xb7ec4) = nPitch;
    g_nClipLowX = *(int *)(g_pRetail + 0xc5d60) = nMinX;
    g_nClipLowY = *(int *)(g_pRetail + 0xc5d64) = nMinY;
    g_nClipHighX = *(int *)(g_pRetail + 0xc5d68) = nMaxX;
    g_nClipHighY = *(int *)(g_pRetail + 0xc5d6c) = nMaxY;
    g_pFrameBuffer = g_abRecompiled + 0x2000;
    *(BYTE **)(g_pRetail + 0xb7ec0) = g_abOriginal + 0x2000;
    pDraw(original, bColor);
    FillFlatColorQuad(recompiled, bColor);
    if (memcmp(original, recompiled, sizeof(original)) ||
        memcmp(g_abOriginal, g_abRecompiled, sizeof(g_abOriginal)) ||
        g_nClipHighY != *(int *)(g_pRetail + 0xc5d6c)) {
        fprintf(stderr, "Raster mismatch color=%u crop=%d,%d pitch=%d case=%lu\n", bColor, nLeft, nTop, nPitch, g_nCases);
        for (i = 0; i < 8; ++i) fprintf(stderr, "%d: in=%d retail=%d C=%d\n", i, pPoints[i], original[i], recompiled[i]);
        for (i = 0; i < sizeof(g_abOriginal); ++i) if (g_abOriginal[i] != g_abRecompiled[i]) {
            fprintf(stderr, "First pixel mismatch at %d: retail=%u C=%u\n", i - 0x2000, g_abOriginal[i], g_abRecompiled[i]); break;
        }
        Fail("Polygon raster mismatch");
    }
    ++g_nCases;
}

static void TestPolygon(void)
{
    int points[8], variant[8];
    int n, i, r, x, y, w, h;
    for (n = 0; n < 3000; ++n) {
        x = (int)((NextRandom() >> 16) % 65) - 16;
        y = (int)((NextRandom() >> 16) % 57) - 12;
        w = (int)((NextRandom() >> 16) % 65);
        h = (int)((NextRandom() >> 16) % 49);
        points[0] = x; points[1] = y;
        points[2] = x + w; points[3] = y;
        points[4] = x + w; points[5] = y + h;
        points[6] = x; points[7] = y + h;
        if (n % 3 == 1) {
            points[0] -= 5; points[1] -= 3;
            points[2] += 7; points[3] -= 2;
            points[4] += 3; points[5] += 4;
            points[6] -= 2; points[7] += 5;
        } else if (n % 3 == 2) {
            points[2] = points[0]; points[3] = points[1];
        }
        for (r = 0; r < 8; ++r) {
            for (i = 0; i < 4; ++i) {
                int j = r < 4 ? (i + r) & 3 : (r - i) & 3;
                variant[2 * i] = points[2 * j];
                variant[2 * i + 1] = points[2 * j + 1];
            }
            CheckPolygon(variant, (BYTE)n, n % 4, n % 10, 80 + 16 * (n % 3));
        }
    }
}

static void TestSkin(void)
{
    typedef void (__fastcall *SkinFn)(DWORD *);
    SkinFn pBlit = (SkinFn)(g_pRetail + 0x43820);
    static const int sizes[] = {0, 1, 2, 17, 255};
    DWORD original[16], recompiled[16], templateData[15];
    BikerFrame *pFrame, *pRetailFrame;
    int nSprite, nWidth, nHeight, nFrame, n, i;
    if (memcmp(g_abRiderSkinRemap, g_pRetail + 0x6e158, sizeof(g_abRiderSkinRemap))) Fail("Skin palette table mismatch");
    for (i = 0; i < sizeof(g_abSource); ++i) g_abSource[i] = (BYTE)(i * 37 + (i >> 8));
    *(int *)(g_pRetail + 0x642d4) = g_nMaxRacerCount;
    for (nSprite = 0; nSprite < 256; ++nSprite) {
        for (n = 0; n < 25; ++n) {
            nWidth = sizes[n % 5]; nHeight = sizes[n / 5];
            nFrame = nSprite == BIKER_SPRITE_COP || nSprite == BIKER_SPRITE_COP_SHADOW ? 44 : 325;
            pFrame = 0; pRetailFrame = 0;
            if (nSprite < 15) { pFrame = g_aBobBikerFrames + nFrame; pRetailFrame = (BikerFrame *)(g_pRetail + 0x9ca10) + nFrame; }
            else if (nSprite == BIKER_SPRITE_COP) { pFrame = g_aCopFrames + nFrame; pRetailFrame = (BikerFrame *)(g_pRetail + 0x9deb0) + nFrame; }
            else if (nSprite == BIKER_SPRITE_COP_SHADOW) { pFrame = g_aShadoCFrames + nFrame; pRetailFrame = (BikerFrame *)(g_pRetail + 0x9d440) + nFrame; }
            else if (nSprite == BIKER_SPRITE_SHADOW) { pFrame = g_aShadowFrames + nFrame; pRetailFrame = (BikerFrame *)(g_pRetail + 0x9bfe0) + nFrame; }
            if (pFrame) {
                pFrame->pPixels = g_abSource;
                pFrame->nWidth = (BYTE)nWidth; pFrame->nHeight = (BYTE)nHeight;
                *pRetailFrame = *pFrame;
            }
            memset(original, 0xa5, sizeof(original));
            original[1] = (DWORD)templateData; original[14] = nFrame;
            ((BYTE *)original)[0x3c] = (BYTE)nSprite;
            memcpy(recompiled, original, sizeof(original));
            memset(g_abOriginal, 0xa5, sizeof(g_abOriginal));
            memset(g_abRecompiled, 0xa5, sizeof(g_abRecompiled));
            templateData[14] = (DWORD)(g_abOriginal + 64);
            pBlit(original);
            templateData[14] = (DWORD)(g_abRecompiled + 64);
            BlitRemappedSkinBitmap((struct QuadQueueNode *)recompiled);
            if (memcmp(original, recompiled, sizeof(original)) ||
                memcmp(g_abOriginal, g_abRecompiled, sizeof(g_abOriginal))) Fail("Skin remap/copy mismatch");
            ++g_nCases;
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: POLYPROBE retail.exe");
    g_pRetail = MapRetail(argv[1]);
    TestClip();
    TestFill();
    TestPolygon();
    TestSkin();
    printf("POLYPROBE: %lu paired retail/C cases passed\n", g_nCases);
    VirtualFree(g_pRetail, 0, MEM_RELEASE);
    return 0;
}
