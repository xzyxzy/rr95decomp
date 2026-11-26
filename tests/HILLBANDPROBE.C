// Paired EmitHillBands @ 0x0041c390 and EmitHillEdgeSpriteRun @ 0x0041d110 cases.
// Resource/render boundaries are recorded; hill bands execute their real lookup helpers.
#include "RETAIL.H"
#include "../src/RENDERVIEW.H"

void __fastcall EmitHillBands(struct TileView *, int, int);
void __fastcall EmitHillEdgeSpriteRun(struct TileView *, int);
extern BYTE g_bHillCornerNudge;
int g_nViewWidth, g_anRenderCameraSnapshot[10];
BYTE g_bNearForkBranch;
POINT g_aHillBandsCorners[8];
DWORD *g_pDefaultRenderTemplate;

static BYTE *g_pRetail;
static struct TileView g_view, g_other;
static struct RenderSlot g_owner;
static struct RoadTile g_tile, g_otherTile;
static struct RenderBucket g_bucket;
static struct RenderNode g_template, g_fallback, g_emitted[8];
static DWORD g_resource[32], g_seed;
static int g_side, g_case, g_count, g_emittedCount, g_failShape;
static int g_trace[2][1024], g_counts[2], g_nodeCounts[2];
static struct RenderNode g_savedNodes[2][8];
static struct RenderBucket g_savedBuckets[2];
static POINT g_savedCorners[2][8];
static int g_events[4], g_tests;
static int g_edgeMode, g_stripCount, g_clipCount, g_edgeLoads, g_edgeEvents[3];
static struct TileView g_savedEdgeViews[2][2];

static DWORD Next(void) { g_seed = g_seed * 1664525UL + 1013904223UL; return g_seed; }
static void Event(int n) {
    if (g_count == 1024) Fail("Hill trace overflow");
    g_trace[g_side][g_count++] = n;
}
static void Corners(POINT *p) {
    int i;
    for (i = 0; i < 4; ++i) { Event(p[i].x); Event(p[i].y); }
}
static void Patch(DWORD address, void *function) {
    BYTE *p = g_pRetail + address - 0x00400000;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)function - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

// GetMafLeaf @ 0x0044acd0 -- __fastcall(ECX = entry, EDX = table), stack = leaf.
DWORD __fastcall GetMafLeaf(DWORD entry, DWORD table, DWORD leaf) {
    Event(1); Event(entry); Event(table); Event(leaf); ++g_events[0];
    if (g_edgeMode) {
        ++g_edgeLoads;
        if (g_case & 0x4000) {
            // The edge caller must have captured both scales and Y endpoints before lookup.
            // Changing them here distinguishes a deferred shift from a deferred memory read.
            g_view.nScale ^= 0x123456;
            g_other.nScale ^= 0x654321;
            g_view.nFarY ^= 0x10000;
            g_view.nNearY ^= 0x20000;
        }
    }
    return g_failShape ? 0 : (DWORD)g_resource;
}
// PrepareResourceNode @ 0x0044a870 -- __fastcall(ECX = resource, EDX = width), stack = height.
DWORD *__fastcall PrepareResourceNode(void *resource, int width, int height) {
    if (resource != g_resource && !(g_edgeMode && !resource)) Fail("Unexpected hill resource");
    Event(2); Event(width); Event(height); ++g_events[1];
    if (g_edgeMode) {
        Event(resource != 0);
        if (g_case & 0x8000) return 0;
    }
    return (DWORD *)&g_template;
}
// AppendMappedQuadNode @ 0x00450580 -- __fastcall(ECX = template, EDX = corners).
DWORD *__fastcall AppendMappedQuadNode(DWORD *node, POINT *corners) {
    struct RenderNode *p = (struct RenderNode *)node;
    if (g_emittedCount == 8) Fail("Too many hill quads");
    Event(3); Event(p == &g_fallback); Event(p->dwFlags); Event(p->dwPixc); Corners(corners);
    g_emitted[g_emittedCount] = *p; ++g_events[2];
    return (DWORD *)&g_emitted[g_emittedCount++];
}
// EmitEdgeBlockQuads @ 0x0044bd40 -- __fastcall(ECX = edge block).
void __fastcall EmitEdgeBlockQuads(struct EdgeBlock *block) {
    Event(4); Event(block->nDepth); Event(block->nLimitY); Event(block->bInset);
    Corners(&block->ptEdge0Top); Corners(block->pCorners);
    Event(block->pTemplate->dwFlags); Event(block->pTemplate->dwPixc); ++g_events[3];
    // nSide and padding are not initialized by this caller in either executable.
}

// Edge sprites only initialize all four Xs and the first/last Ys. The clipper and
// PushHorizontalQuadNode @ 0x00450720 do not read the two intervening Y words.
static void EdgeCorners(POINT *p) {
    int i;
    for (i = 0; i < 4; ++i) Event(p[i].x);
    Event(p[0].y); Event(p[3].y);
}
DWORD *__fastcall PushHorizontalQuadNode(DWORD *node, POINT *corners) {
    if (!g_edgeMode) Fail("Unexpected edge sprite");
    if (node && node != (DWORD *)&g_template) Fail("Unexpected edge template");
    Event(7); Event(node != 0); EdgeCorners(corners);
    ++g_emittedCount; ++g_edgeEvents[2];
    return node;
}
char __fastcall IsQuadOnScreenX(struct TileView *view, POINT *corners, char reversed) {
    if (!g_edgeMode || view != &g_view) Fail("Unexpected edge clip");
    Event(6); Event(reversed); EdgeCorners(corners); ++g_edgeEvents[1];
    // Independently exercise accepted and rejected spans, including continued stepping.
    return (char)((g_case + g_clipCount++) % 3 != 0);
}
int __fastcall GetSideStripCount(struct TileView *view) {
    if (!g_edgeMode || view != &g_view) Fail("Unexpected strip count");
    Event(5); Event(g_stripCount); ++g_edgeEvents[0];
    return g_stripCount;
}

// Remaining HILLBANDS.C entry points are linked but outside these cases.
void *__fastcall GetMafEntry(DWORD a, DWORD b) { Fail("Unexpected rail lookup"); return 0; }
void __fastcall EmitEdgeBlockSprites(struct EdgeBlock *a) { Fail("Unexpected shoulder block"); }
void __fastcall EmitSplitGapFill(struct RenderSlot *a) { Fail("Unexpected split gap"); }

static void Reset(void) {
    int side, pair, sign, baseX, stepX, stepY, i;
    static const int depths[] = {0x100, 0x1d2, 0x3d2, 0x4d1, 0x4d2, 0x700};
    static const BYTE shapes[] = {0, 1, 4, 5};
    g_seed = g_case + 1; g_count = 0; g_emittedCount = 0;
    memset(&g_view, 0, sizeof(g_view)); memset(&g_other, 0, sizeof(g_other));
    memset(&g_owner, 0, sizeof(g_owner)); memset(&g_tile, 0, sizeof(g_tile));
    memset(&g_otherTile, 0, sizeof(g_otherTile)); memset(&g_bucket, 0, sizeof(g_bucket));
    memset(&g_template, 0, sizeof(g_template)); memset(&g_fallback, 0, sizeof(g_fallback));
    memset(g_emitted, 0, sizeof(g_emitted)); memset(g_trace[g_side], 0, sizeof(g_trace[0]));
    memset(g_aHillBandsCorners, 0, sizeof(g_aHillBandsCorners));
    memset(g_pRetail + 0x000c5ce0, 0, sizeof(g_aHillBandsCorners));
    g_nViewWidth = (g_case & 8) ? 640 : 320;
    *(int *)(g_pRetail + 0x0006667c) = g_nViewWidth;
    g_bHillCornerNudge = (BYTE)((g_case >> 4) & 1);
    *(BYTE *)(g_pRetail + 0x00068960) = g_bHillCornerNudge;
    g_pDefaultRenderTemplate = (DWORD *)&g_fallback;
    *(DWORD **)(g_pRetail + 0x000b7e74) = g_pDefaultRenderTemplate;
    g_view.apNext[0] = g_view.apNext[1] = &g_other;
    g_view.pOwner = &g_owner; g_view.pTile = &g_tile; g_view.pBucket = &g_bucket;
    g_other.pTile = &g_otherTile;
    g_otherTile.bShape = shapes[g_case & 3];
    // A missing near shape uses the caller's old shade index. Keep that index
    // in 0..2 instead of manufacturing an out-of-bounds asset-table read.
    g_failShape = (g_case & 0x40) && g_otherTile.bShape < 2;
    g_view.nDepth = depths[(g_case >> 5) % 6];
    g_other.nDepth = depths[(g_case >> 8) % 6];
    g_owner.nClipY = ((g_case & 0x80) ? 120 : 480) * 65536;
    g_view.nWorldX = (int)(Next() % 2000) - 1000;
    g_view.nWorldY = (int)(Next() % 2000) - 1000;
    g_other.nWorldX = (int)(Next() % 2000) - 1000;
    g_other.nWorldY = (int)(Next() % 2000) - 1000;
    g_template.dwFlags = Next(); g_fallback.dwFlags = Next();
    for (i = 0; i < 6; ++i) {
        g_tile.anBandShade[i] = i + 17;
        if (g_case & 0x200) g_bucket.apRowShape[i] = g_failShape ? 0 : g_resource;
    }
    for (side = 0; side < 2; ++side) {
        sign = side ? 1 : -1;
        baseX = g_nViewWidth / 2 + sign * (10 + Next() % 50);
        stepX = 20 + Next() % 65; stepY = 5 + Next() % 25;
        g_view.aptOuterEdge[side].x = baseX * 65536;
        g_view.aptOuterEdge[side].y = (300 + Next() % 100) * 65536;
        g_other.aptOuterEdge[side].x = (baseX - sign * 10) * 65536;
        g_other.aptOuterEdge[side].y = (100 + Next() % 100) * 65536;
        g_tile.anOuterEdge[side] = baseX;
        g_otherTile.anOuterEdge[side] = baseX - sign * 10;
        g_tile.abSideSprite[side] = (BYTE)(23 + side);
        for (pair = 0; pair < 3; ++pair) {
            i = side + pair * 2;
            g_view.aptProfile[i].x = (baseX + sign * (pair + 1) * stepX) * 65536;
            g_view.aptProfile[i].y = g_view.aptOuterEdge[side].y - (pair + 1) * stepY * 65536;
            g_other.aptProfile[i].x = (baseX + sign * (pair + 1) * (stepX / 2)) * 65536;
            g_other.aptProfile[i].y = g_other.aptOuterEdge[side].y - (pair + 1) * stepY * 32768;
            g_tile.aptProfile[i].x = g_view.aptProfile[i].x / 65536;
            g_tile.aptProfile[i].y = g_view.aptProfile[i].y / 65536;
            g_otherTile.aptProfile[i].x = g_other.aptProfile[i].x / 65536;
            g_otherTile.aptProfile[i].y = g_other.aptProfile[i].y / 65536;
        }
    }
}

static void ResetEdge(int side) {
    static const int scales[] = {-65536, -1, 0, 1, 256, 65536, 0x7fffff, 0x800000};
    static const int counts[] = {-3, 0, 1, 2, 4, 8, 16, 17};
    int positions[7];

    Reset();
    g_clipCount = 0;
    g_failShape = !!(g_case & 0x10);
    g_stripCount = counts[(g_case >> 5) & 7];
    g_view.nScale = scales[(g_case >> 8) & 7];
    g_other.nScale = scales[(g_case >> 11) & 7];
    g_view.nFarY = (int)Next();
    g_view.nNearY = (int)Next();
    g_tile.abEdgeSprite[side] = (BYTE)(g_case >> 3);
    g_bucket.apLeafShape[2][side] = (g_case & 1) ? g_resource : 0;
    positions[0] = -1; positions[1] = 0; positions[2] = 1;
    positions[3] = g_nViewWidth / 2; positions[4] = g_nViewWidth - 1;
    positions[5] = g_nViewWidth; positions[6] = g_nViewWidth + 1;
    g_view.aptOuterEdge[side].x = positions[Next() % 7] * 65536;
    g_other.aptOuterEdge[side].x = positions[Next() % 7] * 65536;
}

static void TestEdgeSprites(void) {
    int side, tests = 0;
    g_edgeMode = 1;
    Patch(0x00450720, PushHorizontalQuadNode);
    Patch(0x00443990, IsQuadOnScreenX);
    Patch(0x0043b940, GetSideStripCount);
    for (g_case = 0; g_case < 65536; ++g_case) {
        side = (g_case >> 1) & 1;
        for (g_side = 0; g_side < 2; ++g_side) {
            ResetEdge(side);
            if (g_side) EmitHillEdgeSpriteRun(&g_view, side);
            else ((void (__fastcall *)(struct TileView *, int))(g_pRetail + 0x0001d110))(&g_view, side);
            g_counts[g_side] = g_count; g_nodeCounts[g_side] = g_emittedCount;
            g_savedBuckets[g_side] = g_bucket;
            g_savedEdgeViews[g_side][0] = g_view;
            g_savedEdgeViews[g_side][1] = g_other;
        }
        if (g_counts[0] != g_counts[1] || g_nodeCounts[0] != g_nodeCounts[1] ||
            memcmp(g_trace[0], g_trace[1], sizeof(g_trace[0])) ||
            memcmp(g_savedBuckets, g_savedBuckets + 1, sizeof(g_bucket)) ||
            memcmp(g_savedEdgeViews[0], g_savedEdgeViews[1], sizeof(g_savedEdgeViews[0]))) {
            fprintf(stderr, "Edge case %d side %d events %d/%d quads %d/%d\n",
                    g_case, side, g_counts[0], g_counts[1], g_nodeCounts[0], g_nodeCounts[1]);
            Fail("Hill edge scale, cache, clip or emission differs");
        }
        ++tests;
    }
    if (!g_edgeLoads || !g_edgeEvents[0] || !g_edgeEvents[1] || !g_edgeEvents[2]) Fail("Edge cases missed a path");
    printf("Hill edges: %d paired retail/C cases passed; leaf=%d count=%d clip=%d emit=%d\n",
           tests, g_edgeLoads, g_edgeEvents[0], g_edgeEvents[1], g_edgeEvents[2]);
}

int main(int argc, char **argv) {
    static const int pairs[] = {-3, -1, 0, 1, 2, 3, 4, 7};
    int nPairs, nSide;
    if (argc != 2) Fail("Usage: HILLBANDPROBE retail.exe");
    g_pRetail = MapRetail(argv[1]);
    Patch(0x0044acd0, GetMafLeaf); Patch(0x0044a870, PrepareResourceNode);
    Patch(0x00450580, AppendMappedQuadNode); Patch(0x0044bd40, EmitEdgeBlockQuads);
    for (g_case = 0; g_case < 32768; ++g_case) {
        nPairs = pairs[(g_case >> 10) & 7]; nSide = (g_case >> 2) & 1;
        for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            if (g_side) EmitHillBands(&g_view, nPairs, nSide);
            else ((void (__fastcall *)(struct TileView *, int, int))(g_pRetail + 0x0001c390))(&g_view, nPairs, nSide);
            g_counts[g_side] = g_count; g_nodeCounts[g_side] = g_emittedCount;
            memcpy(g_savedNodes[g_side], g_emitted, sizeof(g_emitted));
            g_savedBuckets[g_side] = g_bucket;
            memcpy(g_savedCorners[g_side], g_side ? (void *)g_aHillBandsCorners : g_pRetail + 0x000c5ce0, sizeof(g_aHillBandsCorners));
        }
        if (g_counts[0] != g_counts[1] || g_nodeCounts[0] != g_nodeCounts[1] ||
            memcmp(g_trace[0], g_trace[1], sizeof(g_trace[0])) ||
            memcmp(g_savedNodes[0], g_savedNodes[1], sizeof(g_savedNodes[0])) ||
            memcmp(g_savedBuckets, g_savedBuckets + 1, sizeof(g_bucket)) ||
            memcmp(g_savedCorners[0], g_savedCorners[1], sizeof(g_savedCorners[0]))) {
            fprintf(stderr, "Hill case %d pairs %d side %d events %d/%d quads %d/%d\n", g_case, nPairs, nSide, g_counts[0], g_counts[1], g_nodeCounts[0], g_nodeCounts[1]);
            Fail("Hill profile, culling, shade or emission differs");
        }
        ++g_tests;
    }
    if (!g_events[0] || !g_events[1] || !g_events[2] || !g_events[3]) Fail("Hill cases missed a render path");
    printf("Hill bands: %d paired retail/C cases passed; leaf=%d prepare=%d mapped=%d edge=%d\n", g_tests, g_events[0], g_events[1], g_events[2], g_events[3]);
    TestEdgeSprites();
    return 0;
}
