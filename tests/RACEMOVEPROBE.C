#include "RETAIL.H"
#include "../src/RACEMOVE.H"
#include "../src/TILEFORK.H"
#include <limits.h>
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall MoveRacerForward(struct Entity *pRacer, int nDistance, BYTE bIntegrate);

struct Racer *g_pPlayerRacer, *g_pCopRacer;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
DWORD g_dwFrameCounter;
signed char g_abNetworkRacerOwner[16];
RaceStatePacket g_aNetSendFork[16];
int g_nRacerAcceleration;
void __fastcall UpdateRacerVerticalMotion(struct Entity *pRacer) { Fail("Unexpected vertical motion"); }
void __fastcall QueueAudioEvent(DWORD dwType, const DWORD *pPosition, const DWORD *pVelocity) { Fail("Unexpected hazard voice"); }
void __fastcall ThrowRiderFromBike(struct Racer *pBike, const int *pRiderImpulse, const int *pBikeImpulse, int nReason) { Fail("Unexpected rider ejection"); }
void __fastcall UpdateRacerSteering(struct Racer *pBike) { Fail("Unexpected racer steering"); }
signed char g_abNetPaceCorrections[16];
BYTE g_bDemoMode;
extern int g_nForkCommandIndex, g_anQuarterSine[1024];

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define FN(rva, fn, type) (g_side ? (type)fn : (type)(g_image + (rva)))
#define GLOBAL(type, name, rva) (*(type *)(g_side ? (BYTE *)&name : g_image + (rva)))
#define ARRAY(type, name, rva) ((type *)(g_side ? (BYTE *)name : g_image + (rva)))

// Production definitions whose header prototypes now live in build-time records.
void __fastcall BuildForkChoiceMessage(struct Racer *pRacer, int nBranch, int nPosition);
void __fastcall LatchForkBranch(int nBranch);
void __fastcall ShiftRacerPosition(struct Entity *pRacer, int nDistance, BYTE bIntegrate);
void __fastcall UpdateRacerNode(struct Entity *pRacer, int nDistance);

typedef void (__fastcall *RacerFn)(BYTE *);
typedef void (__fastcall *NodeFn)(BYTE *, int);
typedef void (__fastcall *MoveFn)(BYTE *, int, BYTE);
typedef void (__fastcall *PacketFn)(BYTE *, int, int);
typedef void (__fastcall *ThemeFn)(int);

typedef struct Fixture {
    BYTE racer[0x32c], bike[0x32c], player[0x32c], remote[0x32c];
    BYTE tiles[2][16][0x164];
} Fixture;
typedef struct SendTrace {
    DWORD slot;
    BYTE packet[24];
    int position, stepToZ, pendingBranch;
} SendTrace;
static Fixture g_work, g_saved;
static SendTrace g_trace[256], g_savedTrace[256];
static BYTE g_imageState[2 * STRIP_BUFFER_SIZE + sizeof(g_aNetSendFork) + 64], g_savedState[sizeof(g_imageState)];
static BYTE *g_image;
static int g_side, g_seed, g_cases, g_sends;
static unsigned int g_random;
static const char *g_label;

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Racer movement %s case=%d seed=%d side=%d\n", g_label, g_cases, g_seed, g_side);
        Fail(message);
    }
}

static void Equal(const void *a, const void *b, unsigned int size, const char *message)
{
    unsigned int i;
    if (!memcmp(a, b, size)) return;
    for (i = 0; i < size; ++i) if (((BYTE *)a)[i] != ((BYTE *)b)[i]) {
        fprintf(stderr, "Offset 0x%x: retail=%02x C=%02x\n", i, ((BYTE *)a)[i], ((BYTE *)b)[i]);
        break;
    }
    Check(0, message);
}

static unsigned int Next(void)
{
    g_random = g_random * 1664525UL + 1013904223UL;
    return g_random;
}

static void Fill(void *buffer, unsigned int size)
{
    BYTE *p = (BYTE *)buffer;
    while (size--) *p++ = (BYTE)(Next() >> 24);
}

static void Redirect(DWORD rva, void *target)
{
    BYTE *p = g_image + rva;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)target - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

BYTE g_abLocalPlayer[32];
int g_nFinishLinePosition;
int g_nRenderFarClip;
int g_nTrackPosition;
int g_nTrackScrollBase;
struct ObjList *g_pTilePool;
struct TileNode *g_pTileTreeRoot;
void __fastcall AdvanceEventState(int *pState, int nStep) { Fail("Unexpected AdvanceEventState in the racer movement probe"); }
void __fastcall AdvanceHazardState(int *pState, int nStep) { Fail("Unexpected AdvanceHazardState in the racer movement probe"); }
void __fastcall AdvanceLaneState(int *pState, int nStep) { Fail("Unexpected AdvanceLaneState in the racer movement probe"); }
void __fastcall AdvancePathState(int *pState, int nStep) { Fail("Unexpected AdvancePathState in the racer movement probe"); }
void __fastcall AdvanceResidencyState(int *pState, int nStep) { Fail("Unexpected AdvanceResidencyState in the racer movement probe"); }
void __fastcall AdvanceSceneryState(int *pState, int nStep) { Fail("Unexpected AdvanceSceneryState in the racer movement probe"); }
void __fastcall AdvanceShoulderState(int *pState, int nStep) { Fail("Unexpected AdvanceShoulderState in the racer movement probe"); }
void __fastcall AdvanceTileTypeState(int *pState, int nStep) { Fail("Unexpected AdvanceTileTypeState in the racer movement probe"); }
int *__fastcall CreateEventState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateEventState in the racer movement probe"); return 0; }
int *__fastcall CreateHazardState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateHazardState in the racer movement probe"); return 0; }
int *__fastcall CreateLaneState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateLaneState in the racer movement probe"); return 0; }
int *__fastcall CreatePathState(int *pState, BYTE *pChunk) { Fail("Unexpected CreatePathState in the racer movement probe"); return 0; }
int *__fastcall CreateResidencyState(int *pState, BYTE *pChunk, BYTE bForward) { Fail("Unexpected CreateResidencyState in the racer movement probe"); return 0; }
int *__fastcall CreateSceneryState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateSceneryState in the racer movement probe"); return 0; }
int *__fastcall CreateShoulderState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateShoulderState in the racer movement probe"); return 0; }
int *__fastcall CreateTileTypeState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateTileTypeState in the racer movement probe"); return 0; }
void __fastcall InitEventState(int *pState, BYTE *pChunk, BYTE bStart) { Fail("Unexpected InitEventState in the racer movement probe"); }
void __fastcall InitHazardState(int *pState, BYTE *pChunk, int nLength, BYTE bStart) { Fail("Unexpected InitHazardState in the racer movement probe"); }
void __fastcall InitLaneState(int *pState, BYTE *pChunk, BYTE bStart) { Fail("Unexpected InitLaneState in the racer movement probe"); }
void __fastcall InitPathState(int *pState, BYTE *pChunk, BYTE bStart) { Fail("Unexpected InitPathState in the racer movement probe"); }
void __fastcall InitResidencyState(int *pState, BYTE *pChunk, int nPosition) { Fail("Unexpected InitResidencyState in the racer movement probe"); }
void __fastcall InitSceneryState(int *pState, BYTE *pChunk, BYTE bStart) { Fail("Unexpected InitSceneryState in the racer movement probe"); }
void __fastcall InitShoulderState(int *pState, BYTE *pChunk, BYTE bStart) { Fail("Unexpected InitShoulderState in the racer movement probe"); }
void __fastcall InitTileTypeState(int *pState, BYTE *pChunk, int nPosition) { Fail("Unexpected InitTileTypeState in the racer movement probe"); }
BYTE *__fastcall AllocateEntity(struct ObjList *pPool, BYTE *pTemplate, int nLane, int nOffset, struct RoadTile *pTile) { Fail("Unexpected AllocateEntity in the racer movement probe"); return 0; }
void __fastcall DestroyObjectPool(struct ObjList *pPool) { Fail("Unexpected DestroyObjectPool in the racer movement probe"); }
void __fastcall GetEventData(int *pState, BYTE *pType, BYTE *pParam0, BYTE *pParam1, BYTE *pParam2) { Fail("Unexpected GetEventData in the racer movement probe"); }
DWORD __fastcall GetEventFlags(int *pState) { Fail("Unexpected GetEventFlags in the racer movement probe"); return 0; }
void __fastcall GetLaneCounts(int *pState, int *pLeft, int *pRight) { Fail("Unexpected GetLaneCounts in the racer movement probe"); }
void __fastcall GetPathCurveAndGrade(int *pState, int *pCurve, int *pGrade) { Fail("Unexpected GetPathCurveAndGrade in the racer movement probe"); }
int __fastcall GetPathElevation(int *pState) { Fail("Unexpected GetPathElevation in the racer movement probe"); return 0; }
void __fastcall GetShoulderData(int *pState, int *pWidths, int *pHeights, BYTE *pEdgeSprite) { Fail("Unexpected GetShoulderData in the racer movement probe"); }
void __fastcall PlaceTileHazards(int *pState, BYTE *pTile) { Fail("Unexpected PlaceTileHazards in the racer movement probe"); }
void __fastcall PlaceTileScenery(int *pState, struct RoadTile *pTile) { Fail("Unexpected PlaceTileScenery in the racer movement probe"); }
int __fastcall ProcessTileType(int *pState, struct RoadTile *pTile) { Fail("Unexpected ProcessTileType in the racer movement probe"); return 0; }
void __fastcall ProcessTrafficZoneRecord(struct EventRecord *pRecord, struct RoadTile *pTile) { Fail("Unexpected ProcessTrafficZoneRecord in the racer movement probe"); }
void ReleaseRejoinEdges(void) { Fail("Unexpected ReleaseRejoinEdges in the racer movement probe"); }
void __fastcall ReleaseTreeSnapshots(struct TileNode *pNode) { Fail("Unexpected ReleaseTreeSnapshots in the racer movement probe"); }
void SegmentUpdateStub(void) { Fail("Unexpected SegmentUpdateStub in the racer movement probe"); }
void __fastcall SetSceneryAndHazardHeights(struct RoadTile *pTile) { Fail("Unexpected SetSceneryAndHazardHeights in the racer movement probe"); }
void TileResidencyStub(void) { Fail("Unexpected TileResidencyStub in the racer movement probe"); }
void __fastcall UpdateTileRenderState(struct RoadTile *pTile) { Fail("Unexpected UpdateTileRenderState in the racer movement probe"); }
void __fastcall AdvanceRejoinEdge(int nEdge, int nDistance) { Fail("Unexpected AdvanceRejoinEdge in the racer movement probe"); }
BYTE __fastcall AdvanceTileStrip(int *pStrip, int nStep) { Fail("Unexpected AdvanceTileStrip in the racer movement probe"); return 0; }
DWORD *__fastcall PoolAlloc(unsigned int nBytes) { Fail("Unexpected PoolAlloc in the racer movement probe"); return 0; }

void __fastcall RouteNetworkMessage(int nClient, DWORD dwTag, const void *pData, DWORD dwSize)
{
    BYTE *pBase = ARRAY(BYTE, g_aNetSendFork, 0xc4180);
    SendTrace *pTrace;
    Check(nClient == 0 && dwTag == 11 && dwSize == 24, "Wrong fork send metadata");
    Check((DWORD)pData - (DWORD)pBase < sizeof(g_aNetSendFork), "Wrong fork send slot");
    Check(g_sends < COUNT(g_trace), "Too many sends");
    pTrace = &g_trace[g_sends++];
    pTrace->slot = ((DWORD)pData - (DWORD)pBase) / 24;
    memcpy(pTrace->packet, pData, 24);
    pTrace->position = *(int *)(g_work.racer + 0x1c);
    pTrace->stepToZ = *(int *)(g_work.racer + 0x138);
    pTrace->pendingBranch = GLOBAL(int, g_nLatchedForkBranch, 0x76ce4);
}

static void Reset(int forks)
{
    int side, i;
    BYTE *p;
    g_random = g_seed + 1;
    Fill(&g_work, sizeof(g_work));
    Fill(ARRAY(BYTE, g_TileStripReverseTraversal, 0x9ea20), STRIP_BUFFER_SIZE);
    Fill(ARRAY(BYTE, g_TileStripForwardTraversal, 0x9ee30), STRIP_BUFFER_SIZE);
    Fill(ARRAY(BYTE, g_aNetSendFork, 0xc4180), sizeof(g_aNetSendFork));
    memset(g_trace, 0, sizeof(g_trace));
    memset(g_imageState, 0, sizeof(g_imageState));
    g_sends = 0;
    GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = g_work.racer;
    GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = 0;
    GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = 0;
    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = 0;
    GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = 0xfffffff0 + (g_seed & 31);
    GLOBAL(int, g_nForkCommandIndex, 0x6cf28) = g_seed;
    GLOBAL(BYTE, g_bForkBranchLatched, 0x76cd4) = 0x55;
    GLOBAL(int, g_nLatchedForkBranch, 0x76ce4) = 0x76543210;
    GLOBAL(int, g_nRacerAcceleration, 0xc3cec) = 0;
    memset(ARRAY(BYTE, g_abNetworkRacerOwner, 0xc4fb0), 0xff, sizeof(g_abNetworkRacerOwner));
    ARRAY(int, g_TileStripReverseTraversal, 0x9ea20)[7] = g_seed % 4;
    ARRAY(int, g_TileStripForwardTraversal, 0x9ee30)[7] = (g_seed / 4) % 4;
    for (side = 0; side < 2; ++side) for (i = 0; i < 16; ++i) {
        p = g_work.tiles[side][i];
        *(BYTE **)(p + 8) = g_work.tiles[side][(i + 1) & 15];
        *(BYTE **)(p + 12) = g_work.tiles[forks ? 1 - side : side][(i + 1) & 15];
        *(BYTE **)(p + 0x18) = g_work.tiles[side][(i - 1) & 15];
        *(BYTE **)(p + 0x1c) = g_work.tiles[forks ? 1 - side : side][(i - 1) & 15];
        *(int *)(p + 0xe4) = side ? -3 : 3;
        *(int *)(p + 0xb4) = (int)(Next() & 0xffffff) - 0x800000;
        *(int *)(p + 0xb8) = (int)(Next() & 0xffff) - 0x8000;
        *(int *)(p + 0xbc) = (int)(Next() & 0xffff) - 0x8000;
    }
    *(BYTE **)(g_work.racer + 0x2c) = g_work.tiles[0][0];
    *(BYTE **)(g_work.racer + 0x140) = g_work.tiles[0][0];
    *(BYTE **)(g_work.racer + 0x13c) = g_work.tiles[1][15];
    *(int *)(g_work.racer + 0x1c) = 100;
    *(int *)(g_work.racer + 0x28) = 0;
    *(int *)(g_work.racer + 0xc4) = MOVEMENT_BIKE;
    *(int *)(g_work.racer + 0x324) = 0;
    g_work.racer[0x328] = (BYTE)(g_seed & 15);
    g_work.player[0x328] = 7;
    g_work.bike[0x328] = 3;
    *(BYTE **)(g_work.racer + 0x1c4) = g_work.bike;
    *(BYTE **)(g_work.racer + 0x1d8) = g_work.remote;
}

static void Compare(void)
{
    BYTE *p = g_imageState;
    memcpy(p, ARRAY(BYTE, g_TileStripReverseTraversal, 0x9ea20), STRIP_BUFFER_SIZE);
    p += STRIP_BUFFER_SIZE;
    memcpy(p, ARRAY(BYTE, g_TileStripForwardTraversal, 0x9ee30), STRIP_BUFFER_SIZE);
    p += STRIP_BUFFER_SIZE;
    memcpy(p, ARRAY(BYTE, g_aNetSendFork, 0xc4180), sizeof(g_aNetSendFork));
    p += sizeof(g_aNetSendFork);
    *(int *)(p + 0) = GLOBAL(int, g_nLatchedForkBranch, 0x76ce4);
    p[4] = GLOBAL(BYTE, g_bForkBranchLatched, 0x76cd4);
    *(int *)(p + 8) = GLOBAL(int, g_nForkCommandIndex, 0x6cf28);
    *(int *)(p + 12) = g_sends;
    *(int *)(p + 16) = GLOBAL(int, g_nRacerAcceleration, 0xc3cec);
    memcpy(p + 20, ARRAY(BYTE, g_abNetworkRacerOwner, 0xc4fb0), sizeof(g_abNetworkRacerOwner));
    if (!g_side) {
        memcpy(&g_saved, &g_work, sizeof(g_work));
        memcpy(g_savedState, g_imageState, sizeof(g_imageState));
        memcpy(g_savedTrace, g_trace, sizeof(g_trace));
    } else {
        Equal(&g_saved, &g_work, sizeof(g_work), "Movement fixture differs");
        Equal(g_savedState, g_imageState, sizeof(g_imageState), "Movement globals differ");
        Equal(g_savedTrace, g_trace, sizeof(g_trace), "Movement send trace differs");
        ++g_cases;
    }
}

static void TestTheme(void)
{
    static const int states[] = {INT_MIN, -1, 0, 1, 2, 3, INT_MAX};
    int a, b, branch;
    g_label = "pending fork selection";
    for (a = 0; a < COUNT(states); ++a) for (b = 0; b < COUNT(states); ++b) {
        for (branch = 0; branch < COUNT(states); ++branch) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = a * 100 + b * 10 + branch;
            Reset(0);
            ARRAY(int, g_TileStripReverseTraversal, 0x9ea20)[7] = states[a];
            ARRAY(int, g_TileStripForwardTraversal, 0x9ee30)[7] = states[b];
            FN(0x540e0, LatchForkBranch, ThemeFn)(states[branch]);
            Compare();
        }
    }
}

static void TestPackets(void)
{
    static const int values[] = {INT_MIN, -257, -1, 0, 1, 255, 256, INT_MAX};
    int mode, slot, branch, index, send;
    g_label = "racer fork packets";
    for (mode = 0; mode < 4; ++mode) for (slot = 0; slot < 16; ++slot) {
        for (branch = 0; branch < COUNT(values); ++branch) for (index = 0; index < COUNT(values); ++index) {
            for (send = 0; send < 2; ++send) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = mode * 10000 + slot * 100 + branch * 10 + index;
                Reset(0);
                GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 1);
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 2);
                GLOBAL(int, g_nForkCommandIndex, 0x6cf28) = values[index];
                g_work.racer[0x328] = (BYTE)slot;
                if (send) FN(0x32cb0, SendForkChoice, PacketFn)(mode ? g_work.racer : 0, values[branch], values[7 - index]);
                else FN(0x32d00, BuildForkChoiceMessage, PacketFn)(mode ? g_work.racer : 0, values[branch], values[7 - index]);
                Check(g_sends == (mode && send ? 1 : 0), "Wrong send count");
                Compare();
            }
        }
    }
}

static void TestStepIntegration(void)
{
    static const int positions[] = {INT_MIN, INT_MIN + 1, -513, -257, -256, -1, 0, 1, 255, 256, 511, INT_MAX};
    static const int slopes[] = {INT_MIN, INT_MAX, -65537, -257, -1, 0, 1, 255, 256, 65537};
    int a, b, slope, alias;
    g_label = "step curve and grade integration";
    for (a = 0; a < COUNT(positions); ++a) for (b = 0; b < COUNT(positions); ++b) {
        for (slope = 0; slope < COUNT(slopes); ++slope) for (alias = 0; alias < 2; ++alias) {
            for (g_side = 0; g_side < 2; ++g_side) {
                BYTE *pOld, *pNew;
                g_seed = a * 1000 + b * 100 + slope * 10 + alias;
                Reset(0);
                pNew = g_work.tiles[0][0];
                pOld = alias ? pNew : g_work.tiles[1][15];
                *(BYTE **)(g_work.racer + 0x13c) = pOld;
                *(int *)(g_work.racer + 0x134) = positions[a];
                *(int *)(g_work.racer + 0x138) = positions[b];
                *(int *)(pOld + 0xb4) = slopes[slope];
                *(int *)(pNew + 0xb4) = slopes[9 - slope];
                *(int *)(pNew + 0xb8) = slopes[slope];
                *(int *)(pOld + 0xbc) = slopes[slope];
                FN(0x394c0, IntegrateStepCurveAndGrade, RacerFn)(g_work.racer);
                Compare();
            }
        }
    }
}

static void TestMovement(void)
{
    static const int positions[] = {INT_MIN, INT_MIN + 255, -513, -256, -1, 0, 1, 255, 256, 4095, INT_MAX};
    static const int distances[] = {INT_MIN, -1025, -512, -257, -256, -255, -1, 0, 1, 255, 256, 257, 512, 1025};
    static const int lanes[] = {-769, -768, -767, 767, 768, 769};
    int a, b, graph, lane, kind, fn;
    g_label = "node and multi-tile motion";
    for (a = 0; a < COUNT(positions); ++a) for (b = 0; b < COUNT(distances); ++b) {
        for (graph = 0; graph < 4; ++graph) for (lane = 0; lane < COUNT(lanes); ++lane) {
            for (kind = 0; kind < 4; ++kind) for (fn = 0; fn < 4; ++fn) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = a * 10000 + b * 1000 + graph * 100 + lane * 10 + kind;
                Reset(graph & 1);
                GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = graph & 2 ? g_work.player : g_work.racer;
                GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(kind & 1);
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(kind & 2);
                *(int *)(g_work.racer + 0x1c) = positions[a];
                *(int *)(g_work.racer + 0x28) = lanes[lane];
                *(int *)(g_work.racer + 0x324) = kind < 2 ? 0 : -1;
                *(int *)(g_work.racer + 0xc4) = kind & 1 ? MOVEMENT_RIDER : MOVEMENT_BIKE;
                if (fn == 0) FN(0x39390, UpdateRacerNode, NodeFn)(g_work.racer, distances[b]);
                else if (fn == 1) FN(0x39250, ShiftRacerPosition, MoveFn)(g_work.racer, distances[b], 0xff);
                else FN(0x39270, MoveRacerForward, MoveFn)(g_work.racer, distances[b], (BYTE)(fn == 3 ? 0xff : 0));
                Compare();
            }
        }
    }
}

static void TestPhysics(void)
{
    static const int speeds[] = {INT_MIN, INT_MAX, -4097, -513, -1, 0, 1, 512, 4097};
    static const int steps[] = {0, 1, 2, 16, INT_MIN, INT_MAX};
    static const int impulses[] = {INT_MIN, INT_MAX, -513, -1, 0, 1, 513};
    int scenario, repeat, step;
    g_label = "physics and remote ownership";
    for (scenario = 0; scenario < 12000; ++scenario) for (repeat = 1; repeat <= 3; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            int mode, owner;
            g_seed = scenario;
            Reset(1);
            mode = scenario % 9;
            owner = (scenario / 9) % 4;
            GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = g_work.player;
            GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = mode & 1 ? g_work.bike : (mode & 2 ? g_work.player : 0);
            ARRAY(BYTE, g_abNetworkRacerOwner, 0xc4fb0)[3] = (BYTE)(owner == 0 ? 7 : owner == 1 ? 0xff : 3);
            *(int *)(g_work.bike + 0x324) = mode % 3 - 1;
            *(int *)(g_work.racer + 0xc4) = mode < 6 ? MOVEMENT_RIDER : MOVEMENT_BIKE;
            *(int *)(g_work.racer + 0x1c) = (scenario & 511) - 256;
            *(int *)(g_work.racer + 0xec) = speeds[scenario % COUNT(speeds)];
            *(int *)(g_work.racer + 0x18) = steps[(scenario / 7) % COUNT(steps)];
            *(int *)(g_work.racer + 0x128) = scenario % 7 ? (scenario * 0x3519f) : 0;
            *(int *)(g_work.racer + 0x184) = impulses[(scenario / 2) % COUNT(impulses)];
            *(int *)(g_work.racer + 0x188) = impulses[(scenario / 3) % COUNT(impulses)];
            *(int *)(g_work.racer + 0x18c) = impulses[(scenario / 5) % COUNT(impulses)];
            g_work.racer[0x19c] = scenario & 1 ? 0xff : 0;
            GLOBAL(int, g_nRacerAcceleration, 0xc3cec) = impulses[(scenario / 11) % COUNT(impulses)];
            *(int *)(g_work.remote + 0x1dc) = *(int *)(g_work.racer + 0x1c) + (scenario % 2305) - 1152;
            *(int *)(g_work.remote + 0x1d8) = (scenario % 2049) - 1024;
            *(int *)(g_work.remote + 0x1ec) = (int)Next();
            for (step = 0; step < repeat; ++step) FN(0x39920, IntegratePassiveMotion, RacerFn)(g_work.racer);
            Compare();
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Expected retail executable path");
    g_image = MapRetail(argv[1]);
    g_label = "sine image";
    Equal(g_image + 0x75768, g_anQuarterSine, sizeof(g_anQuarterSine), "Sine table differs");
    Redirect(0x30530, RouteNetworkMessage);
    TestTheme();
    TestPackets();
    TestStepIntegration();
    TestMovement();
    TestPhysics();
    printf("Racer movement: %d paired retail/C cases passed; real movement, fork and sine bodies, transport boundary recorded.\n", g_cases);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
