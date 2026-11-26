// Paired comparison of the reconstructed course-tree builders with the secondary image's copies at
// 0x0045ebf0..0x0045f3b9. The secondary image is mapped privately and only those procedures and its
// copy of SetSegmentLaneCounts run. Allocation is the one shared test substitute: the secondary's
// PoolAlloc thunk is redirected to it, and verify.py compiles the probe's COURSETREE object with that
// name pointed here, then checks that object against the normal one. The secondary's memcpy thunk goes
// to this program's runtime, because the image's own runtime is never initialized.
#define RR_DISPLAY_RECORDS
#define RR_TRACK_CHUNKS_ONLY
#include "../../../tests/RETAIL.H"
#include "../../../src/DISPLIST.H"
#include "../../../src/TRACKREC.H"

struct CourseTerminatorNode {
    int nType;
    DWORD dwFlags;
};
extern struct CourseTerminatorNode g_BranchStartNode, g_BranchEndNode;

void __fastcall InsertCourseSplit(struct TileNode *pNode);
void __fastcall InsertCourseMerge(struct TileNode *pNode);
struct TileNode *__fastcall NewForkNode(int nType);
struct CourseSegment *__fastcall NewCourseSegment(int nLength, struct PathChunk *pPath, struct LaneChunk *pLanes,
                                                  struct ResidencyChunk *pResidency, struct SceneryChunk *pScenery,
                                                  struct TileTypeChunk *pTileType, struct ShoulderChunk *pShoulders,
                                                  struct EventChunk *pEvents, struct HazardChunk *pHazards);
struct TileNode *__fastcall NewSegmentNode(struct CourseSegment *pSegment);
void __fastcall SetSegmentEndCurve(struct TileNode *pNode, int nTiles, signed char bCurve);
void __fastcall SetSegmentCurve(struct TileNode *pNode, int nUnused, signed char bCurve);
struct CourseSegment *__fastcall CloneCourseSegment(struct CourseSegment *pSource);
int __fastcall GetPathTileCount(struct PathChunk *pPath);
BYTE __fastcall IsPathChunk(struct PathChunk *pPath);

// The curve is passed as a full stack word, so the cases can put other bits above its low byte.
typedef void (__fastcall *BuildFn)(struct TileNode *);
typedef struct TileNode *(__fastcall *ForkFn)(int);
typedef struct CourseSegment *(__fastcall *SegmentFn)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD);
typedef struct TileNode *(__fastcall *RoadFn)(struct CourseSegment *);
typedef void (__fastcall *CurveFn)(struct TileNode *, int, DWORD);
typedef struct CourseSegment *(__fastcall *CloneFn)(struct CourseSegment *);
typedef int (__fastcall *CountFn)(DWORD *);
typedef BYTE (__fastcall *TagFn)(DWORD *);

#define SECONDARY_SPLIT 0x0045ebf0
#define SECONDARY_MERGE 0x0045ed30
#define SECONDARY_FORK_NODE 0x0045f050
#define SECONDARY_SEGMENT 0x0045f0b0
#define SECONDARY_ROAD_NODE 0x0045f130
#define SECONDARY_END_CURVE 0x0045f1b0
#define SECONDARY_CURVE 0x0045f200
#define SECONDARY_CLONE 0x0045f250
#define SECONDARY_TILE_COUNT 0x0045f320
#define SECONDARY_IS_PATH 0x0045f3b0
#define SECONDARY_POOLALLOC_THUNK 0x00404d36
#define SECONDARY_MEMCPY_THUNK 0x00405006
#define SECONDARY_START_NODE 0x005a2914
#define SECONDARY_END_NODE 0x005a291c
#define AT(address) (g_ann + (address) - 0x00400000)
#define FN(type, address, ours) (g_side ? (type)(ours) : (type)AT(address))

#define TAG_RPTH 0x52505448
#define TAG_RLAN 0x524c414e
#define TAG_RSLD 0x52534c44
#define TAG_RHZD 0x52485a44
#define WORLD_DWORDS 0x800
#define ARENA_DWORDS 0x800
#define MAX_ALLOCS 24
#define NO_CHUNK 0xffffffff
#define TOKEN_START 0xc0de0003
#define TOKEN_END 0xc0de0004
#define KINDS 10
#define SCENARIOS 13
#define VARIANTS 28
#define FAILS 15

struct Snapshot {
    DWORD dwResult;
    int nAllocCalls;
    DWORD adwAllocSizes[MAX_ALLOCS];
    DWORD dwArenaUsed;
    DWORD adwWorld[WORLD_DWORDS];
    DWORD adwArena[ARENA_DWORDS];
};

// Defined here for the retail functions in the same object, which no case runs.
int g_nSegmentNodeVisits, g_nLastCourseSegmentIndex;
struct SegmentChunk *g_pCourseSgsChunk;
struct NodChunk *g_pCourseNodChunk;

static BYTE *g_ann;
static DWORD g_adwWorld[WORLD_DWORDS], g_adwArena[ARENA_DWORDS];
static DWORD g_worldUsed, g_arenaUsed, g_seed;
static DWORD g_adwAllocSizes[MAX_ALLOCS];
static int g_allocCalls, g_failAt, g_capture;
static BYTE g_fill;
static int g_side, g_kind, g_case, g_cases;
static int g_failures, g_planted[2], g_kindCases[KINDS], g_walks[3];
static struct Snapshot g_results[2];
// The arguments of the case, set by Build for both sides.
static struct TileNode *g_pNode;
static struct CourseSegment *g_pSegment;
static DWORD *g_pChunk;
static DWORD g_adwArg[9];

void __fastcall ScanResidencyBankSizes(struct ResidencyChunk *pChunk, DWORD *pBankSizes, DWORD *pScratchSize)
{
    Fail("A tree builder reached the residency scan");
}

void __fastcall StoreMafStreamSizes(DWORD *pBankSizes, DWORD dwScratchSize)
{
    Fail("A tree builder reached the MAF stream sizes");
}

// Blocks are handed out in call order with an untouched gap after each, filled as the case asks:
// zero as the game's allocator does, or a pattern that shows which bytes a procedure leaves alone.
DWORD *__fastcall ProbePoolAlloc(unsigned int nBytes)
{
    int nCall = g_allocCalls++;
    BYTE *p;
    if (!g_capture) Fail("Unexpected allocation");
    if (nCall >= MAX_ALLOCS) Fail("Too many allocations");
    g_adwAllocSizes[nCall] = nBytes;
    if (nCall == g_failAt) return 0;
    if (nBytes > sizeof(g_adwArena) || g_arenaUsed + nBytes + 8 > sizeof(g_adwArena)) Fail("Test arena overflow");
    p = (BYTE *)g_adwArena + g_arenaUsed;
    memset(p, g_fill, nBytes);
    g_arenaUsed = (g_arenaUsed + nBytes + 8 + 3) & ~3;
    return (DWORD *)p;
}

static void Patch(DWORD address, void *pFunction)
{
    BYTE *p = AT(address);
    if (p[0] != 0xe9) Fail("A secondary call thunk is not a jump");
    *(DWORD *)(p + 1) = (DWORD)pFunction - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

static DWORD Rand(void)
{
    g_seed = g_seed * 1664525 + 1013904223;
    return g_seed >> 8;
}

static DWORD Rand32(void)
{
    DWORD dwHigh = Rand() << 16;
    return dwHigh ^ Rand();
}

static void *Carve(DWORD nBytes)
{
    BYTE *p = (BYTE *)g_adwWorld + g_worldUsed;
    DWORD i;
    if (g_worldUsed + nBytes + 8 > sizeof(g_adwWorld)) Fail("Test world overflow");
    for (i = 0; i < nBytes; ++i) p[i] = (BYTE)Rand();
    g_worldUsed = (g_worldUsed + nBytes + 8 + 3) & ~3;
    return p;
}

static DWORD *Chunk(DWORD dwTag, DWORD nSize, int nCount)
{
    DWORD *p = (DWORD *)Carve(nSize < 12 ? 12 : nSize);
    p[0] = dwTag;
    p[1] = nSize;
    p[2] = nCount;
    return p;
}

static DWORD *Path(int nTiles, DWORD nExtra)
{
    return Chunk(TAG_RPTH, 0x10 + 2 * (nTiles > 0 ? nTiles : 0) + nExtra, nTiles);
}

static struct CourseSegment *Segment(int nTiles, DWORD nExtra, int nLaneRuns, DWORD nShoulderSize,
                                     DWORD nHazardSize, DWORD dwMask)
{
    struct CourseSegment *p = (struct CourseSegment *)Carve(sizeof(struct CourseSegment));
    p->nLength = nTiles;
    p->pPath = Path(nTiles, nExtra);
    p->pScenery = dwMask & 1 ? Carve(16) : 0;
    p->pResidency = dwMask & 2 ? Carve(16) : 0;
    p->pTileType = dwMask & 4 ? Carve(16) : 0;
    p->pShoulders = nShoulderSize != NO_CHUNK ? Chunk(TAG_RSLD, nShoulderSize, 1) : 0;
    p->pLanes = nLaneRuns >= 0 ? Chunk(TAG_RLAN, 0x10 + sizeof(struct LaneRecord) * nLaneRuns, nLaneRuns) : 0;
    p->pHazards = nHazardSize != NO_CHUNK ? Chunk(TAG_RHZD, nHazardSize, 2) : 0;
    p->pFork = dwMask & 8 ? (struct TileNode *)Carve(16) : 0;
    p->pEvents = dwMask & 16 ? Carve(16) : 0;
    if (!(dwMask & 32)) p->nFinishOffset = 0;
    return p;
}

// Road k of variant v. Lane chunks keep their true size, because the lane stamping reads the copy's count.
static struct CourseSegment *SegmentFor(int v, int k)
{
    static const int tiles[] = {0, 1, 2, 109, 110, 111, 150};
    static const DWORD hazards[] = {0, 0x13, 0x18, 0x25, NO_CHUNK};
    int n = v + k * 5;
    return Segment(tiles[n % 7], n % 3, n % 4 - 1, n & 1 ? NO_CHUNK : 0x10 + 0x24 * (n / 2 % 3 + 1) + n % 3,
                   hazards[n % 5], v * 7 + k);
}

static struct TileNode *Road(struct CourseSegment *pSegment)
{
    struct TileNode *p = (struct TileNode *)Carve(sizeof(struct TileNode));
    p->nType = COURSE_NODE_SEGMENT;
    p->apLink[0] = 0;
    p->apLink[1] = 0;
    p->pSegment = pSegment;
    p->nLength = pSegment->nLength;
    TILE_NODE_REJOIN_EDGE(p, 0) = 0;
    TILE_NODE_REJOIN_EDGE(p, 1) = 0;
    return p;
}

static struct TileNode *Fork(int nType)
{
    struct TileNode *p = (struct TileNode *)Carve(sizeof(struct TileNode));
    p->nType = nType;
    p->abBranch[0] = 0;
    return p;
}

// A terminator is carved as its eight bytes only.
static struct TileNode *End(int nType)
{
    struct TileNode *p = (struct TileNode *)Carve(8);
    p->nType = nType;
    return p;
}

static void Link(struct TileNode *pFirst, struct TileNode *pSecond)
{
    pFirst->apLink[0] = pSecond;
    pSecond->apLink[1] = pFirst;
}

// The walks a builder can take from its node. nThrough is the fork type the builder steps over and nStop
// the one it gives up at.
static struct TileNode *Course(int nScenario, int v, int nThrough, int nStop)
{
    struct TileNode *pA = Road(SegmentFor(v, 0));
    struct TileNode *pB, *pM, *pQ;
    switch (nScenario) {
    case 0:
        Link(pA, Road(SegmentFor(v, 1)));
        break;
    case 1:
        pA->apLink[0] = Fork(nStop);
        break;
    case 2:
        pA->apLink[0] = End(COURSE_NODE_TYPE3);
        break;
    case 3:
        pA->apLink[0] = End(COURSE_NODE_TYPE4);
        break;
    case 4:
        pA->apLink[0] = End(5);
        break;
    case 5:
        pA->apLink[0] = End(-1);
        break;
    case 6:
        pA->apLink[0] = End(0x100);
        break;
    case 7:
        // Back to the previous road, whose next road is the node itself.
        Link(Road(SegmentFor(v, 1)), pA);
        pA->apLink[0] = Fork(nThrough);
        pA->abBranch[0] = 1;
        break;
    case 8:
        pM = Fork(nThrough);
        pA->apLink[0] = pM;
        pM->apLink[0] = Fork(nStop);
        break;
    case 9:
        // The fork itself becomes the node: its trunk field is read as a segment record.
        pM = Fork(nThrough);
        pA->apLink[0] = pM;
        pM->pSegment = SegmentFor(v, 1);
        Link(pM, Road(SegmentFor(v, 2)));
        break;
    case 10:
        pM = Fork(nThrough);
        pQ = Road(SegmentFor(v, 1));
        pA->apLink[0] = pM;
        pM->apLink[0] = Fork(nThrough);
        pM->apLink[1] = pQ;
        pM->abBranch[0] = 1;
        pQ->apLink[0] = End(COURSE_NODE_TYPE4);
        break;
    case 11:
        // A negative branch index reads the flags word as the next node.
        pQ = Road(SegmentFor(v, 1));
        pB = Road(SegmentFor(v, 2));
        Link(pQ, pB);
        pA->apLink[0] = Fork(nThrough);
        pA->abBranch[0] = -1;
        pA->dwFlags = (DWORD)pQ;
        break;
    default:
        Link(pA, pA);
        break;
    }
    return pA;
}

static int Cases(int nKind)
{
    static const int counts[KINDS] = {SCENARIOS * VARIANTS * FAILS * 2, SCENARIOS * VARIANTS * FAILS * 2,
                                      10 * 2 * 2, 200 * 2 * 2, 12 * 2 * 2, 9 * 14 * 8, 7 * 5 * 8,
                                      4096 * 6 + 64 * 6, 8 * 5, 8 * 5};
    return counts[nKind];
}

// Builds the case's world and arguments. Both sides get the same bytes at the same addresses.
static void Build(void)
{
    static const int types[] = {0, 1, 2, 3, 4, 5, -1, 0x7fffffff, 0x80000000, 0x12345678};
    static const int lengths[] = {0, 1, 2, 109, 110, 111, 5320, -1, 0x7fffffff, 0x80000000, 0x6400, 300};
    static const int counts[] = {0, 1, 2, -3, 7, 109, 110, 111, 300};
    static const DWORD curves[] = {0, 1, 0xffffffff, 127, 0xffffff80, 0x55, 0x12345601, 0xabcdefff};
    static const int fills[] = {0, 1, 2, 5, 110, 300, -1};
    static const int unused[] = {1, 0, -1, 0x7fffffff, 5};
    static const DWORD sizes[] = {0x10, 0x11, 0x12, 0x13, 0x34, 0x7f, 0, 4, 12, 0x101};
    static const DWORD tags[] = {TAG_RPTH, 0x48545052, 0x5248494c, 0, TAG_RPTH ^ 1, TAG_RPTH ^ 0x80000000,
                                 TAG_RPTH + 0x100, TAG_RPTH - 0x10000};
    static const int tagCounts[] = {0, 1, 5320, -1, 0x7fffffff};
    int c = g_case;
    int i, nCount, nTiles;
    DWORD dwMask;
    DWORD *pShared;

    memset(g_adwWorld, 0xdd, sizeof(g_adwWorld));
    memset(g_adwArena, 0xee, sizeof(g_adwArena));
    memset(g_adwAllocSizes, 0, sizeof(g_adwAllocSizes));
    memset(g_adwArg, 0, sizeof(g_adwArg));
    g_worldUsed = g_arenaUsed = 0;
    g_allocCalls = 0;
    g_failAt = -1;
    g_fill = 0;
    g_pNode = 0;
    g_pSegment = 0;
    g_pChunk = 0;
    g_seed = 0x1996 + g_kind * 7919 + c * 104729;
    switch (g_kind) {
    case 0:
    case 1:
        g_fill = c % 2 ? 0xa5 : 0;
        g_failAt = c / 2 % FAILS - 1;
        i = c / (2 * FAILS);
        g_pNode = g_kind ? Course(i / VARIANTS, i % VARIANTS, COURSE_NODE_SPLIT, COURSE_NODE_MERGE)
                         : Course(i / VARIANTS, i % VARIANTS, COURSE_NODE_MERGE, COURSE_NODE_SPLIT);
        break;
    case 2:
        g_fill = c % 2 ? 0xa5 : 0;
        g_failAt = c / 2 % 2 - 1;
        g_adwArg[0] = types[c / 4];
        break;
    case 3:
        g_fill = c % 2 ? 0xa5 : 0;
        g_failAt = c / 2 % 2 - 1;
        for (i = 0; i < 9; ++i) g_adwArg[i] = Rand() % 5 ? Rand32() : 0;
        break;
    case 4:
        g_fill = c % 2 ? 0xa5 : 0;
        g_failAt = c / 2 % 2 - 1;
        g_pSegment = Segment(5, 0, 1, NO_CHUNK, NO_CHUNK, 63);
        g_pSegment->nLength = lengths[c / 4];
        break;
    case 5:
        nCount = counts[c % 9];
        i = c / 9 % 14;
        nTiles = i == 0 ? 0 : i == 1 ? 1 : i == 2 ? 2 : i == 3 ? nCount - 1 : i == 4 ? nCount : i == 5 ? nCount + 1 :
                 i == 6 ? 110 : i == 7 ? -1 : i == 8 ? -7 : i == 9 ? 0x7fffffff : i == 10 ? 0x80000000 :
                 i == 11 ? 0x80000001 : i == 12 ? 0x7ffffffe : nCount - 0x7fffffff;
        g_pNode = Road(Segment(nCount, c % 3, 1, NO_CHUNK, NO_CHUNK, c));
        g_adwArg[0] = nTiles;
        g_adwArg[1] = curves[c / (9 * 14)];
        break;
    case 6:
        g_pNode = Road(Segment(fills[c % 7], c % 3, 1, NO_CHUNK, NO_CHUNK, c));
        g_adwArg[0] = unused[c / 7 % 5];
        g_adwArg[1] = curves[c / 35];
        break;
    case 7:
        // Every combination of empty and filled record slots, then the copied streams sharing one chunk.
        g_fill = (c / 6 + c % 6) % 2 ? 0xa5 : 0;
        g_failAt = c % 6 - 1;
        dwMask = c / 6 < 4096 ? c / 6 : 0xfff;
        g_pSegment = (struct CourseSegment *)Carve(sizeof(struct CourseSegment));
        pShared = Chunk(TAG_RLAN, sizes[c % 10], 3);
        for (i = 0; i < 12; ++i) {
            DWORD *pSlot = (DWORD *)&g_pSegment->pPath + i;
            if (!(dwMask >> i & 1)) *pSlot = 0;
            else if (i != 0 && (i < 4 || i > 6)) *pSlot = i < 9 ? (DWORD)Carve(16) : Rand32() | 1;
            else if (c / 6 >= 4096 && (c / 6 >> i & 1)) *pSlot = (DWORD)pShared;
            else *pSlot = (DWORD)Chunk(TAG_RPTH + i, sizes[(c / 6 + i * 3) % 10], i);
        }
        break;
    default:
        g_pChunk = Chunk(tags[c % 8], 0x20, tagCounts[c / 8]);
        break;
    }
}

static void Run(struct Snapshot *s)
{
    DWORD dwResult = 0;
    DWORD dwBefore, dwAfter;
    DWORD dwStart = g_side ? (DWORD)&g_BranchStartNode : (DWORD)AT(SECONDARY_START_NODE);
    DWORD dwEnd = g_side ? (DWORD)&g_BranchEndNode : (DWORD)AT(SECONDARY_END_NODE);
    DWORD *p;
    int i;

    Build();
    g_capture = 1;
    __asm mov dwBefore, esp
    switch (g_kind) {
    case 0:
        FN(BuildFn, SECONDARY_SPLIT, InsertCourseSplit)(g_pNode);
        break;
    case 1:
        FN(BuildFn, SECONDARY_MERGE, InsertCourseMerge)(g_pNode);
        break;
    case 2:
        dwResult = (DWORD)FN(ForkFn, SECONDARY_FORK_NODE, NewForkNode)(g_adwArg[0]);
        break;
    case 3:
        dwResult = (DWORD)FN(SegmentFn, SECONDARY_SEGMENT, NewCourseSegment)(
            g_adwArg[0], g_adwArg[1], g_adwArg[2], g_adwArg[3], g_adwArg[4], g_adwArg[5], g_adwArg[6],
            g_adwArg[7], g_adwArg[8]);
        break;
    case 4:
        dwResult = (DWORD)FN(RoadFn, SECONDARY_ROAD_NODE, NewSegmentNode)(g_pSegment);
        break;
    case 5:
        FN(CurveFn, SECONDARY_END_CURVE, SetSegmentEndCurve)(g_pNode, g_adwArg[0], g_adwArg[1]);
        break;
    case 6:
        FN(CurveFn, SECONDARY_CURVE, SetSegmentCurve)(g_pNode, g_adwArg[0], g_adwArg[1]);
        break;
    case 7:
        dwResult = (DWORD)FN(CloneFn, SECONDARY_CLONE, CloneCourseSegment)(g_pSegment);
        break;
    case 8:
        dwResult = FN(CountFn, SECONDARY_TILE_COUNT, GetPathTileCount)(g_pChunk);
        break;
    default:
        dwResult = FN(TagFn, SECONDARY_IS_PATH, IsPathChunk)(g_pChunk);
        break;
    }
    __asm mov dwAfter, esp
    g_capture = 0;
    if (dwBefore != dwAfter) Fail("A procedure returned with the wrong stack depth");
    s->dwResult = dwResult;
    s->nAllocCalls = g_allocCalls;
    s->dwArenaUsed = g_arenaUsed;
    memcpy(s->adwAllocSizes, g_adwAllocSizes, sizeof(g_adwAllocSizes));
    memcpy(s->adwWorld, g_adwWorld, sizeof(g_adwWorld));
    memcpy(s->adwArena, g_adwArena, sizeof(g_adwArena));
    // Each side plants its own image's terminators; name them alike before comparing.
    for (i = 0; i < WORLD_DWORDS + ARENA_DWORDS; ++i) {
        p = i < WORLD_DWORDS ? s->adwWorld + i : s->adwArena + i - WORLD_DWORDS;
        if (*p == dwStart) {
            *p = TOKEN_START;
            ++g_planted[g_side];
        } else if (*p == dwEnd) {
            *p = TOKEN_END;
            ++g_planted[g_side];
        }
    }
}

static void CheckTerminators(void)
{
    static const DWORD expected[] = {COURSE_NODE_TYPE3, 0, COURSE_NODE_TYPE4, 0};
    if (memcmp(AT(SECONDARY_START_NODE), expected, sizeof(expected))) {
        Fail("The secondary image's terminator nodes are not {3,0} and {4,0}");
    }
    if (&g_BranchEndNode != &g_BranchStartNode + 1 || memcmp(&g_BranchStartNode, expected, sizeof(expected))) {
        Fail("The reconstruction's terminator nodes are not {3,0} then {4,0}");
    }
}

// A walk that no allocation cut short must have taken the path its course was built for: no allocation
// when it gives up, a fork and one copied road when it inserts at once, and a second copied road when it
// first appends at a terminator. A copied road is its record, one to four chunks and its node.
static void CheckWalk(void)
{
    static const BYTE copies[SCENARIOS] = {1, 0, 2, 2, 0, 0, 0, 1, 0, 1, 2, 1, 1};
    int nCopies = copies[g_case / (2 * FAILS) / VARIANTS];
    int n = g_results[0].nAllocCalls;
    if (g_failAt >= 0 && g_failAt < n) return;
    if (nCopies == 0 ? n != 0 : nCopies == 1 ? n < 4 || n > 7 : n < 7 || n > 13) {
        Fail("A walk did not take the path its course was built for");
    }
    ++g_walks[nCopies];
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *p)
{
    fprintf(stderr, "Course-tree probe crash: side=%d kind=%d case=%d pc=%p code=%lx\n",
            g_side, g_kind, g_case, p->ExceptionRecord->ExceptionAddress, p->ExceptionRecord->ExceptionCode);
    ExitProcess(3);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    static const BYTE tagTest[] = {0x81, 0x39, 0x48, 0x54, 0x50, 0x52};
    int i;
    if (argc != 2) Fail("Usage: COURSETREEPROBE anniversary.exe");
    SetUnhandledExceptionFilter(Crash);
    g_ann = MapTestImage(argv[1], 0);
    if (memcmp(AT(SECONDARY_TILE_COUNT), tagTest, sizeof(tagTest)) ||
        memcmp(AT(SECONDARY_IS_PATH), tagTest, sizeof(tagTest))) {
        Fail("Secondary course-tree landmarks differ");
    }
    CheckTerminators();
    Patch(SECONDARY_POOLALLOC_THUNK, ProbePoolAlloc);
    Patch(SECONDARY_MEMCPY_THUNK, memcpy);
    for (g_kind = 0; g_kind < KINDS; ++g_kind) {
        for (g_case = 0; g_case < Cases(g_kind); ++g_case) {
            g_side = 0; Run(g_results);
            g_side = 1; Run(g_results + 1);
            if (memcmp(g_results, g_results + 1, sizeof(*g_results))) {
                fprintf(stderr, "Course-tree mismatch kind=%d case=%d returns=%lx/%lx allocations=%d/%d arena=%lx/%lx\n",
                        g_kind, g_case, g_results[0].dwResult, g_results[1].dwResult,
                        g_results[0].nAllocCalls, g_results[1].nAllocCalls,
                        g_results[0].dwArenaUsed, g_results[1].dwArenaUsed);
                for (i = 0; i < WORLD_DWORDS + ARENA_DWORDS; ++i) {
                    DWORD a = i < WORLD_DWORDS ? g_results[0].adwWorld[i] : g_results[0].adwArena[i - WORLD_DWORDS];
                    DWORD b = i < WORLD_DWORDS ? g_results[1].adwWorld[i] : g_results[1].adwArena[i - WORLD_DWORDS];
                    if (a != b) {
                        fprintf(stderr, "First memory difference in the %s at +0x%x: %08lx / %08lx\n",
                                i < WORLD_DWORDS ? "course" : "allocations",
                                (i < WORLD_DWORDS ? i : i - WORLD_DWORDS) * 4, a, b);
                        break;
                    }
                }
                Fail("Secondary binary and course-tree hypothesis disagree");
            }
            if (g_kind < 2) CheckWalk();
            g_failures += g_failAt >= 0 && g_failAt < g_results[0].nAllocCalls;
            ++g_kindCases[g_kind];
            ++g_cases;
        }
    }
    CheckTerminators();
    if (!g_planted[0] || g_planted[0] != g_planted[1]) Fail("No case planted a terminator node");
    if (!g_failures) Fail("No case failed an allocation");
    if (!g_walks[0] || !g_walks[1] || !g_walks[2]) Fail("A kind of walk never ran to its end");
    // The two tag tests hold no address, and cl 10 compiles them to the secondary image's own bytes.
    if (memcmp(GetPathTileCount, AT(SECONDARY_TILE_COUNT), 18) || memcmp(IsPathChunk, AT(SECONDARY_IS_PATH), 10)) {
        Fail("The tag tests are no longer the secondary image's instructions");
    }
    printf("PASS: %d paired secondary/course-tree cases: %d split and %d merge walks, %d fork nodes, %d segment "
           "records, %d road nodes, %d end curves, %d whole curves, %d segment copies and %d + %d tag tests; "
           "%d with a failed allocation, %d terminator links planted. Uncut walks: %d gave up, %d inserted a "
           "fork at once, %d appended a road first.\n",
           g_cases, g_kindCases[0], g_kindCases[1], g_kindCases[2], g_kindCases[3], g_kindCases[4], g_kindCases[5],
           g_kindCases[6], g_kindCases[7], g_kindCases[8], g_kindCases[9], g_failures, g_planted[0],
           g_walks[0], g_walks[1], g_walks[2]);
    return 0;
}
