#include "RETAIL.H"
#include "../src/TILEFORK.H"
#include "../src/TILECORE.H"
#include "../src/RACEWIRE.H"

#define RACE_COMMAND_BRANCHES 4

#pragma pack(push, 1)
typedef struct RaceCommandSlot {
    int anBranch[RACE_COMMAND_BRANCHES];   // 0x00, -1 when cleared
    int anPosition[RACE_COMMAND_BRANCHES]; // 0x10
    BYTE abValid[RACE_COMMAND_BRANCHES];   // 0x20
} RaceCommandSlot;
#pragma pack(pop)

struct Racer *g_pPlayerRacer, *g_pCopRacer;
struct RacerTable g_apRacers;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork, g_abLocalPlayer[32];
signed char g_abNetworkRacerOwner[16];
DWORD g_dwFrameCounter, g_dwMafRequestWrite, g_adwMafBankLock[4];
int g_nMafSeekError, g_anMafBankFamily[4];
RaceStatePacket g_aNetSendRaceCommand[16], g_aNetRecvRaceCommand[16];
extern int g_nForkCommandIndex, DAT_004c4300[16], g_aCameraScrollBases[16], g_aMafRequestRingSlots[8][3];
extern RaceCommandSlot g_aRaceCommandSlots[16];
extern BYTE g_bTrackWalkCompleted, g_bTileRenderingInitialized;
void __fastcall SendForkCommand(int, int, BYTE);
void __fastcall UpdateRaceCommands(int, int);
void __fastcall BuildForkCommandMessage(BYTE *, int, int, BYTE);
int GetForkCommandIndex(void);
void AdvanceForkCommandIndex(void);

static BYTE *g_image;
static int g_side, g_case, g_seed, g_failAt, g_allocations, g_used, g_traceCount;
static const char *g_label;
static DWORD g_rng, g_randomCalls, g_events;
static DWORD g_arena[8192], g_savedArena[8192], g_trace[8192], g_savedTrace[8192];
static int g_strip[260], g_savedStrip[260];
static DWORD g_steps[512][264];
static int g_stepIndex;
static DWORD g_nodes[7][8], g_savedNodes[7][8], g_sgs[7][13], g_savedSgs[7][13];
static DWORD g_chunks[7][8][256], g_savedChunks[7][8][256];
static BYTE g_bikes[16][0x32c], g_savedBikes[16][0x32c], g_tile[0x164], g_savedTile[0x164];
static DWORD g_result[32], g_savedResult[32];
static BYTE g_net[1600], g_savedNet[1600];

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define FN(rva, fn, type) (g_side ? (type)fn : (type)(g_image + (rva)))
#define GLOBAL(type, name, rva) (*(type *)(g_side ? (BYTE *)&name : g_image + (rva)))
#define ARRAY(type, name, rva) ((type *)(g_side ? (BYTE *)name : g_image + (rva)))
typedef BYTE (__fastcall *MoveFn)(int *, int);
typedef void (__fastcall *SeekFn)(int *, int);
typedef BYTE (__fastcall *WalkFn)(DWORD *);
typedef BYTE (__fastcall *SnapshotFn)(DWORD *, int);
typedef int *(__fastcall *CreateFn)(int *, DWORD *, BYTE);
typedef void (__fastcall *BindFn)(int *, DWORD *, BYTE);
typedef void (__fastcall *CollapseFn)(int *);
typedef BYTE (__fastcall *IsFn)(int *);
typedef void (__fastcall *FlagFn)(int *, BYTE);
typedef void (__fastcall *SendFn)(int, int, BYTE);
typedef void (__fastcall *CommandFn)(int, int);
typedef void (__fastcall *PacketFn)(BYTE *, int, int, BYTE);
typedef int (__fastcall *ShapeFn)(int *, BYTE *);
typedef void (__fastcall *ShoulderDataFn)(int *, int *, int *, BYTE *);

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Fork %s case=%d seed=%d side=%d\n", g_label, g_case, g_seed, g_side);
        Fail(message);
    }
}

static void Equal(void *expected, void *actual, unsigned size, const char *message)
{
    unsigned i;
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

DWORD *__fastcall PoolAlloc(unsigned int size)
{
    DWORD *p;
    ++g_allocations;
    if (g_allocations == g_failAt) return 0;
    Check(!(size & 3) && g_used + (int)size <= sizeof(g_arena), "Unexpected fork allocation");
    p = (DWORD *)((BYTE *)g_arena + g_used);
    g_used += size;
    return p;
}

int GetRandomInt(void)
{
    g_rng = g_rng * 1664525UL + 1013904223UL;
    ++g_randomCalls;
    return (g_rng >> 16) & 0x7fff;
}

int __fastcall GetSurfaceHeightAtOffset(BYTE *pTile, int nLane, int nPosition) { Fail("Unexpected fork height query"); return 0; }
void __fastcall PoolFree(void *pAllocation) { Fail("Unexpected PoolFree in the fork probe"); }

static void Trace(DWORD kind, DWORD a, DWORD b, DWORD c)
{
    Check(g_traceCount + 4 <= COUNT(g_trace), "Fork trace overflow");
    g_trace[g_traceCount++] = kind;
    g_trace[g_traceCount++] = a;
    g_trace[g_traceCount++] = b;
    g_trace[g_traceCount++] = c;
}

// MAF.obj holds the real two; the probe sends both sides to these.
void __fastcall MafStreamSeek(int *);
DWORD *__fastcall MafStreamLoad(int *);
static void RedirectOwn(void *pFunction, void *pTarget)
{
    DWORD old;
    BYTE *p = (BYTE *)pFunction;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) Fail("Cannot redirect a merged unit's function");
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pTarget - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    VirtualProtect(p, 5, old, &old);
}
static void __fastcall ProbeMafStreamSeek(int *request)
{
    Trace(1, request[0], request[1], request[2]);
    GLOBAL(int, g_nMafSeekError, 0x755fc) = 0;
}

static DWORD *__fastcall ProbeMafStreamLoad(int *request)
{
    Trace(2, request[0], request[1], request[2]);
    ARRAY(int, g_anMafBankFamily, 0xb7f10)[request[1]] = request[0];
    ARRAY(DWORD, g_adwMafBankLock, 0x9e630)[request[1]] = 0;
    return (DWORD *)0x12345678;
}

int __fastcall UpdateRacerFinishDistance(BYTE *racer)
{
    Trace(3, (DWORD)racer, 0, 0);
    return 0;
}

void __fastcall RouteNetworkMessage(int client, DWORD tag, const void *data, DWORD size)
{
    Trace(4, client, tag, size);
    Trace(5, GLOBAL(int, g_nForkCommandIndex, 0x6cf28), ((BYTE *)data)[7], ((BYTE *)data)[13]);
    Check(size == 24, "Unexpected fork packet size");
    Check(g_traceCount + 6 <= COUNT(g_trace), "Packet trace overflow");
    memcpy(g_trace + g_traceCount, data, size);
    g_traceCount += 6;
}

static void Reset(void)
{
    int i;
    memset(g_strip, 0xa5, sizeof(g_strip));
    memset(g_arena, 0xa5, sizeof(g_arena));
    memset(g_nodes, 0, sizeof(g_nodes));
    memset(g_sgs, 0, sizeof(g_sgs));
    memset(g_chunks, 0, sizeof(g_chunks));
    memset(g_bikes, 0, sizeof(g_bikes));
    memset(g_trace, 0, sizeof(g_trace));
    memset(g_tile, 0xa5, sizeof(g_tile));
    memset(g_result, 0, sizeof(g_result));
    memset(ARRAY(BYTE *, &g_apRacers, 0xc7f70), 0, sizeof(g_apRacers));
    memset(ARRAY(RaceStatePacket, g_aNetSendRaceCommand, 0xc45c0), 0xa5, sizeof(g_aNetSendRaceCommand));
    memset(ARRAY(RaceStatePacket, g_aNetRecvRaceCommand, 0xc48c0), 0, sizeof(g_aNetRecvRaceCommand));
    memset(ARRAY(int, g_aCameraScrollBases, 0xc4580), 0, sizeof(g_aCameraScrollBases));
    memset(ARRAY(int, DAT_004c4300, 0xc4300), 0, sizeof(DAT_004c4300));
    memset(ARRAY(int, g_aMafRequestRingSlots, 0x9e5d0), 0, sizeof(g_aMafRequestRingSlots));
    GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = 0;
    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = 0;
    GLOBAL(int, g_nForkCommandIndex, 0x6cf28) = 0;
    GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = 0x12345678;
    GLOBAL(BYTE, g_bForkBranchLatched, 0x76cd4) = 0;
    GLOBAL(int, g_nLatchedForkBranch, 0x76ce4) = 0;
    GLOBAL(BYTE, g_bTrackWalkCompleted, 0x9e810) = 0;
    GLOBAL(BYTE, g_bTileRenderingInitialized, 0xb6e54) = 0;
    GLOBAL(DWORD, g_dwMafRequestWrite, 0x755f0) = 0;
    GLOBAL(int, g_nMafSeekError, 0x755fc) = 0;
    memset(ARRAY(BYTE, g_abLocalPlayer, 0xb8a10), 0, 32);
    GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = g_bikes[0];
    GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = 0;
    for (i = 0; i < 16; ++i) {
        RaceCommandSlot *slot = ARRAY(RaceCommandSlot, g_aRaceCommandSlots, 0xc4340) + i;
        memset(slot, 0, sizeof(*slot));
        memset(slot->anBranch, 0xff, sizeof(slot->anBranch));
        ARRAY(signed char, g_abNetworkRacerOwner, 0xc4fb0)[i] = -1;
        g_bikes[i][0x328] = (BYTE)i;
        *(BYTE **)(g_bikes[i] + 0x2fc) = g_bikes[i];
    }
    for (i = 0; i < 4; ++i) {
        ARRAY(int, g_anMafBankFamily, 0xb7f10)[i] = -1;
        ARRAY(DWORD, g_adwMafBankLock, 0x9e630)[i] = 0;
    }
    g_allocations = g_used = g_traceCount = g_stepIndex = 0;
    g_rng = g_seed + 1;
    g_randomCalls = 0;
}

static void Compare(void)
{
    g_result[16] = g_allocations;
    g_result[17] = g_used;
    g_result[18] = g_rng;
    g_result[19] = g_randomCalls;
    g_result[20] = g_traceCount;
    g_result[21] = GLOBAL(BYTE, g_bForkBranchLatched, 0x76cd4);
    g_result[22] = GLOBAL(int, g_nLatchedForkBranch, 0x76ce4);
    g_result[23] = GLOBAL(int, g_nForkCommandIndex, 0x6cf28);
    memcpy(g_net, ARRAY(RaceCommandSlot, g_aRaceCommandSlots, 0xc4340), 576);
    memcpy(g_net + 576, ARRAY(RaceStatePacket, g_aNetSendRaceCommand, 0xc45c0), 384);
    memcpy(g_net + 960, ARRAY(RaceStatePacket, g_aNetRecvRaceCommand, 0xc48c0), 384);
    memcpy(g_net + 1344, ARRAY(int, g_aCameraScrollBases, 0xc4580), 64);
    memcpy(g_net + 1408, ARRAY(int, DAT_004c4300, 0xc4300), 64);
    if (!g_side) {
        memcpy(g_savedStrip, g_strip, sizeof(g_strip));
        memcpy(g_savedArena, g_arena, sizeof(g_arena));
        memcpy(g_savedNodes, g_nodes, sizeof(g_nodes));
        memcpy(g_savedSgs, g_sgs, sizeof(g_sgs));
        memcpy(g_savedChunks, g_chunks, sizeof(g_chunks));
        memcpy(g_savedBikes, g_bikes, sizeof(g_bikes));
        memcpy(g_savedTile, g_tile, sizeof(g_tile));
        memcpy(g_savedResult, g_result, sizeof(g_result));
        memcpy(g_savedTrace, g_trace, sizeof(g_trace));
        memcpy(g_savedNet, g_net, sizeof(g_net));
    } else {
        Equal(g_savedStrip, g_strip, sizeof(g_strip), "Fork strip differs");
        Equal(g_savedArena, g_arena, sizeof(g_arena), "Fork allocation differs");
        Equal(g_savedNodes, g_nodes, sizeof(g_nodes), "Fork nodes differ");
        Equal(g_savedSgs, g_sgs, sizeof(g_sgs), "Fork segment data differs");
        Equal(g_savedChunks, g_chunks, sizeof(g_chunks), "Fork chunks differ");
        Equal(g_savedBikes, g_bikes, sizeof(g_bikes), "Fork racer data differs");
        Equal(g_savedTile, g_tile, sizeof(g_tile), "Tile shape differs");
        Equal(g_savedResult, g_result, sizeof(g_result), "Fork result/global differs");
        Equal(g_savedTrace, g_trace, sizeof(g_trace), "Fork call trace differs");
        Equal(g_savedNet, g_net, sizeof(g_net), "Fork network storage differs");
        ++g_case;
    }
}

static void Graph(int tag, int lane)
{
    int n, i, j;
    BYTE *p;
    for (n = 0; n < 7; ++n) {
        int length = n == 2 || n == 3 ? 192 : 32;
        g_nodes[n][4] = (DWORD)g_sgs[n];
        g_nodes[n][5] = length;
        g_sgs[n][0] = length;
        g_sgs[n][1] = (DWORD)g_chunks[n][0];
        g_sgs[n][2] = (DWORD)g_chunks[n][1];
        g_sgs[n][3] = (DWORD)g_chunks[n][2];
        g_sgs[n][4] = (DWORD)g_chunks[n][3];
        g_sgs[n][5] = (DWORD)g_chunks[n][5];
        g_sgs[n][6] = (DWORD)g_chunks[n][4];
        g_sgs[n][7] = 0;
        g_sgs[n][9] = (DWORD)g_chunks[n][7];
        g_chunks[n][0][2] = length;
        for (i = 0; i <= length; ++i) {
            p = (BYTE *)g_chunks[n][0] + 16 + i * 2;
            p[0] = n == 2 ? (BYTE)-4 : n == 3 ? 5 : 0;
            p[1] = (BYTE)(i % 5 - 2);
        }
        g_chunks[n][1][2] = 1;
        g_chunks[n][1][3] = length;
        g_chunks[n][1][5] = 0x0f02f023;
        g_chunks[n][2][2] = 1;
        g_chunks[n][2][6] = 10000;
        p = (BYTE *)g_chunks[n][3];
        *(int *)p = tag;
        if (tag == STRIP_TAG_RHIL) {
            g_chunks[n][3][2] = 1;
            g_chunks[n][3][5] = 0;
            g_chunks[n][3][6] = length;
            p[28] = 11; p[29] = 12;
            for (j = 0; j < 8; ++j) {
                BYTE *r = p + 32 + j * 8;
                r[0] = 10 + j * 10; r[1] = 15 + j * 10;
                r[2] = 2; r[3] = (BYTE)-4; r[4] = 5; r[5] = 3; r[6] = 2; r[7] = 8;
            }
        } else if (tag == STRIP_TAG_RMTN || tag == STRIP_TAG_RDWD) {
            g_chunks[n][3][3] = 1;
            g_chunks[n][3][4] = 1;
            for (i = 0; i < 2; ++i) {
                BYTE *r = p + 24 + i * 16;
                r[5] = 2; r[6] = 10; r[7] = 2; r[8] = 15; r[9] = 3; r[10] = 2; r[11] = 12;
                *(int *)(r + 12) = 200 + i * 50;
            }
        }
        for (j = 4; j <= 5; ++j) {
            p = (BYTE *)g_chunks[n][j];
            *(int *)(p + 8) = 1;
            *(int *)(p + 16) = 0;
            *(int *)(p + 20) = length;
            p[24] = p[26] = 5 + n;
            p[25] = p[27] = 8 + n;
            if (j == 5) {
                p[28] = p[30] = 12;
                p[29] = p[31] = 16;
                p[32] = 0x32; p[33] = 0x43;
            }
        }
        g_chunks[n][7][2] = 1;
        g_chunks[n][7][3] = length;
        g_chunks[n][7][5] = 17;
        g_chunks[n][7][6] = length;
        g_chunks[n][7][7] = 0x0106;
    }
    g_nodes[0][2] = (DWORD)g_nodes[1];
    g_nodes[0][3] = (DWORD)g_nodes[6];
    g_nodes[1][0] = FORK_NODE_SPLIT;
    g_nodes[1][2] = (DWORD)g_nodes[2];
    g_nodes[1][3] = (DWORD)g_nodes[3];
    g_nodes[1][4] = (DWORD)g_nodes[0];
    g_nodes[1][6] = lane | ((1 - lane) << 8);
    g_nodes[2][2] = g_nodes[3][2] = (DWORD)g_nodes[4];
    g_nodes[2][3] = g_nodes[3][3] = (DWORD)g_nodes[1];
    g_nodes[4][0] = FORK_NODE_MERGE;
    g_nodes[4][2] = (DWORD)g_nodes[2];
    g_nodes[4][3] = (DWORD)g_nodes[3];
    g_nodes[4][4] = (DWORD)g_nodes[5];
    g_nodes[4][6] = lane | ((1 - lane) << 8);
    g_nodes[5][2] = (DWORD)g_nodes[6];
    g_nodes[5][3] = (DWORD)g_nodes[4];
    g_nodes[6][0] = 3;
}

static void TestCollapse(void)
{
    int flag, active, i;
    g_label = "fork collapse";
    for (flag = 0; flag < 3; ++flag) for (active = 0; active < 3; ++active) {
        for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            for (i = 0; i < 260; ++i) g_strip[i] = i * 177 + 13;
            g_strip[1] = active;
            FN(0x53020, SetForkBranchLatched, FlagFn)(0, (BYTE)flag);
            FN(0x52fd0, CollapseStripFork, CollapseFn)(g_strip);
            g_result[0] = FN(0x53d00, IsForwardStrip, IsFn)(g_strip);
            g_result[1] = FN(0x53d00, IsForwardStrip, IsFn)(ARRAY(int, g_TileStripForwardTraversal, 0x9ee30));
            g_result[2] = FN(0x53d00, IsForwardStrip, IsFn)(ARRAY(int, g_TileStripReverseTraversal, 0x9ea20));
            Compare();
        }
    }
}

static void TestWalk(void)
{
    static const int tags[] = {STRIP_TAG_RBLD, STRIP_TAG_RDWD, STRIP_TAG_RMTN, STRIP_TAG_RHIL};
    int t, lane, node, mode;
    g_label = "walk";
    for (t = 0; t < COUNT(tags); ++t) for (lane = 0; lane < 2; ++lane) {
        for (g_failAt = 0; g_failAt < 3; ++g_failAt) for (mode = 0; mode < 4; ++mode) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = t * 100 + lane * 10 + mode;
                Reset(); Graph(tags[t], lane);
                if (mode == 1) g_nodes[5][2] = (DWORD)g_nodes[0];
                if (mode == 2) g_nodes[0][1] = FORK_VISITED;
                g_result[0] = FN(0x53e60, WalkTileTrackTree, WalkFn)(mode == 3 ? 0 : g_nodes[0]);
                if (!g_failAt && mode == 0) {
                    Check(g_result[0] && g_allocations == 2, "Expected two fork snapshots");
                    for (node = 0; node < 6; ++node) Check(g_nodes[node][1] & FORK_VISITED, "Unvisited graph node");
                    Check(g_nodes[1][5] == 0x5100 && g_nodes[4][5] == 0x5100, "Wrong snapshot span");
                }
                Compare();
            }
        }
    }
    g_failAt = 0;
}

static void RecordStep(int *strip, int step)
{
    BYTE result = FN(0x53030, AdvanceTileStrip, MoveFn)(strip, step);
    unsigned event = ((BYTE *)strip)[11];
    Check(g_stepIndex < COUNT(g_steps), "Fork step storage overflow");
    if (!g_side) {
        memcpy(g_steps[g_stepIndex], strip, sizeof(g_strip));
        g_steps[g_stepIndex][260] = g_rng;
        g_steps[g_stepIndex][261] = g_randomCalls;
        g_steps[g_stepIndex][262] = GLOBAL(BYTE, g_bForkBranchLatched, 0x76cd4);
        g_steps[g_stepIndex][263] = GLOBAL(int, g_nLatchedForkBranch, 0x76ce4);
    } else {
        Equal(g_steps[g_stepIndex], strip, sizeof(g_strip), "Intermediate fork step differs");
        Check(g_steps[g_stepIndex][260] == g_rng && g_steps[g_stepIndex][261] == g_randomCalls,
              "Intermediate random state differs");
        Check(g_steps[g_stepIndex][262] == GLOBAL(BYTE, g_bForkBranchLatched, 0x76cd4) &&
              g_steps[g_stepIndex][263] == (DWORD)GLOBAL(int, g_nLatchedForkBranch, 0x76ce4),
              "Intermediate fork globals differ");
    }
    ++g_stepIndex;
    if (step && event < 7) g_events |= 1U << event;
    Trace(6, result, strip[0], ((BYTE *)strip)[11]);
}

static void TestMovement(void)
{
    static const int tags[] = {STRIP_TAG_RBLD, STRIP_TAG_RDWD, STRIP_TAG_RMTN, STRIP_TAG_RHIL};
    int t, lane, forward, lock, fraction, i;
    int *strip;
    g_label = "integrated movement";
    for (t = 0; t < COUNT(tags); ++t) for (lane = 0; lane < 2; ++lane) {
        for (forward = 0; forward < 2; ++forward) for (lock = 0; lock < 2; ++lock) {
            for (fraction = 0; fraction < 2; ++fraction) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = t * 100 + lane * 10 + forward * 4 + lock * 2 + fraction;
                Reset(); Graph(tags[t], lane);
                Check(FN(0x53e60, WalkTileTrackTree, WalkFn)(g_nodes[0]), "Could not walk fixture");
                strip = forward ? ARRAY(int, g_TileStripForwardTraversal, 0x9ee30) : g_strip;
                FN(0x52f50, CreateStrip, CreateFn)(strip, g_nodes[0], (BYTE)forward);
                GLOBAL(BYTE, g_bForkBranchLatched, 0x76cd4) = (BYTE)lock;
                GLOBAL(int, g_nLatchedForkBranch, 0x76ce4) = lane;
                if (fraction) RecordStep(strip, 127);
                RecordStep(strip, 0);
                for (i = 0; i < 250; ++i) RecordStep(strip, 256);
                for (i = 0; i < 250; ++i) RecordStep(strip, -256);
                RecordStep(strip, 0);
                if (forward) memcpy(g_strip, strip, sizeof(g_strip));
                Compare();
            }
        }
    }
    Check((g_events & 0x7e) == 0x7e, "Not every fork transition event was exercised");
}

static void TestSeek(void)
{
    static const int targets[] = {0, 1, 255, 256, 8191, 8192, 30000, 60000, -1, -256};
    int i, dir;
    g_label = "absolute movement";
    for (dir = 0; dir < 2; ++dir) for (i = 0; i < COUNT(targets); ++i) {
        for (g_side = 0; g_side < 2; ++g_side) {
            Reset(); Graph(STRIP_TAG_RMTN, dir);
            Check(FN(0x53e60, WalkTileTrackTree, WalkFn)(g_nodes[0]), "Could not prepare seek");
            FN(0x52f50, CreateStrip, CreateFn)(g_strip, g_nodes[0], 0);
            if (dir) FN(0x53ae0, SeekTileStrip, SeekFn)(g_strip, 62000);
            FN(0x53ae0, SeekTileStrip, SeekFn)(g_strip, targets[i]);
            Compare();
        }
    }
}

static void TestNetwork(void)
{
    int mode, counter, scenario, forward, i;
    RaceCommandSlot *slots;
    RaceStatePacket *incoming;
    BYTE **racers;
    g_label = "network fork commands";
    for (mode = 0; mode < 4; ++mode) for (counter = 0; counter < 4; ++counter) {
        for (scenario = 0; scenario < 32; ++scenario) for (forward = 0; forward < 2; ++forward) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = mode * 10000 + counter * 1000 + scenario;
                Reset();
                GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 1);
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 2);
                GLOBAL(int, g_nForkCommandIndex, 0x6cf28) = counter;
                GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = scenario & 1 ? g_bikes[15] : 0;
                slots = ARRAY(RaceCommandSlot, g_aRaceCommandSlots, 0xc4340);
                incoming = ARRAY(RaceStatePacket, g_aNetRecvRaceCommand, 0xc48c0);
                racers = ARRAY(BYTE *, &g_apRacers, 0xc7f70);
                g_bikes[0][0x328] = (BYTE)(scenario & 15);
                for (i = 1; i < 16; ++i) {
                    g_bikes[i][0x328] = (BYTE)((i + scenario) & 15);
                    racers[i] = (scenario & 2) && !(i % 3) ? 0 : g_bikes[i];
                    *(int *)(g_bikes[i] + 0x324) = (i + scenario) % 4 - 1;
                    ARRAY(signed char, g_abNetworkRacerOwner, 0xc4fb0)[i] = (signed char)((i + scenario) % 5 - 1);
                    slots[i].anBranch[counter] = scenario & 4 ? 1 : -1;
                    slots[i].abValid[counter] = (BYTE)((scenario & 8) && (i & 1));
                    incoming[i].abPayload[1] = (BYTE)(scenario & 16);
                    incoming[i].abPayload[2] = (BYTE)counter;
                    incoming[i].abPayload[3] = (BYTE)(i & 1);
                    *(int *)(incoming[i].abPayload + 4) = 1234 + i;
                }
                FN(0x32d80, SendForkCommand, SendFn)(scenario & 1, 12345 - scenario * 71, (BYTE)forward);
                Compare();
            }
        }
    }
}

static void TestPacket(void)
{
    static const int branches[] = {0, 1, 255, 256, 0x11223344, -129};
    int mode, slot, branch, forward;
    g_label = "packet byte truncation";
    for (mode = 0; mode < 4; ++mode) for (slot = 0; slot < 16; ++slot) {
        for (branch = 0; branch < COUNT(branches); ++branch) for (forward = 0; forward < 2; ++forward) {
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 1);
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 2);
                GLOBAL(int, g_nForkCommandIndex, 0x6cf28) = 0x1234 + branch;
                FN(0x32f20, BuildForkCommandMessage, PacketFn)(g_bikes[slot], branches[branch], -98765, (BYTE)forward);
                Compare();
            }
        }
    }
}

static void TestShape(void)
{
    static const int tags[] = {-1, STRIP_TAG_RBLD, STRIP_TAG_RDWD, STRIP_TAG_RMTN, STRIP_TAG_RHIL};
    int tag, variant, nullState, i;
    int state[65];
    g_label = "scenery shape";
    for (tag = 0; tag < COUNT(tags); ++tag) for (variant = 0; variant < 32; ++variant) {
        for (nullState = 0; nullState < 2; ++nullState) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = variant;
            Reset(); Graph(tags[tag], 0);
            FN(0x52f50, CreateStrip, CreateFn)(g_strip, g_nodes[0], 0);
            memcpy(state, g_strip + 55, sizeof(state));
            *(int *)(g_tile + 0xe8) = -500;
            *(int *)(g_tile + 0xec) = 500;
            for (i = 0; i < 8; ++i) {
                state[33 + i * 2] = 100 + (i % 4) * 200;
                state[34 + i * 2] = (variant - 16) * (i + 1) * 4;
            }
            state[3] = (variant & 15) * 256 + (variant & 1 ? 127 : 0);
            g_result[0] = FN(0x51910, ProcessTileType, ShapeFn)(nullState ? 0 : state, g_tile);
            if (tags[tag] == STRIP_TAG_RDWD || tags[tag] == STRIP_TAG_RMTN || tags[tag] == -1) {
                g_result[1] = FN(0x51910, ProcessTileType, ShapeFn)(state, 0);
            }
            g_strip[24] = nullState ? 0 : g_strip[24];
            FN(0x52b00, GetShoulderData, ShoulderDataFn)(g_strip + 24, (int *)g_result + 2, (int *)g_result + 4, (BYTE *)g_result + 24);
            Compare();
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: FORKPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Redirect(0x14910, PoolAlloc);
    Redirect(0x41750, GetRandomInt);
    Redirect(0x4ab80, ProbeMafStreamSeek);
    Redirect(0x4aba0, ProbeMafStreamLoad);
    RedirectOwn(MafStreamSeek, ProbeMafStreamSeek);
    RedirectOwn(MafStreamLoad, ProbeMafStreamLoad);
    Redirect(0x07540, UpdateRacerFinishDistance);
    Redirect(0x30530, RouteNetworkMessage);
    TestCollapse();
    TestWalk();
    TestMovement();
    TestSeek();
    TestNetwork();
    TestPacket();
    TestShape();
    printf("Fork chain: %d paired retail/C cases passed; event mask=%02lx\n", g_case, g_events);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}

// What MAF.obj and DISPCEL.obj call beyond this probe: none of it runs here.
DWORD __fastcall AllocPooledBuffer(DWORD dwSize, BYTE bFlags, DWORD **ppBuffer, DWORD *pRecord) { Fail("Unexpected MAF allocation"); return 0; }
void __fastcall FreePooledBuffer(DWORD *pRecord) { Fail("Unexpected MAF release"); }
void __fastcall ResetPooledAlloc(DWORD *pRecord) { Fail("Unexpected MAF release"); }
DWORD __fastcall FreeAssetCache(void *pCache) { Fail("Unexpected MAF release"); return 0; }
void __fastcall FixupPackedImagePointers(DWORD *pData) { Fail("Unexpected MAF image fixup"); }
void __fastcall MaskTo16Bit(DWORD *pRecord) { Fail("Unexpected MAF image fixup"); }
DWORD *__fastcall GetFamilyChunkHeader(int nFamily) { Fail("Unexpected MAF family header"); return 0; }
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension) { Fail("Unexpected MAF archive load"); return 0; }
void *__fastcall LoadIndexedArchive(const char *pszPath, int nMode, char bPreferVxd, DWORD *pdwCount) { Fail("Unexpected MAF archive load"); return 0; }
int __fastcall ReleaseGameResources(int nCode) { Fail("Unexpected MAF archive load"); return 0; }
DWORD *__fastcall LoadTaggedChunkIntoBuffer(DWORD dwTag, int nFamily, DWORD **ppBuffer) { Fail("Unexpected MAF chunk load"); return 0; }
struct RenderNode *__fastcall ParseDataChunks(DWORD *pChunk, DWORD *pParent) { Fail("Unexpected MAF chunk parse"); return 0; }
int __fastcall SeekResource(DWORD dwTag, int nId) { Fail("Unexpected MAF seek"); return 0; }
char g_szDataPath[1], g_szRscExtension[1], g_szFamiliesFileName[1];
BYTE g_abFloorLog2[257];
DWORD g_adwReciprocalTable[1024];
