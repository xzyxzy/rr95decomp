#include "RETAIL.H"
#include "../src/TEXTURE.H"
#include "../src/SKINBLIT.H"
#include "../src/UIRENDER.H"

struct QuadQueueNode *g_pQuadQueueNextNode;
extern IDirectDrawSurface *g_pBackBufferDDSurface; // GAMEFREE.C; seeded with the original mock handle in main.
int g_dwInsetX, g_dwInsetY;
int g_nMaxRacerCount = 16;

typedef struct Snapshot {
    DWORD result;
    DWORD nodes[8][16];
    TextureVertex vertices[4];
    TextureRow left[480], right[480];
    int bounds[4];
    DWORD head;
    int pitch, baseOffset, spanOffset, kernel;
    DWORD texture;
    int lockCalls;
    BYTE locked;
    BYTE pixels[0x20000];
    BYTE skin[65536];
} Snapshot;
static BYTE *g_image;
static BYTE g_pixels[0x20000];
static BYTE g_fixture[9][65536], g_texture[9][65536], g_sprite[65536];
static DWORD g_nodes[8][16], g_input[8][16], g_resources[8][48];
static Snapshot g_original, g_recompiled;
static DWORD g_random = 0x1f4917ab;
static int g_side, g_case, g_nodeCount, g_pitch, g_failLock, g_lockCalls, g_visible, g_locked;
static int g_mipsSeen[9], g_kernelsSeen[18];
static unsigned long g_totalCases;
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
char __fastcall LockSurface(IDirectDrawSurface *surface, DDSURFACEDESC *desc)
{
    if (surface != g_pBackBufferDDSurface) Fail("Queue locked the wrong surface");
    ++g_lockCalls;
    if (g_failLock) return 0;
    memset(desc, 0, sizeof(*desc));
    desc->lPitch = g_pitch;
    desc->lpSurface = g_pixels + 0x10000;
    return 1;
}
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static int KernelIndex(TextureSpanFn function)
{
    int i;
    if (!function) return -1;
    for (i = 0; i < 18; ++i) {
        if (function == (g_side ? g_spans[i] : (TextureSpanFn)(g_image + g_spanRvas[i]))) return i;
    }
    Fail("Unknown selected texture kernel");
    return -2;
}
static void Initialize(void)
{
    BikerFrame frame;
    int i;
    g_lockCalls = 0;
    memcpy(g_nodes, g_input, sizeof(g_nodes));
    memset(g_pixels, 0xa5, sizeof(g_pixels));
    memcpy(g_texture, g_fixture, sizeof(g_texture));
    frame.pPixels = g_sprite; frame.nWidth = 16; frame.nHeight = 24;
    frame._pad06[0] = 0xa5; frame._pad06[1] = 0x5a;
    g_aBobBikerFrames[0] = g_aCopFrames[0] = g_aShadowFrames[0] = g_aShadoCFrames[0] = frame;
    memcpy(g_image + 0x9ca10, &frame, sizeof(frame));
    memcpy(g_image + 0x9deb0, &frame, sizeof(frame));
    memcpy(g_image + 0x9bfe0, &frame, sizeof(frame));
    memcpy(g_image + 0x9d440, &frame, sizeof(frame));
    *(int *)(g_image + 0x642d4) = g_nMaxRacerCount;
    if (g_side) {
        g_pQuadQueueNextNode = (struct QuadQueueNode *)(g_nodeCount ? g_nodes[0] : 0);
        g_dwRaceLoopActive = g_visible;
        g_bBackBufferDDLocked = (BYTE)g_locked;
        g_dwFlatPolygonMask = 16;
        g_dwInsetX = g_case % 7;
        g_dwInsetY = g_case % 5;
        g_dwRenderLeftBound = g_case % 3;
        g_dwRenderTop = g_case % 4;
        g_dwRenderWidth = 64;
        g_dwRenderBottom = 47;
        g_dwRenderPitch = g_pitch;
        g_pFrameBuffer = g_pixels + 0x10000;
        g_pTextureLineSource = 0;
        g_pTexelSpanDest = g_pixels + 0x10000;
        g_pfnTextureSpan = 0;
        g_nClipLowX = 111; g_nClipLowY = 222; g_nClipHighX = 333; g_nClipHighY = 444;
        memset(g_aTextureQuadVertices, 0xa5, sizeof(g_aTextureQuadVertices));
        memset(g_aTextureLeftEdge, 0xa5, sizeof(g_aTextureLeftEdge));
        memset(g_aTextureRightEdge, 0xa5, sizeof(g_aTextureRightEdge));
    } else {
        *(DWORD **)(g_image + 0xc5d88) = g_nodeCount ? g_nodes[0] : 0;
        *(DWORD *)(g_image + 0x66680) = g_visible;
        g_image[0x75620] = (BYTE)g_locked;
        *(DWORD *)(g_image + 0x75648) = 16;
        *(IDirectDrawSurface **)(g_image + 0x75410) = g_pBackBufferDDSurface;
        *(int *)(g_image + 0x75394) = g_case % 7;
        *(int *)(g_image + 0x75398) = g_case % 5;
        *(DWORD *)(g_image + 0xb7eb0) = g_case % 3;
        *(DWORD *)(g_image + 0xb7eb4) = g_case % 4;
        *(DWORD *)(g_image + 0xb7eb8) = 64;
        *(DWORD *)(g_image + 0xb7ebc) = 47;
        *(int *)(g_image + 0xb7ec4) = g_pitch;
        *(BYTE **)(g_image + 0xb7ec0) = g_pixels + 0x10000;
        *(BYTE **)(g_image + 0xc5d20) = 0;
        *(BYTE **)(g_image + 0xc5d50) = g_pixels + 0x10000;
        *(TextureSpanFn *)(g_image + 0x84278) = 0;
        for (i = 0; i < 4; ++i) *(int *)(g_image + 0xc5d60 + i * 4) = 111 * (i + 1);
        memset(g_image + 0xc5d30, 0xa5, sizeof(g_aTextureQuadVertices));
        memset(g_image + 0x84280, 0xa5, sizeof(g_aTextureLeftEdge));
        memset(g_image + 0x82bf8, 0xa5, sizeof(g_aTextureRightEdge));
    }
}
static void Run(Snapshot *snapshot)
{
    int i;
    memset(snapshot, 0, sizeof(*snapshot));
    Initialize();
    snapshot->result = g_side ? RasterizeQuadQueue() : ((DWORD (*)(void))(g_image + 0x4d300))();
    memcpy(snapshot->nodes, g_nodes, sizeof(g_nodes));
    memcpy(snapshot->pixels, g_pixels, sizeof(g_pixels));
    memcpy(snapshot->skin, g_texture[0], sizeof(snapshot->skin));
    snapshot->lockCalls = g_lockCalls;
    if (g_side) {
        memcpy(snapshot->vertices, g_aTextureQuadVertices, sizeof(snapshot->vertices));
        memcpy(snapshot->left, g_aTextureLeftEdge, sizeof(snapshot->left));
        memcpy(snapshot->right, g_aTextureRightEdge, sizeof(snapshot->right));
        snapshot->bounds[0] = g_nClipLowX; snapshot->bounds[1] = g_nClipLowY;
        snapshot->bounds[2] = g_nClipHighX; snapshot->bounds[3] = g_nClipHighY;
        snapshot->head = (DWORD)g_pQuadQueueNextNode;
        snapshot->pitch = g_dwRenderPitch;
        snapshot->baseOffset = g_pFrameBuffer - g_pixels;
        snapshot->spanOffset = g_pTexelSpanDest - g_pixels;
        snapshot->texture = (DWORD)g_pTextureLineSource;
        snapshot->kernel = KernelIndex(g_pfnTextureSpan);
        snapshot->locked = g_bBackBufferDDLocked;
    } else {
        memcpy(snapshot->vertices, g_image + 0xc5d30, sizeof(snapshot->vertices));
        memcpy(snapshot->left, g_image + 0x84280, sizeof(snapshot->left));
        memcpy(snapshot->right, g_image + 0x82bf8, sizeof(snapshot->right));
        memcpy(snapshot->bounds, g_image + 0xc5d60, sizeof(snapshot->bounds));
        snapshot->head = *(DWORD *)(g_image + 0xc5d88);
        snapshot->pitch = *(int *)(g_image + 0xb7ec4);
        snapshot->baseOffset = *(BYTE **)(g_image + 0xb7ec0) - g_pixels;
        snapshot->spanOffset = *(BYTE **)(g_image + 0xc5d50) - g_pixels;
        snapshot->texture = *(DWORD *)(g_image + 0xc5d20);
        snapshot->kernel = KernelIndex(*(TextureSpanFn *)(g_image + 0x84278));
        snapshot->locked = g_image[0x75620];
        if (snapshot->kernel >= 0) ++g_kernelsSeen[snapshot->kernel];
        for (i = 0; i < 9; ++i) if (snapshot->texture == (DWORD)g_texture[i]) ++g_mipsSeen[i];
    }
}
static void MakeCase(void)
{
    static const BYTE sprites[] = {0, 1, 14, 0xde, 0xdf, 0xe0, 0xff};
    int i, j, mode, shift, x, y, w, h, points[8], rotation, index;
    memset(g_input, 0xa5, sizeof(g_input));
    memset(g_resources, 0xa5, sizeof(g_resources));
    g_nodeCount = g_case % 7;
    g_visible = g_case % 11 != 0;
    g_locked = g_case % 3 == 0;
    g_failLock = g_case % 13 == 0;
    g_pitch = g_case % 17 == 0 ? -160 : 160;
    for (i = 0; i < g_nodeCount; ++i) {
        mode = (g_case + i) % 8;
        shift = (g_case + i * 3) % 9;
        g_input[i][0] = i + 1 < g_nodeCount ? (DWORD)g_nodes[i + 1] : 0;
        g_input[i][1] = mode ? (DWORD)g_resources[i] : 0;
        g_resources[i][0] = mode == 1 ? 16 : 0xbc614e;
        g_resources[i][3] = mode <= 2 ? 16 : mode == 3 ? 0 : mode == 4 ? 2 : mode == 5 ? 0x2002 : mode == 6 ? 8 : 4;
        if (mode == 5) shift = 8;
        g_resources[i][8] = 1 << shift;
        g_resources[i][9] = 256;
        g_resources[i][10] = mode == 5 ? 1 : shift + 1;
        g_resources[i][11] = (g_case * 37 + i) & 255;
        for (j = 0; j < 9; ++j) g_resources[i][14 + j * 3] = (DWORD)g_texture[j];
        g_input[i][2] = 0; g_input[i][3] = 0;
        g_input[i][4] = g_resources[i][8]; g_input[i][5] = 256;
        g_input[i][14] = 0;
        ((BYTE *)g_input[i])[0x3c] = mode == 5 ? sprites[g_case % 7] : (BYTE)g_case;
        ((BYTE *)g_input[i])[0x3d] = (BYTE)(g_case % 3);
        ((BYTE *)g_input[i])[0x3e] = (BYTE)((g_case + i) % 3);
        x = (int)((NextRandom() >> 16) % 100) - 24;
        y = (int)((NextRandom() >> 16) % 84) - 18;
        w = (int)((NextRandom() >> 16) % 100);
        h = (int)((NextRandom() >> 16) % 70);
        points[0] = x; points[1] = y;
        points[2] = x + w; points[3] = y;
        points[4] = x + w; points[5] = y + h;
        points[6] = x; points[7] = y + h;
        if ((g_case + i) % 5 == 1) { points[2] = points[0]; points[3] = points[1]; }
        if ((g_case + i) % 5 == 2) { points[0] -= 3; points[1] -= 3; points[2] += 5; points[3] -= 2; }
        rotation = (g_case + i) % 8;
        for (j = 0; j < 4; ++j) {
            index = rotation < 4 ? (j + rotation) & 3 : (rotation - j) & 3;
            g_input[i][6 + j * 2] = points[index * 2];
            g_input[i][7 + j * 2] = points[index * 2 + 1];
        }
    }
}
static void CheckPipeline(void)
{
    int i;
    g_side = 0; Run(&g_original);
    g_side = 1; Run(&g_recompiled);
    if (memcmp(&g_original, &g_recompiled, sizeof(g_original))) {
        fprintf(stderr, "Queue mismatch case=%d nodes=%d visible=%d locked=%d fail=%d pitch=%d\n", g_case, g_nodeCount, g_visible, g_locked, g_failLock, g_pitch);
        fprintf(stderr, "kernel=%d/%d texture=%08lx/%08lx bounds=%d,%d,%d,%d / %d,%d,%d,%d\n", g_original.kernel, g_recompiled.kernel,
            g_original.texture, g_recompiled.texture, g_original.bounds[0], g_original.bounds[1], g_original.bounds[2], g_original.bounds[3],
            g_recompiled.bounds[0], g_recompiled.bounds[1], g_recompiled.bounds[2], g_recompiled.bounds[3]);
        for (i = 0; i < sizeof(g_original); ++i) if (((BYTE *)&g_original)[i] != ((BYTE *)&g_recompiled)[i]) {
            fprintf(stderr, "First snapshot byte mismatch at %d: %u/%u\n", i, ((BYTE *)&g_original)[i], ((BYTE *)&g_recompiled)[i]); break;
        }
        Fail("Quad queue/texture pipeline mismatch");
    }
    ++g_totalCases;
}
static void TestMipSelection(void)
{
    static const int points[8] = {0, 0, 2, 0, 2, 2, 0, 2};
    int level, transparent, i;
    for (level = 0; level < 9; ++level) for (transparent = 0; transparent < 2; ++transparent) {
        g_case = 0;
        MakeCase();
        g_nodeCount = g_visible = g_locked = 1;
        g_failLock = 0; g_pitch = 160;
        memset(g_input[0], 0, sizeof(g_input[0]));
        g_input[0][1] = (DWORD)g_resources[0];
        g_input[0][4] = g_input[0][5] = (6 << level) - 1;
        memcpy(g_input[0] + 6, points, sizeof(points));
        g_resources[0][0] = 0xbc614e;
        g_resources[0][3] = transparent ? 2 : 0;
        g_resources[0][8] = 256;
        g_resources[0][10] = 9;
        for (i = 0; i < 9; ++i) g_resources[0][14 + i * 3] = (DWORD)g_texture[i];
        CheckPipeline();
        if (g_original.texture != (DWORD)g_texture[level] || g_original.kernel != 8 - level + transparent * 9) {
            Fail("Targeted mip/kernel selection not reached");
        }
    }
}
int main(int argc, char **argv)
{
    int i, j;
    if (argc != 2) Fail("Usage: SHADERPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    g_pBackBufferDDSurface = (IDirectDrawSurface *)0x2468;
    Hook(0x1e060, LockSurface);
    FlushInstructionCache(GetCurrentProcess(), g_image, 0xd8000);
    for (i = 0; i < 9; ++i) for (j = 0; j < 65536; ++j) {
        g_fixture[i][j] = (j % 7) ? (BYTE)(j * 37 + (j >> 8) + i * 17) : 0;
    }
    for (j = 0; j < sizeof(g_sprite); ++j) g_sprite[j] = (BYTE)(j * 19 + (j >> 8));
    for (g_case = 0; g_case < 3500; ++g_case) {
        MakeCase();
        CheckPipeline();
    }
    TestMipSelection();
    for (i = 0; i < 9; ++i) if (!g_mipsSeen[i]) Fail("Uncovered mip level");
    for (i = 0; i < 18; ++i) if (!g_kernelsSeen[i]) Fail("Uncovered selected kernel");
    printf("Mip selections:"); for (i = 0; i < 9; ++i) printf(" %d", g_mipsSeen[i]); printf("\n");
    printf("Kernel selections:"); for (i = 0; i < 18; ++i) printf(" %d", g_kernelsSeen[i]); printf("\n");
    printf("SHADERPROBE: %lu paired retail/C queue cases passed\n", g_totalCases);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
