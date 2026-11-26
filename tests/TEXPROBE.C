#include "RETAIL.H"
#include "../src/TEXTURE.H"

int g_dwRenderPitch;
BYTE *g_pFrameBuffer;
struct QuadQueueNode *g_pQuadQueueNextNode;
int g_nClipLowX, g_nClipLowY, g_nClipHighX, g_nClipHighY;
static BYTE *g_image;
static DWORD g_random = 0x19c3a71b;
static unsigned long g_cases;
static BYTE g_source[65536], g_originalSource[65536], g_recompiledSource[65536];
static BYTE g_originalPixels[2048], g_recompiledPixels[2048];
static TextureRow g_originalRows[608], g_recompiledRows[608];
static DWORD g_spanRvas[18] = {
    0x18910, 0x18bb0, 0x18e50, 0x190f0, 0x19390, 0x19630, 0x198d0, 0x19b70, 0x19e10,
    0x1a0b0, 0x1a420, 0x1a780, 0x1aaf0, 0x1ae60, 0x1b1d0, 0x1b540, 0x1b8b0, 0x1bc20
};
static TextureSpanFn g_spans[18] = {
    BlitOpaqueTextureSpanPitch1, BlitOpaqueTextureSpanPitch2, BlitOpaqueTextureSpanPitch4, BlitOpaqueTextureSpanPitch8, BlitOpaqueTextureSpanPitch16,
    BlitOpaqueTextureSpanPitch32, BlitOpaqueTextureSpanPitch64, BlitOpaqueTextureSpanPitch128, BlitOpaqueTextureSpanPitch256, BlitTransparentTextureSpanPitch1, BlitTransparentTextureSpanPitch2,
    BlitTransparentTextureSpanPitch4, BlitTransparentTextureSpanPitch8, BlitTransparentTextureSpanPitch16, BlitTransparentTextureSpanPitch32, BlitTransparentTextureSpanPitch64,
    BlitTransparentTextureSpanPitch128, BlitTransparentTextureSpanPitch256
};
static DWORD NextRandom(void)
{
    g_random = g_random * 1664525 + 1013904223;
    return g_random;
}
static void CheckSpan(int kernel, int count, int offset, DWORD u, DWORD v,
                       DWORD du, DWORD dv, int overlap)
{
    TextureSpanFn original = (TextureSpanFn)(g_image + g_spanRvas[kernel]);
    BYTE *originalOutput, *recompiledOutput;
    if (overlap) {
        memcpy(g_originalSource, g_source, sizeof(g_source));
        memcpy(g_recompiledSource, g_source, sizeof(g_source));
        *(BYTE **)(g_image + 0xc5d20) = g_originalSource;
        g_pTextureLineSource = g_recompiledSource;
        originalOutput = g_originalSource + 4096 + offset;
        recompiledOutput = g_recompiledSource + 4096 + offset;
    } else {
        memset(g_originalPixels, 0xa5, sizeof(g_originalPixels));
        memset(g_recompiledPixels, 0xa5, sizeof(g_recompiledPixels));
        *(BYTE **)(g_image + 0xc5d20) = g_pTextureLineSource = g_source;
        originalOutput = g_originalPixels + 32 + offset;
        recompiledOutput = g_recompiledPixels + 32 + offset;
    }
    *(BYTE **)(g_image + 0xc5d50) = originalOutput;
    g_pTexelSpanDest = recompiledOutput;
    original(count, v, u, du, dv);
    g_spans[kernel](count, v, u, du, dv);
    if ((overlap && memcmp(g_originalSource, g_recompiledSource, sizeof(g_source))) ||
        (!overlap && memcmp(g_originalPixels, g_recompiledPixels, sizeof(g_originalPixels))) ||
        *(BYTE **)(g_image + 0xc5d50) != originalOutput || g_pTexelSpanDest != recompiledOutput) {
        fprintf(stderr, "Span mismatch kernel=%d count=%d offset=%d uv=%08lx,%08lx step=%08lx,%08lx overlap=%d\n",
                kernel, count, offset, u, v, du, dv, overlap);
        Fail("Texture span mismatch");
    }
    ++g_cases;
}
static void TestSpans(void)
{
    static const int counts[] = {(int)0x80000000, -3, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 15, 16, 17, 31, 32, 33, 257, 640};
    static const DWORD du[] = {0xffff0000, 0, 0x8000, 0x10001, 0x80000000};
    static const DWORD dv[] = {0xfffeffff, 0, 1, 0x8000, 0x10000, 0xffffffff};
    int pattern, i, k, n, a, x, y;
    for (pattern = 0; pattern < 4; ++pattern) {
        for (i = 0; i < sizeof(g_source); ++i) {
            if (!pattern) g_source[i] = 0;
            else if (pattern == 1) g_source[i] = (BYTE)(1 + i % 255);
            else if (pattern == 2) g_source[i] = i & 1 ? 0 : (BYTE)(i * 37 + 1);
            else g_source[i] = (BYTE)(NextRandom() >> 16);
        }
        for (k = 0; k < 18; ++k) for (n = 0; n < sizeof(counts) / sizeof(counts[0]); ++n) {
            for (a = 0; a < 8; ++a) for (x = 0; x < 5; ++x) for (y = 0; y < 6; ++y) {
                DWORD u = NextRandom(), v = NextRandom();
                CheckSpan(k, counts[n], a, u, v, du[x], dv[y], 0);
            }
        }
        for (k = 0; k < 18; ++k) for (a = 0; a < 8; ++a) for (x = 0; x < 5; ++x) {
            CheckSpan(k, 17, a, 4096UL << 16, 0, du[x], 0, 1);
            CheckSpan(k, 17, a, 4096UL << 16, 0, du[x], 0x8000, 1);
        }
    }
}
static void TestEdges(void)
{
    typedef void (__fastcall *EdgeFn)(TextureRow *, int, int, int, int);
    EdgeFn original = (EdgeFn)(g_image + 0x184a0);
    static const int starts[] = {-32, -1, 0, 1, 16, 479, 480, 511};
    static const int ends[] = {-1, 0, 1, 15, 479, 480, 511, 65536};
    int n, i, first, last, y0, y1;
    TextureVertex input[4];
    for (n = 0; n < 24000; ++n) {
        for (i = 0; i < 4; ++i) {
            input[i].nX = (short)(NextRandom() >> 16);
            input[i].nY = (short)(NextRandom() >> 16);
            input[i].wU = (WORD)(NextRandom() >> 16);
            input[i].wV = (WORD)(NextRandom() >> 16);
        }
        first = n & 3; last = (n >> 2) & 3;
        if (n & 16) input[last].nX = input[first].nX;
        if (n & 32) input[last].wU = input[first].wU;
        if (n & 64) input[last].wV = input[first].wV;
        y0 = starts[(n >> 7) & 7]; y1 = ends[(n >> 10) & 7];
        memset(g_originalRows, 0xa5, sizeof(g_originalRows));
        memset(g_recompiledRows, 0xa5, sizeof(g_recompiledRows));
        memcpy(g_image + 0xc5d30, input, sizeof(input));
        memcpy(g_aTextureQuadVertices, input, sizeof(input));
        original(g_originalRows + 64, first, last, y0, y1);
        InterpolateTextureEdge(g_recompiledRows + 64, first, last, y0, y1);
        if (memcmp(g_originalRows, g_recompiledRows, sizeof(g_originalRows)) ||
            memcmp(g_image + 0xc5d30, input, sizeof(input)) || memcmp(g_aTextureQuadVertices, input, sizeof(input))) {
            fprintf(stderr, "Edge mismatch case=%d vertices=%d,%d y=%d,%d\n", n, first, last, y0, y1);
            Fail("Texture edge interpolation mismatch");
        }
        ++g_cases;
    }
}

typedef struct SpanCall { int count; DWORD v, u, du, dv; int destination; } SpanCall;
static SpanCall g_calls[16], g_originalCalls[16];
static int g_callCount;
static TextureRow g_left[480], g_right[480], g_savedLeft[480], g_savedRight[480];
static void __fastcall RecordSpan(int count, DWORD v, DWORD u, DWORD du, DWORD dv)
{
    SpanCall *p;
    BYTE *destination;
    if (g_callCount == 16) Fail("Span-call overflow");
    p = &g_calls[g_callCount++];
    p->count = count; p->v = v; p->u = u; p->du = du; p->dv = dv;
    destination = g_pfnTextureSpan == RecordSpan ? g_pTexelSpanDest : *(BYTE **)(g_image + 0xc5d50);
    p->destination = destination - g_pFrameBuffer;
}
static void TestRows(void)
{
    typedef void (__fastcall *RowsFn)(int, int);
    RowsFn original = (RowsFn)(g_image + 0x18760);
    static const int widths[] = {0, 1, 64, 640, 1024};
    static const int boundaryCounts[] = {0, 1, 2, 638, 639, 640, 641};
    int n, i, originalCount;
    int lastReciprocal = g_anReciprocalTable[TEXTURE_RECIPROCAL_COUNT - 1];
    if (memcmp(g_anReciprocalTable, g_image + 0x67ec0, sizeof(g_anReciprocalTable)) ||
        memcmp(g_abFloorLog2, g_image + 0x76af8, sizeof(g_abFloorLog2))) Fail("Texture table image mismatch");
    for (n = 0; n < 12000 + (int)(sizeof(boundaryCounts) / sizeof(boundaryCounts[0])); ++n) {
        memset(g_left, 0xa5, sizeof(g_left));
        memset(g_right, 0xa5, sizeof(g_right));
        for (i = 0; i < 8; ++i) {
            g_left[i].nX = (int)((DWORD)((int)((NextRandom() >> 16) % 2400) - 1200) << 16) | (NextRandom() & 0xffff);
            g_right[i].nX = (int)((DWORD)((int)((NextRandom() >> 16) % 2400) - 1200) << 16) | (NextRandom() & 0xffff);
            g_left[i].nU = NextRandom(); g_left[i].nV = NextRandom();
            g_right[i].nU = NextRandom(); g_right[i].nV = NextRandom();
        }
        if (n >= 12000) {
            // Zero must skip dispatch; 639 uses the final reachable reciprocal;
            // 640 and 641 must divide instead. Poison 1/640 in both in-memory
            // images so an off-by-one table lookup cannot pass accidentally.
            g_anReciprocalTable[TEXTURE_RECIPROCAL_COUNT - 1] = *(int *)(g_image + 0x688bc) = 0x13579;
            for (i = 0; i < 8; ++i) {
                g_left[i].nX = 5 << 16;
                g_right[i].nX = (5 + boundaryCounts[n - 12000]) << 16;
            }
        }
        g_dwRenderWidth = *(DWORD *)(g_image + 0xb7eb8) = n >= 12000 ? 1024 : widths[n % 5];
        g_dwRenderPitch = *(int *)(g_image + 0xb7ec4) = n & 1 ? 1024 : -1024;
        g_pFrameBuffer = g_source + 16384;
        *(BYTE **)(g_image + 0xb7ec0) = g_pFrameBuffer;
        memcpy(g_image + 0x84280, g_left, sizeof(g_left));
        memcpy(g_image + 0x82bf8, g_right, sizeof(g_right));
        memcpy(g_aTextureLeftEdge, g_left, sizeof(g_left));
        memcpy(g_aTextureRightEdge, g_right, sizeof(g_right));
        *(TextureSpanFn *)(g_image + 0x84278) = RecordSpan;
        g_pfnTextureSpan = 0;
        g_callCount = 0; memset(g_calls, 0, sizeof(g_calls));
        original(0, 7);
        originalCount = g_callCount;
        memcpy(g_originalCalls, g_calls, sizeof(g_calls));
        memcpy(g_savedLeft, g_image + 0x84280, sizeof(g_savedLeft));
        memcpy(g_savedRight, g_image + 0x82bf8, sizeof(g_savedRight));
        g_pfnTextureSpan = RecordSpan;
        g_callCount = 0; memset(g_calls, 0, sizeof(g_calls));
        DrawTextureSpans(0, 7);
        if (originalCount != g_callCount || memcmp(g_originalCalls, g_calls, sizeof(g_calls)) ||
            memcmp(g_savedLeft, g_aTextureLeftEdge, sizeof(g_savedLeft)) ||
            memcmp(g_savedRight, g_aTextureRightEdge, sizeof(g_savedRight))) {
            fprintf(stderr, "Row mismatch case=%d width=%lu calls=%d/%d\n", n, g_dwRenderWidth, originalCount, g_callCount);
            for (i = 0; i < originalCount; ++i) fprintf(stderr, "span%d count=%d/%d uv=%08lx,%08lx/%08lx,%08lx step=%08lx,%08lx/%08lx,%08lx\n", i,
                g_originalCalls[i].count, g_calls[i].count, g_originalCalls[i].u, g_originalCalls[i].v, g_calls[i].u, g_calls[i].v,
                g_originalCalls[i].du, g_originalCalls[i].dv, g_calls[i].du, g_calls[i].dv);
            Fail("Texture row clipping/dispatch mismatch");
        }
        ++g_cases;
    }
    g_anReciprocalTable[TEXTURE_RECIPROCAL_COUNT - 1] = *(int *)(g_image + 0x688bc) = lastReciprocal;
}
int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: TEXPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    TestSpans();
    TestEdges();
    TestRows();
    printf("TEXPROBE: %lu paired retail/C cases passed\n", g_cases);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
