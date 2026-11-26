#include "RETAIL.H"
#include "../src/TILEGEOM.H"
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall ReconcileForkProfiles(struct RingSegment *pSegment, DWORD dwForward);
void __fastcall SetSceneryAndHazardHeights(struct RoadTile *pTile);
void __fastcall UpdateTileRenderState(struct RoadTile *pTile);

BYTE g_abLocalPlayer[32];

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define FN(rva, fn, type) (g_side ? fn : (type)(g_image + (rva)))
typedef int (__fastcall *AngleFn)(int);
typedef int (__fastcall *ElevationFn)(int *);
typedef DWORD (__fastcall *EventFn)(int *);
typedef void (__fastcall *DataFn)(int *, BYTE *, BYTE *, BYTE *, BYTE *);
typedef void (__fastcall *TileFn)(struct RoadTile *);
typedef void (__fastcall *TrackFn)(BYTE *, DWORD);
typedef void (__fastcall *SlotsFn)(int *, struct RoadTile *);
typedef void (__fastcall *CopyFn)(struct RoadTile *, struct RoadTile *);
typedef BYTE (__fastcall *PointFn)(int *, int *, int *, int *, int *);
typedef void (__cdecl *NullFn)(void);

typedef struct Fixture {
    int state[12], record[4], chunk[8];
    int nodes[3][8], snapshots[2][261], points[5][2];
    BYTE tiles[3][0x164], segment[0x2f8], output[8];
} Fixture;
static Fixture g_work, g_saved;
static BYTE *g_image;
static const char *g_label;
static int g_side, g_case, g_seed, g_heightIndex, g_faults;
static unsigned int g_rng, g_randomCalls, g_heightCalls;
static DWORD g_result[16], g_savedResult[16];
static int g_trace[64], g_savedTrace[64], g_traceCount;

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Geometry %s case=%d seed=%d side=%d\n", g_label, g_case, g_seed, g_side);
        Fail(message);
    }
}

static void Equal(const void *expected, const void *actual, unsigned int size, const char *message)
{
    unsigned int i;
    if (!memcmp(expected, actual, size)) return;
    for (i = 0; i < size; ++i) if (((BYTE *)expected)[i] != ((BYTE *)actual)[i]) {
        fprintf(stderr, "Offset 0x%x: retail=%02x C=%02x\n", i, ((BYTE *)expected)[i], ((BYTE *)actual)[i]);
        break;
    }
    Check(0, message);
}

static void Redirect(DWORD rva, void *target)
{
    BYTE *p = g_image + rva;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)target - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

int GetRandomInt(void)
{
    g_rng = g_rng * 1664525UL + 1013904223UL;
    ++g_randomCalls;
    return (int)g_rng;
}

int __fastcall GetSurfaceHeightAtOffset(BYTE *pTile, int nLane, int nPosition)
{
    static const int heights[] = {-2000, -1, 0, 997, 998, 999, 1024, 0x7fffffff, (int)0x80000000};
    Check(pTile == g_work.tiles[0], "Unexpected height owner");
    Check(g_traceCount + 2 <= COUNT(g_trace), "Height trace overflow");
    g_trace[g_traceCount++] = nLane;
    g_trace[g_traceCount++] = nPosition;
    ++g_heightCalls;
    return heights[(g_heightIndex++) % COUNT(heights)];
}

DWORD *__fastcall PoolAlloc(unsigned int size) { Fail("Unexpected geometry allocation"); return 0; }
int __fastcall LoadMafBankSync(int nFamily, int nBank) { Fail("Unexpected MAF bank load"); return 0; }
void __fastcall PostMafBankRequest(int nFamily, int nBank, int nKind) { Fail("Unexpected MAF bank request"); }
int g_TileStripReverseTraversal[0x104];
int g_TileStripForwardTraversal[0x104];
BYTE g_bForkBranchLatched;
int g_nFinishLinePosition;
int g_nLatchedForkBranch;
int g_nRenderFarClip;
int g_nTrackPosition;
int g_nTrackScrollBase;
struct RingSegment *g_pSegmentTable[128];
struct ObjList *g_pTilePool;
struct TileNode *g_pTileTreeRoot;
void __fastcall AdvanceRejoinEdge(int nEdge, int nDistance) { Fail("Unexpected AdvanceRejoinEdge in the geometry probe"); }
BYTE __fastcall AdvanceTileStrip(int *pStrip, int nStep) { Fail("Unexpected AdvanceTileStrip in the geometry probe"); return 0; }
BYTE *__fastcall AllocateEntity(struct ObjList *pPool, BYTE *pTemplate, int nLane, int nOffset, struct RoadTile *pTile) { Fail("Unexpected AllocateEntity in the geometry probe"); return 0; }
void __fastcall BindChannelNode(int *pState, DWORD *pNode, BYTE bStart) { Fail("Unexpected BindChannelNode in the geometry probe"); }
int *__fastcall CreateStrip(int *pStrip, DWORD *pNode, BYTE bForward) { Fail("Unexpected CreateStrip in the geometry probe"); return 0; }
void __fastcall DestroyObjectPool(struct ObjList *pPool) { Fail("Unexpected DestroyObjectPool in the geometry probe"); }
void __fastcall GetLaneCounts(int *pState, int *pLeft, int *pRight) { Fail("Unexpected GetLaneCounts in the geometry probe"); }
void __fastcall GetShoulderData(int *pState, int *pWidths, int *pHeights, BYTE *pEdgeSprite) { Fail("Unexpected GetShoulderData in the geometry probe"); }
void __fastcall PlaceTileHazards(int *pState, BYTE *pTile) { Fail("Unexpected PlaceTileHazards in the geometry probe"); }
void __fastcall PoolFree(void *pAllocation) { Fail("Unexpected PoolFree in the geometry probe"); }
int __fastcall ProcessTileType(int *pState, struct RoadTile *pTile) { Fail("Unexpected ProcessTileType in the geometry probe"); return 0; }
void __fastcall ProcessTrafficZoneRecord(struct EventRecord *pRecord, struct RoadTile *pTile) { Fail("Unexpected ProcessTrafficZoneRecord in the geometry probe"); }
void ReleaseRejoinEdges(void) { Fail("Unexpected ReleaseRejoinEdges in the geometry probe"); }

static void Reset(void)
{
    memset(&g_work, 0xa5, sizeof(g_work));
    memset(g_result, 0, sizeof(g_result));
    memset(g_trace, 0, sizeof(g_trace));
    g_rng = g_seed + 1;
    g_heightIndex = g_seed % 9;
    g_randomCalls = g_heightCalls = 0;
    g_traceCount = 0;
}

static void Compare(void)
{
    g_result[12] = g_rng;
    g_result[13] = g_randomCalls;
    g_result[14] = g_heightCalls;
    g_result[15] = g_traceCount;
    if (!g_side) {
        memcpy(&g_saved, &g_work, sizeof(g_work));
        memcpy(g_savedResult, g_result, sizeof(g_result));
        memcpy(g_savedTrace, g_trace, sizeof(g_trace));
    } else {
        Equal(&g_saved, &g_work, sizeof(g_work), "Geometry fixture differs");
        Equal(g_savedResult, g_result, sizeof(g_result), "Geometry results differ");
        Equal(g_savedTrace, g_trace, sizeof(g_trace), "Geometry call order differs");
        if (g_result[8]) ++g_faults;
        ++g_case;
    }
}

static void TestAngles(void)
{
    static const int extremes[] = {0x7fffffff, (int)0x80000001, 0x100000, -0x100000};
    int value, original, compiled;
    g_label = "angle lookup";
    Equal(g_image + 0x76768, g_abArcTanTable, sizeof(g_abArcTanTable), "Angle image table differs");
    for (value = -70000; value <= 70000; ++value) {
        g_seed = value;
        original = ((AngleFn)(g_image + 0x4f720))(value);
        compiled = ComputeArcTanAngle(value);
        Check(original == compiled, "Angle result differs");
        ++g_case;
    }
    for (value = 0; value < COUNT(extremes); ++value) {
        Check(((AngleFn)(g_image + 0x4f720))(extremes[value]) == ComputeArcTanAngle(extremes[value]),
              "Saturated angle differs");
        ++g_case;
    }
}

static void TestEvents(void)
{
    static const int starts[] = {-19, 0, 17};
    static const int lengths[] = {0, 1, 2, 3, 4, 9};
    static const int offsets[] = {-1, 0, 1, 2, 3, 4, 5, 8, 9, 10};
    int type, start, len, pos, absent, alias;
    g_label = "event boundaries";
    for (type = 0; type < 256; ++type) for (start = 0; start < COUNT(starts); ++start) {
        for (len = 0; len < COUNT(lengths); ++len) for (pos = 0; pos < COUNT(offsets); ++pos) {
            for (absent = 0; absent < 2; ++absent) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = type;
                Reset();
                g_work.state[0] = absent ? 0 : (int)g_work.chunk;
                g_work.state[1] = (starts[start] + offsets[pos]) * 256 + (type & 127);
                g_work.state[3] = 0x12345600 | type;
                g_work.state[4] = (int)g_work.record;
                g_work.record[0] = starts[start];
                g_work.record[1] = starts[start] + lengths[len];
                g_work.record[2] = 0xfedcba98;
                g_result[0] = FN(0x52710, GetEventFlags, EventFn)(g_work.state);
                g_result[1] = FN(0x51a80, GetPathElevation, ElevationFn)(g_work.state);
                alias = type & 1;
                FN(0x527d0, GetEventData, DataFn)(g_work.state, g_work.output,
                    g_work.output + (alias ? 0 : 1), g_work.output + (alias ? 0 : 2), g_work.output + (alias ? 0 : 3));
                FN(0x52570, TileResidencyStub, NullFn)();
                FN(0x540d0, SegmentUpdateStub, NullFn)();
                Compare();
            }
        }
    }
}

static void TestSlots(void)
{
    static const int distances[] = {-33, -2, -1, 0, 1, 2, 17, 32};
    static const int spacing[] = {0, 1, 32, 513, 0x7fffffff, (int)0x80000000};
    int flags, repeat, count, distance, width;
    g_label = "scenery slots";
    for (flags = 0; flags < 64; ++flags) for (repeat = 0; repeat < 3; ++repeat) {
        for (count = 0; count < 8; ++count) for (distance = 0; distance < COUNT(distances); ++distance) {
            for (width = 0; width < COUNT(spacing); ++width) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = flags * 100 + count * 10 + width;
                Reset();
                g_work.state[0] = flags & 32 ? 0 : (int)g_work.chunk;
                g_work.state[8] = spacing[width];
                g_work.state[9] = 100;
                g_work.state[11] = 100 + distances[distance];
                ((BYTE *)g_work.state)[0x14] = (BYTE)(flags & 1);
                ((BYTE *)g_work.state)[0x15] = (BYTE)(flags & 2);
                ((BYTE *)g_work.state)[0x17] = (BYTE)((flags >> 2) & 1);
                ((BYTE *)g_work.state)[0x19] = (BYTE)(flags & 16 ? 0xff : 7);
                ((BYTE *)g_work.state)[0x1b] = (BYTE)(repeat * 7);
                ((BYTE *)g_work.state)[0x1c] = (BYTE)(flags & 8);
                ((BYTE *)g_work.state)[0x1d] = (BYTE)count;
                ((BYTE *)g_work.state)[0x1e] = 11;
                *(int *)(g_work.tiles[0] + 0xe0) = -777;
                *(int *)(g_work.tiles[0] + 0xe4) = 1133;
                FN(0x51cb0, PlaceTileScenery, SlotsFn)(g_work.state, (struct RoadTile *)g_work.tiles[0]);
                Compare();
            }
        }
    }
}

static void TestHeights(void)
{
    int scenery, objects, seed, i;
    g_label = "surface height slots";
    for (scenery = 0; scenery <= 8; ++scenery) for (objects = 0; objects <= 2; ++objects) {
        for (seed = 0; seed < 9; ++seed) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = seed;
            Reset();
            g_work.tiles[0][0x60] = (BYTE)scenery;
            g_work.tiles[0][0x3d] = (BYTE)objects;
            for (i = 0; i < 8; ++i) ((int *)(g_work.tiles[0] + 0x6c))[i] = (i - 4) * 271;
            for (i = 0; i < 2; ++i) *(int *)(g_work.tiles[0] + 0x48 + i * 16) = 200 - i * 901;
            FN(0x51c20, SetSceneryAndHazardHeights, TileFn)((struct RoadTile *)g_work.tiles[0]);
            Check(g_heightCalls == (unsigned int)(scenery + objects), "Unexpected height call count");
            Compare();
        }
    }
}

static void SeedTile(BYTE *tile, int seed)
{
    int i;
    for (i = 0; i < 0x164 / 4; ++i) ((int *)tile)[i] = seed * 17 + i * 199;
    tile[0x3c] = (BYTE)(seed % 6);
    tile[0x37] = (BYTE)(seed & 1);
    *(int *)(tile + 4) = seed & 2;
}

static void TestCopy(void)
{
    int current, next, flags, alias;
    g_label = "tile seam copy";
    for (current = 0; current < 6; ++current) for (next = 0; next < 6; ++next) {
        for (flags = 0; flags < 8; ++flags) for (alias = 0; alias < 2; ++alias) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = flags;
                Reset();
                SeedTile(g_work.tiles[0], 11);
                SeedTile(g_work.tiles[1], 23);
                g_work.tiles[0][0x3c] = (BYTE)current;
                g_work.tiles[1][0x3c] = (BYTE)next;
                g_work.tiles[0][0x37] = (BYTE)(flags & 1);
                g_work.tiles[1][0x37] = (BYTE)(flags & 2);
                *(int *)(g_work.tiles[1] + 4) = flags & 4;
                FN(0x546d0, CopyTileState, CopyFn)((struct RoadTile *)g_work.tiles[0], (struct RoadTile *)g_work.tiles[alias ? 0 : 1]);
                Compare();
            }
        }
    }
}

static void TestRenderSeam(void)
{
    static const int widths[] = {-512, -256, -1, 0, 1, 255, 256, 511, 512, 1024};
    int a, b, links, flags;
    g_label = "render seam";
    for (a = 0; a < COUNT(widths); ++a) for (b = 0; b < COUNT(widths); ++b) {
        for (links = 0; links < 4; ++links) for (flags = 0; flags < 8; ++flags) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = a * 100 + b * 10 + flags;
                Reset();
                SeedTile(g_work.tiles[0], flags);
                SeedTile(g_work.tiles[1], flags + 1);
                SeedTile(g_work.tiles[2], flags + 2);
                *(int *)(g_work.tiles[0] + 0x2c) = widths[a];
                *(int *)(g_work.tiles[0] + 0x30) = widths[b];
                *(int *)(g_work.tiles[1] + 0x2c) = widths[b];
                *(int *)(g_work.tiles[1] + 0x30) = widths[a];
                *(int *)(g_work.tiles[2] + 0x2c) = widths[a] - 10;
                *(int *)(g_work.tiles[2] + 0x30) = widths[b] + 13;
                *(BYTE **)(g_work.tiles[0] + 8) = g_work.tiles[links == 3 ? 0 : 1];
                *(BYTE **)(g_work.tiles[0] + 12) = g_work.tiles[links == 0 ? 2 : links == 1 ? 1 : 0];
                FN(0x547e0, UpdateTileRenderState, TileFn)((struct RoadTile *)g_work.tiles[0]);
                Compare();
            }
        }
    }
}

static DWORD PointCall(int alias)
{
    DWORD fault = 0;
    int *out = g_work.points[alias];
    __try {
        g_result[0] = FN(0x54c30, InterpolateTrackPoint, PointFn)(g_work.points[0], g_work.points[1],
            g_work.points[2], g_work.points[3], out);
    } __except (EXCEPTION_EXECUTE_HANDLER) { fault = GetExceptionCode(); }
    return fault;
}

static void TestPoints(void)
{
    static const int coords[] = {-1000, -1, 0, 1, 113, 1000};
    int start, end, other, alias;
    g_label = "track interpolation";
    for (start = 0; start < COUNT(coords); ++start) for (end = 0; end < COUNT(coords); ++end) {
        for (other = 0; other < COUNT(coords); ++other) for (alias = 0; alias < 5; ++alias) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = start * 100 + end * 10 + other;
                Reset();
                g_work.points[0][0] = coords[start];
                g_work.points[0][1] = 81;
                g_work.points[1][0] = coords[end];
                g_work.points[1][1] = -91;
                g_work.points[2][0] = coords[other];
                g_work.points[2][1] = 711;
                g_work.points[3][0] = 123456;
                g_work.points[3][1] = -77777;
                g_result[8] = PointCall(alias);
                Check(!g_result[8] || g_result[8] == EXCEPTION_INT_DIVIDE_BY_ZERO ||
                      g_result[8] == EXCEPTION_INT_OVERFLOW, "Unexpected interpolation exception");
                Compare();
            }
        }
    }
}

static DWORD CameraCall(void)
{
    DWORD fault = 0;
    __try { FN(0x54890, ReconcileForkProfiles, TrackFn)(g_work.segment, 0); }
    __except (EXCEPTION_EXECUTE_HANDLER) { fault = GetExceptionCode(); }
    return fault;
}

static void TestCamera(void)
{
    static const int depths[] = {-128, -2, -1, 0, 1, 2, 3, 50, 127};
    static const int gaps[] = {-257, -1, 0, 1, 255, 700, 2000};
    static const int shifts[] = {-2000, -300, 0, 250, 750, 2000};
    int depth, gap, shift, shape, event, alias, i;
    int *left, *right;
    g_label = "camera profiles";
    for (depth = 0; depth < COUNT(depths); ++depth) for (gap = 0; gap < COUNT(gaps); ++gap) {
        for (shift = 0; shift < COUNT(shifts); ++shift) for (shape = 0; shape < 6; ++shape) {
            for (event = 0; event < 7; ++event) for (alias = 0; alias < 2; ++alias) {
                for (g_side = 0; g_side < 2; ++g_side) {
                    g_seed = depth * 1000 + gap * 100 + shift * 10 + event;
                    Reset();
                    SeedTile(g_work.tiles[0], 7);
                    SeedTile(g_work.tiles[1], 11);
                    left = (int *)g_work.tiles[0];
                    right = (int *)g_work.tiles[alias ? 0 : 1];
                    *(int **)(g_work.segment + 0x0c) = left;
                    *(int **)(g_work.segment + 0x10) = right;
                    *(int *)(g_work.segment + 0x24) = gaps[gap];
                    *(int *)(g_work.segment + 0x2c) = event;
                    g_work.segment[0x1e] = (BYTE)depths[depth];
                    left[0] = (int)g_work.nodes[0];
                    g_work.nodes[0][2] = (int)g_work.nodes[1];
                    g_work.nodes[0][3] = (int)g_work.nodes[2];
                    g_work.nodes[1][7] = (int)g_work.snapshots[0];
                    g_work.nodes[2][7] = (int)g_work.snapshots[1];
                    g_work.snapshots[0][260] = shift == 5 ? 0 : 5 + shift;
                    g_work.snapshots[1][260] = 30 + shift * 10;
                    ((BYTE *)left)[0x3c] = (BYTE)shape;
                    left[0x4f] = 800;
                    right[0x4e] = 900;
                    left[0x3b] = 0;
                    right[0x3a] = 900 + shifts[shift];
                    for (i = 0; i < 3; ++i) {
                        left[0x3e + i * 4] = 100 + i * 200;
                        left[0x3f + i * 4] = 71 - i * 19;
                        right[0x3c + i * 4] = 800 - i * 200 + shifts[shift];
                        right[0x3d + i * 4] = 23 + i * 5;
                    }
                    g_result[8] = CameraCall();
                    Check(!g_result[8] || g_result[8] == EXCEPTION_INT_DIVIDE_BY_ZERO ||
                          g_result[8] == EXCEPTION_INT_OVERFLOW, "Unexpected camera exception");
                    Compare();
                }
            }
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: GEOMPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Redirect(0x41750, GetRandomInt);
    Redirect(0x39b10, GetSurfaceHeightAtOffset);
    TestAngles();
    TestEvents();
    TestSlots();
    TestHeights();
    TestCopy();
    TestRenderSeam();
    TestPoints();
    TestCamera();
    printf("Tile geometry: %d paired retail/C cases passed (%d matching arithmetic faults)\n", g_case, g_faults);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
