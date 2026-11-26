#include "RETAIL.H"
#include "../src/TILECORE.H"
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall AdvanceRejoinEdge(int nEdge, int nDistance);

ObjList *g_apRejoinEdges[2], *g_pRejoinEdgeNodePool;
BYTE g_abLocalPlayer[32];
// Production definitions whose header prototypes now live in build-time records.
void __fastcall AdvanceRejoinEdgeNode(RejoinEdgeNode *pNode, int nDistance);
RejoinEdgeNode *__fastcall AllocateRejoinEdgeNode(struct RoadTile *pTile, DWORD dwPosition, int nEdge);

static BYTE *g_image;
static int g_side, g_case, g_seed, g_allocations, g_failAt, g_randCalls;
static DWORD g_arena[1024], g_savedArena[1024], g_used, g_rng;
static DWORD g_result[16], g_savedResult[16];
typedef struct Fixture {
    DWORD nodes[8][8];
    DWORD segments[8][13];
    BYTE tiles[4][0x164];
    BYTE ring[4][0x2f8];
    DWORD owners[4][8];
    BYTE paths[2][256];
    DWORD chunk[4 + 32 * 3];
} Fixture;
static Fixture g_work, g_saved;

#define FN(rva, fn, type) (g_side ? (type)fn : (type)(g_image + (rva)))
#define GLOBAL(type, symbol, rva) (*(type *)(g_side ? (BYTE *)&symbol : g_image + (rva)))
typedef void (__cdecl *InitFn)(void);
typedef RejoinEdgeNode *(__fastcall *AllocFn)(BYTE *, DWORD, int);
typedef void (__fastcall *AdvanceFn)(RejoinEdgeNode *, int);
typedef void (__fastcall *EdgeFn)(int, int);
typedef void (__fastcall *ByteFn)(BYTE *);
typedef void (__fastcall *ChunkFn)(DWORD *);
typedef int (__fastcall *EventFn)(DWORD *);
typedef int (__fastcall *DistanceFn)(DWORD *, int);
typedef void (__fastcall *MarkFn)(DWORD *, DWORD *, int);

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Tile case=%d seed=%d side=%d\n", g_case, g_seed, g_side);
        Fail(message);
    }
}

static void Redirect(DWORD rva, void *target)
{
    BYTE *p = g_image + rva;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)target - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

DWORD *__fastcall PoolAlloc(unsigned int size)
{
    DWORD *p;
    g_allocations++;
    if (g_allocations == g_failAt) return 0;
    Check(!(size & 3) && g_used + size <= sizeof(g_arena), "Unexpected tile pool allocation");
    p = (DWORD *)((BYTE *)g_arena + g_used);
    g_used += size;
    return p;
}

void __fastcall PoolFree(void *p) { (void)p; Fail("Unexpected tile helper free"); }
int __fastcall GetSurfaceHeightAtOffset(BYTE *pTile, int nLane, int nPosition) { Fail("Unexpected tile height query"); return 0; }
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
BYTE __fastcall AdvanceTileStrip(int *pStrip, int nStep) { Fail("Unexpected AdvanceTileStrip in the tile probe"); return 0; }
BYTE *__fastcall AllocateEntity(struct ObjList *pPool, BYTE *pTemplate, int nLane, int nOffset, struct RoadTile *pTile) { Fail("Unexpected AllocateEntity in the tile probe"); return 0; }
void __fastcall BindChannelNode(int *pState, DWORD *pNode, BYTE bStart) { Fail("Unexpected BindChannelNode in the tile probe"); }
int __fastcall ComputeArcTanAngle(int nValue) { Fail("Unexpected ComputeArcTanAngle in the tile probe"); return 0; }
int *__fastcall CreateStrip(int *pStrip, DWORD *pNode, BYTE bForward) { Fail("Unexpected CreateStrip in the tile probe"); return 0; }
void __fastcall GetLaneCounts(int *pState, int *pLeft, int *pRight) { Fail("Unexpected GetLaneCounts in the tile probe"); }
void __fastcall GetShoulderData(int *pState, int *pWidths, int *pHeights, BYTE *pEdgeSprite) { Fail("Unexpected GetShoulderData in the tile probe"); }
void __fastcall PlaceTileHazards(int *pState, BYTE *pTile) { Fail("Unexpected PlaceTileHazards in the tile probe"); }
int __fastcall ProcessTileType(int *pState, struct RoadTile *pTile) { Fail("Unexpected ProcessTileType in the tile probe"); return 0; }
void __fastcall ProcessTrafficZoneRecord(struct EventRecord *pRecord, struct RoadTile *pTile) { Fail("Unexpected ProcessTrafficZoneRecord in the tile probe"); }
void ReleaseRejoinEdges(void) { Fail("Unexpected ReleaseRejoinEdges in the tile probe"); }
void __fastcall UpdateTileRenderState(struct RoadTile *pTile) { Fail("Unexpected UpdateTileRenderState in the tile probe"); }

int GetRandomInt(void)
{
    g_rng = g_rng * 1664525UL + 1013904223UL;
    g_randCalls++;
    return (int)((g_rng >> 16) & 0x7fff);
}

static void Reset(void)
{
    memset(&g_work, 0xa5, sizeof(g_work));
    memset(g_arena, 0, sizeof(g_arena));
    memset(g_result, 0, sizeof(g_result));
    g_used = 0;
    g_allocations = g_randCalls = 0;
    g_rng = g_seed + 1;
    GLOBAL(ObjList *, g_pRejoinEdgeNodePool, 0xb6e68) = 0;
    if (g_side) memset(g_apRejoinEdges, 0, sizeof(g_apRejoinEdges));
    else memset(g_image + 0xb6e60, 0, 8);
    GLOBAL(DWORD *, g_pFinishWalkOrigin, 0x9e670) = 0;
}

static void Compare(void)
{
    ObjList **edges = g_side ? g_apRejoinEdges : (ObjList **)(g_image + 0xb6e60);
    g_result[8] = g_allocations;
    g_result[9] = g_used;
    g_result[10] = g_randCalls;
    g_result[11] = g_rng;
    g_result[12] = (DWORD)GLOBAL(ObjList *, g_pRejoinEdgeNodePool, 0xb6e68);
    g_result[13] = (DWORD)edges[0];
    g_result[14] = (DWORD)edges[1];
    g_result[15] = (DWORD)GLOBAL(DWORD *, g_pFinishWalkOrigin, 0x9e670);
    if (!g_side) {
        memcpy(&g_saved, &g_work, sizeof(g_work));
        memcpy(g_savedArena, g_arena, sizeof(g_arena));
        memcpy(g_savedResult, g_result, sizeof(g_result));
    } else {
        Check(!memcmp(&g_saved, &g_work, sizeof(g_work)), "Tile fixture mismatch");
        Check(!memcmp(g_savedArena, g_arena, sizeof(g_arena)), "Tile pool/list mismatch");
        Check(!memcmp(g_savedResult, g_result, sizeof(g_result)), "Tile result or call-count mismatch");
        g_case++;
    }
}

static void TestReset(void)
{
    for (g_seed = 0; g_seed < 16; g_seed++) {
        for (g_side = 0; g_side < 2; g_side++) {
            Reset();
            memset(g_work.ring, g_seed * 17, sizeof(g_work.ring));
            FN(0x551c0, ResetTileRendering, ByteFn)(g_work.ring[0] + 0x30);
            FN(0x55260, ResetRingSegment, ByteFn)(g_work.ring[1]);
            Check(*(BYTE **)(g_work.ring[1] + 0x58) == g_work.ring[1] &&
                  *(BYTE **)(g_work.ring[1] + 0x1bc) == g_work.ring[1], "Tile back-pointers missing");
            Compare();
        }
    }
}

static void TestPool(void)
{
    int edge, i;
    for (g_failAt = 0; g_failAt <= 4; g_failAt++) {
        for (edge = 0; edge < 2; edge++) {
            for (g_side = 0; g_side < 2; g_side++) {
                Reset();
                FN(0x50d00, InitializeRejoinEdges, InitFn)();
                *(DWORD *)(g_work.tiles[0] + 4) = 0x12345678;
                for (i = 0; i < 5; i++) {
                    RejoinEdgeNode *node = FN(0x50d30, AllocateRejoinEdgeNode, AllocFn)(g_work.tiles[0], 0xabcdef00 + i, edge);
                    g_result[i] = (DWORD)node;
                    if (node) Check(node->nPosition == (int)(0x12345600 + i), "Edge node position byte merge failed");
                }
                Compare();
            }
        }
    }
    g_failAt = 0;
}

static void SetupAdvance(int mode)
{
    BYTE *previous = g_work.tiles[0], *next = g_work.tiles[1];
    int i;
    FN(0x50d00, InitializeRejoinEdges, InitFn)();
    for (i = 0; i < 4; i++) {
        *(DWORD **)g_work.tiles[i] = g_work.owners[i];
        *(BYTE **)(g_work.tiles[i] + 8) = g_work.tiles[i];
        *(BYTE **)(g_work.tiles[i] + 0x18) = g_work.tiles[i];
        *(BYTE **)(g_work.tiles[i] + 0x28) = g_work.ring[i];
        *(DWORD *)(g_work.tiles[i] + 4) = 0;
        g_work.tiles[i][0x36] = (mode & 32) ? 3 : 0;
        g_work.owners[i][5] = 19;
        g_work.owners[i][6] = g_work.owners[i][7] = 0;
        g_work.ring[i][0x1c] = 0;
        *(int *)(g_work.ring[i] + 0x2c) = 0;
    }
    *(BYTE **)(previous + 8) = (mode & 1) ? previous : next;
    *(BYTE **)(previous + 0x18) = (mode & 1) ? previous : next;
    if (mode & 2) *(DWORD **)next = g_work.owners[0];
    *(int *)(g_work.ring[0] + 0x2c) = (mode >> 2) % 5;
    g_work.ring[0][0x1c] = (mode & 64) ? 0xff : 1;
    g_work.ring[1][0x1c] = (mode & 16) ? 2 : 0;
    *(BYTE **)(g_work.ring[1] + 0xc) = g_work.tiles[2];
    *(BYTE **)(g_work.ring[1] + 0x10) = g_work.tiles[3];
}

static void TestAdvance(void)
{
    static const int distances[] = { 0, 1, 127, 256, 511, -1, -127, -256, -511 };
    static const int positions[] = { 0, 255, 256, 511, -1, -256 };
    int mode, edge, d, extra, i;
    RejoinEdgeNode *node;

    for (mode = 0; mode < 128; mode++) {
        for (edge = 0; edge < 2; edge++) {
            for (d = 0; d < sizeof(distances) / sizeof(distances[0]); d++) {
                for (g_side = 0; g_side < 2; g_side++) {
                    g_seed = mode * 32 + edge * 16 + d;
                    Reset();
                    SetupAdvance(mode);
                    node = FN(0x50d30, AllocateRejoinEdgeNode, AllocFn)(g_work.tiles[0], 0, edge);
                    Check(node != 0, "Failed to allocate advance fixture");
                    node->nPosition = positions[mode % 6];
                    if (mode & 8) {
                        for (i = 0; i < 3; i++) {
                            Check(FN(0x50d30, AllocateRejoinEdgeNode, AllocFn)(g_work.tiles[2], 0, 1 - edge) != 0,
                                  "Failed to exhaust edge node pool");
                        }
                    }
                    FN(0x50dc0, AdvanceRejoinEdgeNode, AdvanceFn)(node, distances[d]);
                    Compare();
                }
            }
        }
    }
    for (edge = 0; edge < 2; edge++) {
        for (extra = 0; extra < 4; extra++) {
            for (g_side = 0; g_side < 2; g_side++) {
                Reset();
                SetupAdvance(1);
                for (i = 0; i < extra; i++) {
                    node = FN(0x50d30, AllocateRejoinEdgeNode, AllocFn)(g_work.tiles[i], 0, edge);
                    Check(node != 0, "Failed to allocate edge fixture");
                }
                FN(0x50f90, AdvanceRejoinEdge, EdgeFn)(edge, 256);
                Compare();
            }
        }
    }
    for (g_side = 0; g_side < 2; g_side++) {
        Reset();
        FN(0x50f90, AdvanceRejoinEdge, EdgeFn)(0, 256);
        Compare();
    }
}

static void TestHazards(void)
{
    int count, i, level, pass;
    DWORD value;
    for (g_seed = 0; g_seed < 32; g_seed++) {
        for (level = 0; level < 7; level++) {
            for (pass = 0; pass < 3; pass++) {
                for (g_side = 0; g_side < 2; g_side++) {
                    Reset();
                    count = g_seed % 17;
                    g_work.chunk[2] = count;
                    (g_side ? g_abLocalPlayer : g_image + 0xb8a10)[2] = (BYTE)level;
                    for (i = 0; i < count; i++) {
                        value = 0x9e3779b9UL * (i + g_seed + 1);
                        g_work.chunk[4 + i * 2] = value;
                        g_work.chunk[5 + i * 2] = (i % 8) << 12 | i;
                    }
                    if (!pass) FN(0x51ee0, RandomizeHazardRecords, ChunkFn)(g_work.chunk);
                    else if (pass == 1) FN(0x51fc0, SortHazardRecords, ChunkFn)(g_work.chunk);
                    else FN(0x52040, PrepareHazardRecords, ChunkFn)(g_work.chunk);
                    if (pass) {
                        for (i = 1; i < count; i++) {
                            Check((g_work.chunk[4 + (i - 1) * 2] & TILE_HAZARD_POSITION_MASK) <=
                                  (g_work.chunk[4 + i * 2] & TILE_HAZARD_POSITION_MASK), "Hazards not sorted");
                        }
                    }
                    Compare();
                }
            }
        }
    }
    for (g_side = 0; g_side < 2; g_side++) {
        Reset();
        FN(0x52040, PrepareHazardRecords, ChunkFn)(0);
        g_work.chunk[2] = (DWORD)-1;
        FN(0x52040, PrepareHazardRecords, ChunkFn)(g_work.chunk);
        Compare();
    }
}

static void TestFinish(void)
{
    int level, encoded;
    DWORD *entry;
    for (level = 0; level < 8; level++) {
        for (encoded = 0; encoded < 256; encoded++) {
            for (g_side = 0; g_side < 2; g_side++) {
                Reset();
                (g_side ? g_abLocalPlayer : g_image + 0xb8a10)[2] = (BYTE)level;
                g_work.chunk[2] = 2;
                entry = g_work.chunk + 5;
                entry[0] = 0x12345678;
                ((BYTE *)entry)[8] = 5;
                ((BYTE *)entry)[9] = (BYTE)encoded;
                entry += 3;
                entry[0] = 0x11223344;
                ((BYTE *)entry)[8] = TILE_EVENT_FINISH;
                ((BYTE *)entry)[9] = (BYTE)encoded;
                g_result[0] = FN(0x525c0, FindFinishTile, EventFn)(g_work.chunk);
                Check(g_result[0] == (encoded == level + 1 ? 0x11223344UL : 0), "Wrong finish event selected");
                g_result[1] = FN(0x525c0, FindFinishTile, EventFn)(0);
                g_work.chunk[2] = 0;
                g_result[2] = FN(0x525c0, FindFinishTile, EventFn)(g_work.chunk);
                Compare();
            }
        }
    }
}

static void TestCopy(void)
{
    static const int selectors[] = { 0, 1, 2, 127, 128, 255 };
    int kind, select, count, i;
    DWORD *node;
    for (kind = 1; kind <= 2; kind++) {
        for (select = 0; select < 6; select++) {
            for (count = -1; count <= 32; count++) {
                for (g_side = 0; g_side < 2; g_side++) {
                    Reset();
                    node = g_work.nodes[0];
                    node[0] = kind;
                    node[2] = (DWORD)g_work.nodes[1];
                    node[3] = (DWORD)g_work.nodes[2];
                    node[5] = count * 256;
                    node[6] = selectors[select];
                    for (i = 0; i < 2; i++) {
                        g_work.nodes[i + 1][4] = (DWORD)g_work.segments[i];
                        g_work.nodes[i + 1][5] = 48 + i;
                        g_work.segments[i][1] = (DWORD)g_work.paths[i];
                        memset(g_work.paths[i], 17 + i * 31, sizeof(g_work.paths[i]));
                    }
                    FN(0x53d10, CopyForkGrades, ChunkFn)(node);
                    Compare();
                }
            }
        }
    }
}

static void SetupTree(int mode)
{
    int i;
    memset(g_work.nodes, 0, sizeof(g_work.nodes));
    memset(g_work.segments, 0, sizeof(g_work.segments));
    for (i = 0; i < 8; i++) {
        g_work.nodes[i][4] = (DWORD)g_work.segments[i];
        g_work.nodes[i][5] = 100 + i * 20;
        g_work.nodes[i][2] = (DWORD)g_work.nodes[i < 7 ? i + 1 : 0];
    }
    g_work.nodes[1][0] = COURSE_NODE_SPLIT;
    g_work.nodes[1][2] = (DWORD)g_work.nodes[2];
    g_work.nodes[1][3] = (DWORD)g_work.nodes[3];
    ((BYTE *)g_work.nodes[1])[0x18] = mode & 1;
    ((BYTE *)g_work.nodes[1])[0x19] = 1 - (mode & 1);
    g_work.nodes[2][2] = (DWORD)g_work.nodes[4];
    g_work.nodes[3][2] = (DWORD)g_work.nodes[4];
    g_work.nodes[4][0] = COURSE_NODE_MERGE;
    g_work.nodes[4][4] = (DWORD)g_work.nodes[5];
    g_work.nodes[5][2] = (DWORD)g_work.nodes[0];
    if (mode & 2) g_work.segments[3][11] = 50;
    if (mode & 4) g_work.segments[5][11] = 75;
    if (mode & 8) {
        g_work.nodes[3][1] = TILE_FINISH_DISTANCE_SET;
        g_work.segments[3][10] = (DWORD)-1234;
    }
    if (mode & 16) g_work.nodes[5][0] = COURSE_NODE_TYPE3;
}

static void TestTree(void)
{
    static const int distances[] = { -1, 0, 1, 0x4000 };
    int mode, d;
    for (mode = 0; mode < 32; mode++) {
        for (d = 0; d < 4; d++) {
            for (g_side = 0; g_side < 2; g_side++) {
                Reset();
                SetupTree(mode);
                g_result[0] = FN(0x53f40, CalculateSegmentFinishDistances, DistanceFn)(g_work.nodes[0], distances[d]);
                g_result[1] = FN(0x53f40, CalculateSegmentFinishDistances, DistanceFn)(g_work.nodes[0], 0);
                FN(0x54040, MarkTileNode, MarkFn)(g_work.nodes[0], 0, 0);
                FN(0x54040, MarkTileNode, MarkFn)(g_work.nodes[0], 0, 0);
                Check((g_work.nodes[0][1] & TILE_BRANCH_BOTH) == TILE_BRANCH_BOTH, "Root branch mark missing");
                Check((g_work.nodes[2][1] & TILE_BRANCH_BOTH) == TILE_BRANCH_FIRST &&
                      (g_work.nodes[3][1] & TILE_BRANCH_BOTH) == TILE_BRANCH_SECOND, "Fork branch marks wrong");
                Check(g_work.segments[2][8] == (DWORD)g_work.nodes[1] &&
                      g_work.segments[3][8] == (DWORD)g_work.nodes[1], "Fork ownership wrong");
                Compare();
            }
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: TILEPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Redirect(0x14910, PoolAlloc);
    Redirect(0x14980, PoolFree);
    Redirect(0x41750, GetRandomInt);
    TestReset();
    TestPool();
    TestAdvance();
    TestHazards();
    TestFinish();
    TestCopy();
    TestTree();
    printf("Tile core: %d paired retail/C cases passed\n", g_case);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
