// Paired comparison of the five reconstructed render pool and quad procedures with the secondary
// image's copies. The secondary image is mapped privately; only those five procedures run, never its
// entry point, and no file is opened for writing. Every call either side makes outside itself goes
// to one substitute here: the secondary image's jump-table entries are redirected in its private
// copy, and verify.py compiles the probe's objects with the same callee names pointed here, then
// checks those objects against the normal ones. The secondary image's WorldToScreenCoord runs only
// under the alternative source shape that calls it; see ProbeWorldToScreenCoord.
#include "../../../tests/RETAIL.H"
#include "../../../src/RENDERREC.H"
#include "../../../src/DYNFRAME.H"

struct RenderNode *__fastcall PushOrderedHorizontalQuadNode(struct RenderNode *pTemplate, POINT *pCorners);
struct RenderNode *__fastcall PushRenderNodeSteps(struct RenderNode *pTemplate);
void __fastcall MapNodeToQuad(struct RenderNode *pNode, POINT *pCorner);
void __fastcall EmitRoadSurfaceBands(struct TileView *pView);
void __fastcall StepRenderNodeCel(struct RenderNode *pNode);
struct RenderNode *__fastcall SelectRoadLaneShape(struct TileView *pView, int nUnused, int nFirstWidth,
                                                  int nSecondWidth, int nColumn);

typedef struct RenderNode *(__fastcall *PushQuadFn)(struct RenderNode *, POINT *);
typedef struct RenderNode *(__fastcall *PushFn)(struct RenderNode *);
typedef void (__fastcall *MapFn)(struct RenderNode *, POINT *);
typedef void (__fastcall *ViewFn)(struct TileView *);
typedef void (__fastcall *NodeFn)(struct RenderNode *);
typedef void (__fastcall *ProjectFn)(int, int, DWORD, int *);

// The secondary image's procedures, the jump-table entries they call through and their data.
#define SECONDARY_ORDERED_QUAD 0x0046cc90
#define SECONDARY_NODE_STEPS 0x0046d1d0
#define SECONDARY_MAP_QUAD 0x0046c390
#define SECONDARY_SURFACE_BANDS 0x0044e870
#define SECONDARY_STEP_CEL 0x0041e150
#define SECONDARY_SELECT_SHAPE 0x0044eeb0
#define SECONDARY_PROJECT 0x0045a6a0
#define SECONDARY_BUILD_LIST_THUNK 0x00404a89
#define SECONDARY_RESERVE_THUNK 0x0040102d
#define SECONDARY_SOURCE_THUNK 0x00405902
#define SECONDARY_MAP_THUNK 0x004019c4
#define SECONDARY_COOKIE_THUNK 0x00402c98
#define SECONDARY_POOL_BASE 0x005ce844
#define SECONDARY_POOL_TAIL 0x005ce848
#define SECONDARY_POOL_CURSOR 0x005ce84c
#define SECONDARY_DEFAULT_TEMPLATE 0x00602300
#define SECONDARY_VIEW_HEIGHT 0x00591c08
#define SECONDARY_VIEW_WIDTH 0x00591c0c
#define SECONDARY_SCALE 0x00597c90
#define SECONDARY_CAMERA 0x00612820

// The secondary image reads its perspective table through an index clamped below this; retail's
// lookup has no clamp. Every case keeps its depths under it.
#define SCALE_ENTRIES 0x1c00

#define KINDS 5
#define EVENTS 4096
#define POOL_NODES 6
#define TEMPLATES 4
#define SLOTS 96
#define FRAMES 4

// The road band cases: BAND_CASES general ones, then the edge cases SetEdgeCase builds.
#define BAND_CASES 60000
#define EDGE_CASES 4800
// ROADSURFACE.C's overdraw at the road's two outer edges.
#define ROAD_EDGE_OVERDRAW 0x40000
// A traced node is six words for its selected shape, three for its slot, four for its source and six
// for its mapping, then the quad's eight corner words.
#define NODE_QUAD_EVENT 19

// This side's globals: the pool's and the default template, DISPCEL's; the view size, VIEWWIDTH's;
// the perspective table, PERSPECTIVE's; the render camera snapshot, LEVELRENDERCOMMON's, whose third
// and fourth words are the camera's X and Y.
struct RenderNode *g_pRenderPoolFirstEmptySlot;
struct RenderNode *g_pRenderPoolTailSlot;
struct RenderNode *g_pRenderPoolBase;
struct RenderNode *g_pDefaultRenderTemplate;
int g_nViewWidth, g_nViewHeight;
int g_anPerspectiveScale[SCALE_ENTRIES];
int g_anRenderCameraSnapshot[10];

struct Snapshot {
    DWORD dwResult, dwCursor, dwBase, dwTail;
    DWORD dwPool, dwTemplates, dwCorners, dwViews, dwSlots, dwFrames;
    int nEvents, anEvents[EVENTS];
};

static BYTE *g_ann;
static int g_side, g_kind, g_case;
static DWORD g_seed;
static struct Snapshot g_results[2];
static int g_anEvents[EVENTS], g_nEvents, g_capture;

static struct RenderNode g_pool[POOL_NODES + 2], g_templates[TEMPLATES], g_default, g_slots[SLOTS];
static POINT g_corners[4];
static struct TileView g_view, g_next, g_other;
static struct RoadTile g_tile, g_nextTile;
static struct DynamicFrame g_frames[FRAMES];

// What the case hands the procedure, and what the substitutes hand back.
static struct RenderNode *g_pArgNode;
static POINT *g_pArgCorners;
static DWORD g_dwPick;
static int g_nSelectCalls, g_nSlots, g_nSourceCalls, g_bSetTop, g_bDisturb, g_nTable = -1;
static POINT g_ptEdgeFar;
static int g_nEdgeFarEvent;
static DWORD *g_pSourceResult;

static int g_anCases[KINDS], g_nFlushes, g_nDefaults, g_nSwaps, g_nNullNodes, g_nBandRuns;
static int g_nBandNodes, g_nLastRows, g_nReversed, g_anBandShifts[3], g_nStepExponents;
static int g_nDisturbed, g_nEdgeCases, g_nEdgeFirst;

#define ANN(va) (g_ann + ((va) - 0x00400000))
#define ANN_NODE(va) (*(struct RenderNode **)ANN(va))
#define ANN_INT(va) (*(int *)ANN(va))

static DWORD Next(void)
{
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 17;
    g_seed ^= g_seed << 5;
    return g_seed;
}

static int Between(int nLow, int nHigh)
{
    return nLow + (int)(Next() % (DWORD)(nHigh - nLow + 1));
}

static void Scramble(void *pData, DWORD nSize)
{
    BYTE *p = (BYTE *)pData;
    while (nSize--) *p++ = (BYTE)(Next() >> 9);
}

static DWORD Hash(const void *pData, DWORD nSize)
{
    const BYTE *p = (const BYTE *)pData;
    DWORD dwValue = 5381;
    while (nSize--) dwValue = dwValue * 33 + *p++;
    return dwValue;
}

static void Event(int nValue)
{
    if (!g_capture) Fail("A substitute ran outside a case");
    if (g_nEvents == EVENTS) Fail("Render pool trace overflow");
    g_anEvents[g_nEvents++] = nValue;
}

static int Index(const void *p, const void *pBase, DWORD nSize, int nCount)
{
    DWORD dwOffset = (DWORD)((const BYTE *)p - (const BYTE *)pBase);
    if (!p) return -1;
    if (dwOffset >= nSize * nCount || dwOffset % nSize) return -2;
    return dwOffset / nSize;
}

// FlushRenderPool's one call, on both sides. The pool as handed over is part of the trace.
DWORD __fastcall ProbeBuildSceneRenderList(struct RenderNode *pFirst)
{
    Event(1);
    Event(Index(pFirst, g_pool, sizeof(g_pool[0]), POOL_NODES + 2));
    Event(Hash(g_pool, sizeof(g_pool)));
    return 0x5ce11e;
}

// SelectRoadLaneShape. Both sides must clear the unused second argument.
struct RenderNode *__fastcall ProbeSelectRoadLaneShape(struct TileView *pView, int nUnused, int nFirstWidth,
                                                       int nSecondWidth, int nColumn)
{
    Event(2);
    Event(pView == &g_view);
    Event(nUnused);
    Event(nFirstWidth);
    Event(nSecondWidth);
    Event(nColumn);
    return &g_templates[(g_dwPick >> (2 * (g_nSelectCalls++ % 16))) & 3];
}

// ReserveRenderPoolSlot: the next slot, a copy of the template whose shade the caller just set.
struct RenderNode *__fastcall ProbeReserveRenderPoolSlot(struct RenderNode *pTemplate)
{
    int nTemplate = Index(pTemplate, g_templates, sizeof(g_templates[0]), TEMPLATES);
    Event(3);
    Event(nTemplate);
    if (nTemplate < 0) Fail("A slot was reserved from something other than a selected shape");
    Event(pTemplate->dwPixc);
    if (g_nSlots == SLOTS) Fail("Too many slots reserved");
    g_slots[g_nSlots] = *pTemplate;
    return &g_slots[g_nSlots++];
}

// GetRenderNodeSource. For the road bands it hands back one of the frames, and in half the cases
// sets the frame's top row from the row, as the secondary image's unreferenced 0x0046d350 does.
DWORD *__fastcall ProbeGetRenderNodeSource(struct RenderNode *pNode, int nRow)
{
    struct DynamicFrame *pFrame;
    Event(4);
    if (g_kind == 4) {
        Event(pNode == g_pArgNode);
        Event(nRow);
        Event(pNode->nHeight);
        return g_pSourceResult;
    }
    Event(Index(pNode, g_slots, sizeof(g_slots[0]), SLOTS));
    Event(nRow);
    Event(pNode->nHeight);
    pFrame = &g_frames[g_nSourceCalls++ % FRAMES];
    if (g_bSetTop && nRow) {
        if (nRow >= pFrame->nHeight) nRow = pFrame->nHeight - 1;
        pFrame->nTop = (short)nRow;
    }
    return (DWORD *)pFrame;
}

// MapNodeToHorizontalQuad: the slot, its frame's rows and the quad are the band's output.
void __fastcall ProbeMapNodeToHorizontalQuad(struct RenderNode *pNode, POINT *pCorners)
{
    int nFrame = Index(pNode->pSource, g_frames, sizeof(g_frames[0]), FRAMES);
    int i;
    Event(5);
    Event(Index(pNode, g_slots, sizeof(g_slots[0]), SLOTS));
    Event(pNode->nHeight);
    Event(nFrame);
    if (nFrame >= 0) {
        Event(g_frames[nFrame].nTop);
        Event(g_frames[nFrame].nBottom);
    }
    for (i = 0; i < 4; ++i) {
        Event(pCorners[i].x);
        Event(pCorners[i].y);
    }
    if (g_side) {
        ++g_nBandNodes;
        g_nLastRows += nFrame >= 0 && g_frames[nFrame].nBottom == (short)(g_frames[nFrame].nHeight - 1);
    }
    if (g_bDisturb) {
        // Everything the procedure reads changes under it after each node, so the two sides must
        // also agree on what is read once on entry, what once per band and what at each lane.
        g_view.nWorldX += 7;
        g_view.nWorldY -= 3;
        g_view.nDepth += 1;
        g_view.nFarY += 0x4000;
        g_view.nFarLeftX -= 0x10000;
        g_next.nWorldX -= 5;
        g_next.nWorldY += 2;
        g_next.nDepth -= 2;
        g_next.nLaneScale += 0x100;
        g_other.nWorldX += 9;
        g_other.nWorldY -= 4;
        g_tile.nSeamLaneLeft += 3;
        g_tile.nLeftWidth += 1;
        g_tile.nRightWidth -= 1;
        g_tile.bLeftLanes ^= 1;
        g_tile.bEventFlags ^= 0x10;
        g_tile.bShape ^= 3;
        g_nextTile.bShape ^= 3;
        g_view.apNext[0] = g_view.apNext[0] == &g_next ? &g_other : &g_next;
        g_nViewWidth = ANN_INT(SECONDARY_VIEW_WIDTH) = g_nViewWidth ^ 0x40;
        g_nViewHeight = ANN_INT(SECONDARY_VIEW_HEIGHT) = g_nViewHeight ^ 8;
        g_anRenderCameraSnapshot[2] += 11;
        g_anRenderCameraSnapshot[3] -= 6;
        memcpy(ANN(SECONDARY_CAMERA), g_anRenderCameraSnapshot, sizeof(g_anRenderCameraSnapshot));
        if (g_side) ++g_nDisturbed;
    }
}

// WorldToScreenCoord. The road bands procedure carries its projection in place on both sides, so
// nothing calls this in the reconstruction as built. verify.py also compiles the source shape that
// calls WorldToScreenCoord, to measure it; under that shape only this side makes the call, which
// runs the secondary image's own WorldToScreenCoord on the secondary image's camera, view size and
// table, and checks the result against retail's formula.
void __fastcall ProbeWorldToScreenCoord(int nX, int nY, DWORD dwDepth, int *pPoint)
{
    DWORD dwIndex = (dwDepth & ~1UL) >> 1;
    if (!g_capture || g_kind != 3 || !g_side) Fail("Unexpected projection");
    if (dwIndex >= SCALE_ENTRIES) Fail("A case left the range the two perspective lookups share");
    ((ProjectFn)ANN(SECONDARY_PROJECT))(nX, nY, dwDepth, pPoint);
    if (pPoint[0] != (nX - g_anRenderCameraSnapshot[2]) * g_anPerspectiveScale[dwIndex] + VIEW_CENTER_X ||
        pPoint[1] != (g_anRenderCameraSnapshot[3] - nY) * g_anPerspectiveScale[dwIndex] + VIEW_HORIZON_Y) {
        Fail("The secondary WorldToScreenCoord differs from retail's formula");
    }
}

static void __fastcall IgnoreCookie(DWORD dwCookie) {}

static void Redirect(BYTE *p, void *pFunction)
{
    DWORD dwProtection;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &dwProtection)) Fail("Cannot redirect a procedure");
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pFunction - (DWORD)(p + 5);
    VirtualProtect(p, 5, dwProtection, &dwProtection);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

static void RedirectJump(DWORD dwAddress, DWORD dwTarget, void *pFunction)
{
    BYTE *p = ANN(dwAddress);
    if (p[0] != 0xe9 || dwAddress + 5 + *(int *)(p + 1) != dwTarget) Fail("Secondary jump-table entry differs");
    Redirect(p, pFunction);
}

static void SetPool(struct RenderNode *pBase, struct RenderNode *pTail, struct RenderNode *pCursor)
{
    g_pRenderPoolBase = ANN_NODE(SECONDARY_POOL_BASE) = pBase;
    g_pRenderPoolTailSlot = ANN_NODE(SECONDARY_POOL_TAIL) = pTail;
    g_pRenderPoolFirstEmptySlot = ANN_NODE(SECONDARY_POOL_CURSOR) = pCursor;
    g_pDefaultRenderTemplate = ANN_NODE(SECONDARY_DEFAULT_TEMPLATE) = &g_default;
}

static void SetCorners(void)
{
    static const int anSmall[] = {-0x20000, -0x10000, -1, 0, 1, 0x10000, 0x20000, 0x7fffffff};
    int nMode = Next() % 6, i;
    for (i = 0; i < 4; ++i) {
        switch (nMode) {
        case 0:
            g_corners[i].x = Next();
            g_corners[i].y = Next();
            break;
        case 1:
            g_corners[i].x = anSmall[Next() % 8];
            g_corners[i].y = anSmall[Next() % 8];
            break;
        default:
            g_corners[i].x = Between(-64 << 16, 704 << 16);
            g_corners[i].y = Between(0, 480 << 16);
            break;
        }
    }
    // Level edges, and edges one unit apart either way: the orderings the flags and exchanges test.
    if (nMode == 3) g_corners[3].y = g_corners[0].y + Between(-1, 1);
    if (nMode == 4) g_corners[1].x = g_corners[0].x + Between(-1, 1);
    if (nMode == 5) g_corners[2].x = g_corners[3].x + Between(-1, 1);
}

static void SetupPoolCase(void)
{
    struct RenderNode *pBase = g_pool + 1, *pTail, *pCursor;
    Scramble(g_pool, sizeof(g_pool));
    Scramble(g_templates, sizeof(g_templates));
    Scramble(&g_default, sizeof(g_default));
    switch (g_case % 6) {
    case 0:  // room left
        pTail = pBase + POOL_NODES - 1;
        pCursor = pBase + Next() % (POOL_NODES - 1);
        break;
    case 1:  // the last slot is still usable
        pTail = pBase + POOL_NODES - 1;
        pCursor = pTail;
        break;
    case 2:  // one past the last slot: flush and rewind
        pTail = pBase + POOL_NODES - 1;
        pCursor = pTail + 1;
        break;
    case 3:  // well past a short pool's last slot
        pTail = pBase + 2;
        pCursor = pBase + 4 + Next() % 2;
        break;
    case 4:  // past the last slot but at the base: an empty pool is not flushed
        pTail = pBase - 1;
        pCursor = pBase;
        break;
    default:
        pTail = pBase + Next() % POOL_NODES;
        pCursor = pBase + Next() % (POOL_NODES + 1);
        break;
    }
    SetPool(pBase, pTail, pCursor);
    g_pArgNode = (g_case / 6) % 5 == 4 ? 0 : &g_templates[Next() % TEMPLATES];
    // Every pair of size exponents, over the pool states.
    g_templates[0].nWidth = g_templates[1].nWidth = g_templates[2].nWidth = g_templates[3].nWidth =
        g_default.nWidth = (Next() & ~31) | ((g_case / 6) % 32);
    g_templates[0].nHeight = g_templates[1].nHeight = g_templates[2].nHeight = g_templates[3].nHeight =
        g_default.nHeight = (Next() & ~31) | ((g_case / 192) % 32);
    SetCorners();
    g_pArgCorners = g_corners;
}

static void SetupMapCase(void)
{
    int nVariant = (g_case / 1024) % 8;
    Scramble(g_pool, sizeof(g_pool));
    SetCorners();
    g_pArgNode = &g_pool[1];
    g_pArgNode->nWidth = (Next() & ~31) | (g_case % 32);
    g_pArgNode->nHeight = (Next() & ~31) | ((g_case / 32) % 32);
    g_pArgCorners = g_corners;
    if (nVariant == 6) g_pArgNode = 0;
    if (nVariant == 7) {
        // The node's own quad as the corners.
        memcpy(g_pArgNode->aCorners, g_corners, sizeof(g_corners));
        g_pArgCorners = (POINT *)g_pArgNode->aCorners;
    }
}

static void SetTable(int nTable)
{
    int *pSecondary = (int *)ANN(SECONDARY_SCALE);
    int i;
    if (nTable == g_nTable) return;
    g_nTable = nTable;
    for (i = 0; i < SCALE_ENTRIES; ++i) {
        switch (nTable) {
        case 0: g_anPerspectiveScale[i] = 2200000 / (i + 1); break;
        case 1: g_anPerspectiveScale[i] = 0x800000 / (i + 16); break;
        default: g_anPerspectiveScale[i] = (i * 2654435761UL >> 17) - 0x2000; break;
        }
        pSecondary[i] = g_anPerspectiveScale[i];
    }
}

// A lane quad is emitted when corner 0 is left of the view's right edge and corner 1 right of zero,
// or when corners 3 and 2 are. Each edge case puts one of those four corners of the first quad on its
// limit or one step either side of it, with the quad's other pair off the screen on the same side, so
// that the one comparison decides. Half test it in the lane loop and half where the last lane is
// emitted. The far edge is the view's own. The near edge is placed through the camera, and the table
// entry that projects it is set to one unit or one pixel a step.
static void SetEdgeCase(int nCase)
{
    int nCorner = nCase % 4;
    int nOffset = (nCase / 4) % 3 - 1;
    int bLast = (nCase / 12) % 2;
    int bFlip = (nCase / 24) % 2;
    int nScale = (nCase / 48) % 2 ? 0x10000 : 1;
    // Pair 0 is corners 0 and 1, pair 1 corners 3 and 2. A reversed tile gives pair 0 the near edge.
    int nNear = !bFlip;
    int anEdge[2], anStep[2], anUnit[2];
    int nPair, nValue, nShift, nDepth, nIndex, nWorldX;

    g_tile.bEventFlags = (BYTE)((g_tile.bEventFlags & ~0x10) | (bFlip ? 0x10 : 0));
    g_tile.bLeftLanes = (BYTE)(bLast ? 1 : Between(1, 4));
    g_tile.bRightLanes = (BYTE)(bLast ? 0 : Between(1, 4));
    g_next.nDepth = Between(0x150, 0x900);
    g_view.nDepth = g_next.nDepth - Between(0, 0x300);
    g_view.nFarY = Between(0, (g_nViewHeight << 16) - 1);
    anStep[!nNear] = Between(1, 0x200000);
    anUnit[!nNear] = 1;
    anStep[nNear] = nScale * 250;
    anUnit[nNear] = nScale;
    for (nPair = 0; nPair < 2; ++nPair) {
        // The tested corner lies nOffset steps from its limit; the other pair's lies on or past its own.
        if (nPair == nCorner / 2) nValue = nOffset;
        else nValue = nCorner & 1 ? -Between(0, 64) : Between(0, 64);
        nValue *= anUnit[nPair];
        if (nCorner & 1) anEdge[nPair] = nValue - anStep[nPair] - (bLast ? ROAD_EDGE_OVERDRAW : 0);
        else anEdge[nPair] = VIEW_RIGHT_X + nValue + ROAD_EDGE_OVERDRAW;
    }
    g_view.nFarLeftX = anEdge[!nNear];
    g_next.nLaneScale = anStep[!nNear];
    // Where the first quad's far left corner is traced, and what it holds: corner 0, or 3 when reversed.
    g_ptEdgeFar.x = g_view.nFarLeftX - ROAD_EDGE_OVERDRAW;
    g_ptEdgeFar.y = g_view.nFarY & VIEW_GRID_MASK;
    g_nEdgeFarEvent = NODE_QUAD_EVENT + (bFlip ? 6 : 0);
    nShift = g_next.nDepth >= STRIP_LOD_FAR_DEPTH ? 1 : (g_next.nDepth < STRIP_LOD_MID_DEPTH) + 2;
    nDepth = g_next.nDepth - (0x100 >> nShift);
    nIndex = PERSPECTIVE_INDEX(nDepth);
    g_anPerspectiveScale[nIndex] = ((int *)ANN(SECONDARY_SCALE))[nIndex] = nScale;
    g_nTable = -1;
    nWorldX = (g_next.nWorldX - g_view.nWorldX) * (nDepth - g_view.nDepth) / 256 + g_tile.nSeamLaneLeft + g_view.nWorldX;
    g_anRenderCameraSnapshot[2] = nWorldX - (anEdge[nNear] - VIEW_CENTER_X) / nScale;
    memcpy(ANN(SECONDARY_CAMERA), g_anRenderCameraSnapshot, sizeof(g_anRenderCameraSnapshot));
}

static void SetupBandsCase(void)
{
    static const int anWidths[] = {320, 640, 321, 512};
    static const int anViewHeights[] = {200, 240, 480, 96};
    static const int anCelHeights[] = {(int)0x80000006, (int)0x80000007, (int)0x80000005, (int)0x80000008,
                                       64, 128, 0x1ff, 37, 0, (int)0xffffffff, (int)0x80000000, 3};
    int nNextDepth, nViewDepth, nScale, nCel, i;
    Scramble(&g_view, sizeof(g_view));
    Scramble(&g_next, sizeof(g_next));
    Scramble(&g_tile, sizeof(g_tile));
    Scramble(&g_nextTile, sizeof(g_nextTile));
    Scramble(g_templates, sizeof(g_templates));
    memset(g_slots, 0xa5, sizeof(g_slots));
    Scramble(g_frames, sizeof(g_frames));
    Scramble(g_anRenderCameraSnapshot, sizeof(g_anRenderCameraSnapshot));
    SetTable((g_case / 97) % 3);
    g_nViewWidth = ANN_INT(SECONDARY_VIEW_WIDTH) = anWidths[Next() % 4];
    g_nViewHeight = ANN_INT(SECONDARY_VIEW_HEIGHT) = anViewHeights[Next() % 4];

    switch (g_case % 12) {
    case 0:  // anywhere the two lookups share
        nNextDepth = Between(0x100, 0x2fff);
        break;
    case 1:  // around the far band threshold
        nNextDepth = STRIP_LOD_FAR_DEPTH + Between(-1, 1);
        break;
    case 2:  // around the middle band threshold
        nNextDepth = STRIP_LOD_MID_DEPTH + Between(-1, 1);
        break;
    case 3:  // the first band's near edge at the clip depth, and one unit either side
        nNextDepth = 0xd2 + 0x20 + Between(-1, 1);
        break;
    case 4:  // nothing in front of the clip depth
        nNextDepth = Between(-0x200, 0xd2 + 0x1f);
        break;
    case 5:  // the clip depth falls inside the tile
        nNextDepth = Between(0xd2 + 0x20, STRIP_LOD_MID_DEPTH - 1);
        break;
    default:
        nNextDepth = Between(0x150, 0x900);
        break;
    }
    nViewDepth = nNextDepth - 0x100;
    if (Next() % 8 == 0) nViewDepth = nNextDepth - Between(0, 0x300);
    g_view.apNext[0] = &g_next;
    g_view.pTile = &g_tile;
    g_next.pTile = &g_nextTile;
    g_view.nDepth = nViewDepth;
    g_next.nDepth = nNextDepth;
    g_view.nWorldX = Between(-3000, 3000);
    g_view.nWorldY = Between(-300, 300);
    g_next.nWorldX = g_view.nWorldX + Between(-600, 600);
    g_next.nWorldY = g_view.nWorldY + Between(-120, 120);
    g_tile.nSeamLaneLeft = Between(-1500, 200);
    g_anRenderCameraSnapshot[2] = g_view.nWorldX + Between(-800, 800);
    g_anRenderCameraSnapshot[3] = g_view.nWorldY + Between(-60, 260);
    memcpy(ANN(SECONDARY_CAMERA), g_anRenderCameraSnapshot, sizeof(g_anRenderCameraSnapshot));

    // The far edge the view already holds: where the next view projects, or anywhere, or at the
    // screen's bottom row and a quarter pixel either side of it.
    nScale = g_anPerspectiveScale[((nNextDepth & 0x3ffe) >> 1) % SCALE_ENTRIES];
    g_next.nLaneScale = nScale * 250;
    g_view.nFarLeftX = (g_next.nWorldX + g_tile.nSeamLaneLeft - g_anRenderCameraSnapshot[2]) * nScale + VIEW_CENTER_X;
    g_view.nFarY = (g_anRenderCameraSnapshot[3] - g_next.nWorldY) * nScale + VIEW_HORIZON_Y;
    switch (Next() % 8) {
    case 0:
        g_view.nFarLeftX = Between(-200 << 16, 800 << 16);
        g_view.nFarY = Between(0, 500 << 16);
        g_next.nLaneScale = Between(-0x100000, 0x400000);
        break;
    case 1:
        g_view.nFarY = VIEW_BOTTOM_Y + Between(-2, 2) * 0x2000;
        break;
    case 2:
        g_view.nFarY = Between(40 << 16, 100 << 16);
        break;
    }

    g_tile.bLeftLanes = (BYTE)(Next() % 5);
    g_tile.bRightLanes = (BYTE)(Next() % 5);
    g_tile.nLeftWidth = Next();
    g_tile.nRightWidth = Next();
    g_tile.bEventFlags = (BYTE)((Next() & ~0x10) | (g_case & 1 ? 0x10 : 0));
    g_tile.bShape = (BYTE)(Next() % 3 ? Next() % 5 : 3);
    g_nextTile.bShape = (BYTE)(Next() % 3 ? Next() % 5 : 3);

    // The lane cels: one height, as the game's are, or a different one per shape, which shows
    // where each band's row count comes from.
    nCel = Next() % 12;
    for (i = 0; i < TEMPLATES; ++i) {
        g_templates[i].nHeight = anCelHeights[(g_case / 12) % 3 ? nCel : Next() % 12];
    }
    for (i = 0; i < FRAMES; ++i) {
        g_frames[i].nTop = (short)(Next() % 4 ? Between(0, 200) : Between(0x7fc0, 0x7fff));
        g_frames[i].nHeight = Next() % 4 ? 1 << Between(0, 9) : Between(-2, 0x9000);
    }
    if (g_case >= BAND_CASES) SetEdgeCase(g_case - BAND_CASES);
    g_other = g_next;
    g_other.nWorldX += Between(-200, 200);
    g_other.nWorldY += Between(-60, 60);
    g_dwPick = Next();
    g_bSetTop = (g_case / 2) & 1;
    g_bDisturb = (g_case / 4) % 4 == 3;
    g_pArgNode = 0;
}

static void SetupStepCase(void)
{
    static const int anHeights[] = {0, 1, 2, 0x1ff, 0x200, 0x201, 0x7fffffff, (int)0x80000000, (int)0x80000001,
                                    (int)0x80000006, (int)0xffffffff, (int)0xffffffe0, (int)0xffffffe1, 64, 65, 0x400};
    Scramble(g_pool, sizeof(g_pool));
    g_pArgNode = &g_pool[1];
    g_pArgNode->nHeight = g_case < 16 ? anHeights[g_case] : (int)(Next() >> (Next() % 32)) * (g_case & 1 ? -1 : 1);
    g_pSourceResult = (DWORD *)&g_frames[Next() % FRAMES];
}

static void Run(struct Snapshot *pSnapshot)
{
    DWORD dwResult = 0xdeadbeef;
    struct RenderNode **ppCursor = g_side ? &g_pRenderPoolFirstEmptySlot : &ANN_NODE(SECONDARY_POOL_CURSOR);
    struct RenderNode **ppBase = g_side ? &g_pRenderPoolBase : &ANN_NODE(SECONDARY_POOL_BASE);
    struct RenderNode **ppTail = g_side ? &g_pRenderPoolTailSlot : &ANN_NODE(SECONDARY_POOL_TAIL);
    g_seed = 0x9e3779b9 * (g_kind + 1) + 0x85ebca6b * (g_case + 1);
    if (!g_seed) g_seed = 1;
    memset(g_anEvents, 0, sizeof(g_anEvents));
    g_nEvents = g_nSelectCalls = g_nSlots = g_nSourceCalls = 0;
    SetPool(g_pool + 1, g_pool + POOL_NODES, g_pool + 1);
    switch (g_kind) {
    case 0: case 1: SetupPoolCase(); break;
    case 2: SetupMapCase(); break;
    case 3: SetupBandsCase(); break;
    default: SetupStepCase(); break;
    }
    g_capture = 1;
    switch (g_kind) {
    case 0:
        dwResult = (DWORD)(g_side ? PushOrderedHorizontalQuadNode(g_pArgNode, g_pArgCorners)
                                  : ((PushQuadFn)ANN(SECONDARY_ORDERED_QUAD))(g_pArgNode, g_pArgCorners));
        break;
    case 1:
        dwResult = (DWORD)(g_side ? PushRenderNodeSteps(g_pArgNode)
                                  : ((PushFn)ANN(SECONDARY_NODE_STEPS))(g_pArgNode));
        break;
    case 2:
        if (g_side) MapNodeToQuad(g_pArgNode, g_pArgCorners);
        else ((MapFn)ANN(SECONDARY_MAP_QUAD))(g_pArgNode, g_pArgCorners);
        break;
    case 3:
        if (g_side) EmitRoadSurfaceBands(&g_view);
        else ((ViewFn)ANN(SECONDARY_SURFACE_BANDS))(&g_view);
        break;
    default:
        if (g_side) StepRenderNodeCel(g_pArgNode);
        else ((NodeFn)ANN(SECONDARY_STEP_CEL))(g_pArgNode);
        break;
    }
    g_capture = 0;
    memset(pSnapshot, 0, sizeof(*pSnapshot));
    pSnapshot->dwResult = dwResult;
    pSnapshot->dwCursor = (DWORD)*ppCursor;
    pSnapshot->dwBase = (DWORD)*ppBase;
    pSnapshot->dwTail = (DWORD)*ppTail;
    pSnapshot->dwPool = Hash(g_pool, sizeof(g_pool));
    pSnapshot->dwTemplates = Hash(g_templates, sizeof(g_templates)) ^ Hash(&g_default, sizeof(g_default));
    pSnapshot->dwCorners = Hash(g_corners, sizeof(g_corners));
    pSnapshot->dwViews = Hash(&g_view, sizeof(g_view)) ^ Hash(&g_next, sizeof(g_next)) * 3 ^
                         Hash(&g_tile, sizeof(g_tile)) * 5 ^ Hash(&g_nextTile, sizeof(g_nextTile)) * 7 ^
                         Hash(&g_other, sizeof(g_other)) * 11;
    pSnapshot->dwSlots = Hash(g_slots, sizeof(g_slots));
    pSnapshot->dwFrames = Hash(g_frames, sizeof(g_frames));
    pSnapshot->nEvents = g_nEvents;
    memcpy(pSnapshot->anEvents, g_anEvents, sizeof(g_anEvents));
}

// What each case exercised, counted on this side's run.
static void Tally(void)
{
    struct RenderNode *pNode = (struct RenderNode *)g_results[1].dwResult;
    ++g_anCases[g_kind];
    switch (g_kind) {
    case 0:
        g_nSwaps += pNode->bFlipY;
    case 1:
        g_nFlushes += g_results[1].nEvents != 0;
        g_nDefaults += !g_pArgNode;
        break;
    case 2:
        g_nNullNodes += !g_pArgNode;
        break;
    case 3:
        if (g_results[1].nEvents) {
            ++g_nBandRuns;
            g_nReversed += (g_tile.bEventFlags & 0x10) != 0;
            ++g_anBandShifts[g_next.nDepth >= STRIP_LOD_FAR_DEPTH ? 0 : g_next.nDepth >= STRIP_LOD_MID_DEPTH ? 1 : 2];
        }
        if (g_case >= BAND_CASES) {
            // The first quad was emitted when the trace opens with a quad at the view's own far corner.
            ++g_nEdgeCases;
            g_nEdgeFirst += g_results[1].nEvents && g_results[1].anEvents[g_nEdgeFarEvent] == g_ptEdgeFar.x &&
                            g_results[1].anEvents[g_nEdgeFarEvent + 1] == g_ptEdgeFar.y;
        }
        break;
    default:
        g_nStepExponents += g_pArgNode->nHeight < 0;
        break;
    }
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *p)
{
    fprintf(stderr, "Render pool probe crash: side=%d kind=%d case=%d pc=%p code=%lx\n",
            g_side, g_kind, g_case, p->ExceptionRecord->ExceptionAddress, p->ExceptionRecord->ExceptionCode);
    ExitProcess(3);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    static const int anCounts[KINDS] = {36864, 36864, 16384, BAND_CASES + EDGE_CASES, 4096};
    static const BYTE abSelect[] = {0x55, 0x8b, 0xec, 0x57, 0x8b, 0x79, 0x0c, 0xf6};
    static const BYTE abBands[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x74, 0xa1};
    static const BYTE abStep[] = {0x56, 0x8b, 0xf1, 0x8b, 0x4e, 0x40, 0x83, 0xe9};
    static const BYTE abQuad[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x14, 0x53, 0x8b};
    static const BYTE abMap[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x14, 0x56, 0x8b};
    int i;
    if (argc != 2) Fail("Usage: RENDERPOOLPROBE anniversary.exe");
    SetUnhandledExceptionFilter(Crash);
    g_ann = MapTestImage(argv[1], 0);
    if (memcmp(ANN(SECONDARY_SELECT_SHAPE), abSelect, sizeof(abSelect)) ||
        memcmp(ANN(SECONDARY_SURFACE_BANDS), abBands, sizeof(abBands)) ||
        memcmp(ANN(SECONDARY_STEP_CEL), abStep, sizeof(abStep)) ||
        memcmp(ANN(SECONDARY_ORDERED_QUAD), abQuad, sizeof(abQuad)) ||
        memcmp(ANN(SECONDARY_MAP_QUAD), abMap, sizeof(abMap)) ||
        *(WORD *)ANN(SECONDARY_NODE_STEPS) != 0x158b ||
        *(BYTE **)ANN(SECONDARY_NODE_STEPS + 2) != ANN(SECONDARY_POOL_CURSOR)) {
        Fail("Secondary render pool procedures differ");
    }
    RedirectJump(SECONDARY_BUILD_LIST_THUNK, 0x004227f0, ProbeBuildSceneRenderList);
    RedirectJump(SECONDARY_RESERVE_THUNK, 0x0046c800, ProbeReserveRenderPoolSlot);
    RedirectJump(SECONDARY_SOURCE_THUNK, 0x0046d380, ProbeGetRenderNodeSource);
    RedirectJump(SECONDARY_MAP_THUNK, 0x0046c4d0, ProbeMapNodeToHorizontalQuad);
    RedirectJump(SECONDARY_COOKIE_THUNK, 0x0048851c, IgnoreCookie);
    // SelectRoadLaneShape shares its caller's module, so both callers reach it directly: the
    // secondary procedure and this side's are entered through the same substitute.
    Redirect(ANN(SECONDARY_SELECT_SHAPE), ProbeSelectRoadLaneShape);
    Redirect((BYTE *)SelectRoadLaneShape, ProbeSelectRoadLaneShape);
    for (g_kind = 0; g_kind < KINDS; ++g_kind) {
        for (g_case = 0; g_case < anCounts[g_kind]; ++g_case) {
            g_side = 0; Run(g_results);
            g_side = 1; Run(g_results + 1);
            if (memcmp(g_results, g_results + 1, sizeof(*g_results))) {
                fprintf(stderr, "Render pool mismatch kind=%d case=%d result=%lx/%lx cursor=%lx/%lx pool=%lx/%lx "
                        "templates=%lx/%lx corners=%lx/%lx views=%lx/%lx slots=%lx/%lx frames=%lx/%lx events=%d/%d\n",
                        g_kind, g_case, g_results[0].dwResult, g_results[1].dwResult,
                        g_results[0].dwCursor, g_results[1].dwCursor, g_results[0].dwPool, g_results[1].dwPool,
                        g_results[0].dwTemplates, g_results[1].dwTemplates,
                        g_results[0].dwCorners, g_results[1].dwCorners, g_results[0].dwViews, g_results[1].dwViews,
                        g_results[0].dwSlots, g_results[1].dwSlots, g_results[0].dwFrames, g_results[1].dwFrames,
                        g_results[0].nEvents, g_results[1].nEvents);
                for (i = 0; i < g_results[0].nEvents && i < g_results[1].nEvents; ++i) {
                    if (g_results[0].anEvents[i] != g_results[1].anEvents[i]) {
                        fprintf(stderr, "First event difference at %d: %d / %d\n", i,
                                g_results[0].anEvents[i], g_results[1].anEvents[i]);
                        break;
                    }
                }
                Fail("Secondary binary and render pool hypothesis disagree");
            }
            Tally();
        }
    }
    printf("PASS: %d paired secondary/render pool cases. Ordered quad %d and node steps %d (%d flushes, "
           "%d default templates, %d exchanged quads); quad mapper %d (%d null nodes); road bands %d "
           "(%d emitting: %d in two bands, %d in four, %d in eight; %d reversed, %d nodes, %d on a frame's "
           "last row, %d with every input changed after them; %d edge cases, %d emitting their first quad); "
           "cel step %d (%d exponent heights).\n",
           g_anCases[0] + g_anCases[1] + g_anCases[2] + g_anCases[3] + g_anCases[4],
           g_anCases[0], g_anCases[1], g_nFlushes, g_nDefaults, g_nSwaps, g_anCases[2], g_nNullNodes,
           g_anCases[3], g_nBandRuns, g_anBandShifts[0], g_anBandShifts[1], g_anBandShifts[2], g_nReversed,
           g_nBandNodes, g_nLastRows, g_nDisturbed, g_nEdgeCases, g_nEdgeFirst, g_anCases[4], g_nStepExponents);
    return 0;
}
