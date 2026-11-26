#include "RETAIL.H"

int __fastcall GetSurfaceHeightAtOffset(BYTE *, int, int);
void ClearNetworkBuffers(void);
void InitializeRenderSlots(void);
void __fastcall SetTrafficSpacing(signed char);
extern BYTE g_abNetRelayDirtyOwnerAssign[0x400], g_abNetStageDirtyStateUpdate[0x40], g_abNetRelayDirtyCopState[0x40], g_abNetQueueDirtyTraffic[0x40];
extern BYTE g_bDepthRampReady, g_aRenderSlots[0x22 * 0x224];
extern int g_anPerspectiveScale[0x1100], g_anDepthRampBase[32], g_anDepthRamp[33], g_nDepthRampLast, g_nMatteLoadCount;
extern DWORD g_RenderBucketTemplate[0x24];
extern int g_nBehindSpawnTimer, g_nOncomingTrafficSpeed, g_nOncomingSpawnGap, g_nOncomingSpawnTimer, g_nAheadSpawnTimer, g_nForwardSpawnPeriod, g_nForwardTrafficSpeed;
extern signed char g_bTrafficSpeed, g_bTrafficSpacingSetting;
BYTE g_NetworkTables[0xc90];
BYTE g_abNetStageDirtyChallenge[0x8], g_abNetStageDirtySessionInWorld[0x8], g_abNetStageDirtyRemount[0x80], g_abNetStageDirtyTraffic[0x8], g_abNetStageDirtyPace[0x8], g_abNetStageDirtyHazard[0x8], g_abNetStageDirtyDamage[0x80], g_abNetStageDirtySessionOwners[0x8], g_abNetStageDirtyOwnerAssign[0x80], g_abNetStageDirtyRacerStatus[0x80], g_abNetStageDirtyOwnerRequest[0x80], g_abNetStageDirtyCopState[0x40], g_abNetStageDirtyLight[0x8], g_abNetStageDirtyBikePos[0x80], g_abNetStageDirtyInput[0x80], g_abNetStageDirtyRiderPos[0x80];
extern BYTE g_abNetRelayDirtyRiderPos[0x80], g_abNetStageDirtyUnusedTable[0x80], g_abNetRelayDirtyRemountFlags[0x80], g_abNetStageDirtyTransitions[0x40], g_abNetRelayDirtyEjection[0x80], g_abNetRelayDirtyRacerStatus[0x400], g_abNetRelayDirtyUnusedFlags[0x80], g_abNetRelayDirtyDamage[0x80], g_abNetQueueDirtyHazards[0x40], g_abNetRelayDirtyInput[0x80];
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
int g_nNetworkTrafficEnabled;
void *g_apCrossStreetRoadShapes[3], *g_pTrafficPool;
// LEVELRENDER.C's outside references, which these cases never reach.
int g_anRenderCameraSnapshot[10];
BYTE g_bHiRes;
int g_nLatchedForkBranch;
int g_nViewWidth;
int g_nViewHeight;
struct Racer *g_pPlayerRacer;
BYTE *g_pSegmentTable[128];
void __fastcall BindRoadsideSprites(struct RoadTile *pTile, struct TileView *pView) { Fail("Unexpected roadside sprites"); }
void __fastcall BindRoadsideWallShapes(struct TileView *pView) { Fail("Unexpected wall shapes"); }
void __fastcall BindTunnelArchShapes(struct TileView *pView) { Fail("Unexpected arch shapes"); }
void __fastcall DispatchRoadsideByTileType(struct TileView *pView, int nSide) { Fail("Unexpected roadside dispatch"); }
void __fastcall DrawHorizonBitmap(int nX, int nY) { Fail("Unexpected sky scroll"); }
void __fastcall DrawViewEntitiesInRange(struct TileView *pView, int nMinPos, int nMaxPos) { Fail("Unexpected entity band"); }
void __fastcall EmitForkInnerSides(struct RenderSlot *pSlot) { Fail("Unexpected fork sides"); }
void __fastcall EmitRoadSurface(struct TileView *pView) { Fail("Unexpected road surface"); }
void __fastcall EmitRoadsideRailPanel(struct TileView *pView, int nSide) { Fail("Unexpected rail panel"); }
int __fastcall FillTerrainBands(struct RenderSlot *pSlot, int nSide) { Fail("Unexpected terrain bands"); return 0; }
void FlushRenderPool(void) { Fail("Unexpected render flush"); }
int PresentFrameWithHUD(void) { Fail("Unexpected frame present"); return 0; }
int __fastcall ProjectHillProfile(struct TileView *pView) { Fail("Unexpected hill profile"); return 0; }
void ResumeEntityScan(void) { Fail("Unexpected entity scan resume"); }
void ResetEntityScan(void) { Fail("Unexpected entity scan reset"); }
void TouchPoolPages(void) { Fail("Unexpected pool touch"); }
void UpdateRaceHUD(void) { Fail("Unexpected HUD update"); }

void *__fastcall CreateObjectPool(int nSize, int nCount, void *pList) { Fail("Traffic pool created"); return 0; }
void LoadCourseTrafficArt(void) { Fail("Traffic art loaded"); }
void ClearTrafficArtSlots(void) { Fail("Traffic art cleared"); }
void __fastcall DestroyObjectPool(void *pPool) { Fail("Traffic pool destroyed"); }
void __fastcall ScheduleEntityPoolReturn(void *pEntity) { Fail("Traffic entity pool return scheduled"); }
int GetRandomInt(void) { Fail("Traffic spawned"); return 0; }
void __fastcall InitializeTrafficVehicleAnim(void *pChannel, signed char bType) { Fail("Traffic spawned"); }
BYTE *__fastcall CreateEntity(void *pPool, BYTE *pTemplate, int nLane, int nOffset, void *pOwner) { Fail("Traffic spawned"); return 0; }
DWORD __fastcall GetTrafficVehicleFlags(char bType) { Fail("Traffic spawned"); return 0; }
int __fastcall SendTrafficSnapshot(void *pEntity, void *pRacer) { Fail("Traffic replicated"); return 0; }
void __fastcall SendTrafficLightSnapshot(void *pEntity, short nFirstId, char bFirstPhase, void *pRacer) { Fail("Traffic replicated"); }
void __fastcall SendHazardSnapshot(void *pEntity, void *pRacer) { Fail("Traffic replicated"); }
void __fastcall UpdateEntity(void *pEntity, int nFrame, char bCull) { Fail("Traffic replicated"); }
int g_nTrackScrollBase, g_nRenderFarClip, g_nMaxRacerCount;
void *g_pEntityList, *g_apRacers[16];
DWORD g_adwTrafficEntityTemplate[26], g_aTrafficTypeTemplateRows[4][6], g_dwFrameCounter;
void __fastcall UpdateRacerVerticalMotion(BYTE *pRacer) { Fail("Unexpected vertical motion"); }
void __fastcall CalculateRacerSpeed(BYTE *pRacer) { Fail("Unexpected racer speed"); }
void __fastcall LatchForkBranch(int nBranch) { Fail("Unexpected fork latch"); }
void __fastcall QueueAudioEvent(DWORD dwType, const DWORD *pPosition, const DWORD *pVelocity) { Fail("Unexpected racer event"); }
void __fastcall SendForkChoice(BYTE *pRacer, int nBranch, int nPosition) { Fail("Unexpected fork choice"); }
void __fastcall ThrowRiderFromBike(BYTE *pBike, const int *pRiderImpulse, const int *pBikeImpulse, int nReason) { Fail("Unexpected rider ejection"); }
void __fastcall UpdateRacerSteering(BYTE *pBike) { Fail("Unexpected racer steering"); }
signed char g_abNetPaceCorrections[16];
signed char g_abNetworkRacerOwner[16];
BYTE g_bDemoMode;
int g_nRacerAcceleration;
BYTE *g_pCopRacer;

#define NODE_SIZE 0x180
#define NODE_COUNT 24
#define FILL_SIZE 0x10000
typedef struct Window { DWORD va, size; } Window;
typedef struct Global { DWORD va; void *p; DWORD size, relocate; } Global;
typedef struct Result { int value; DWORD code; } Result;

static const Window g_netWindows[] = {{0x497800, 0x4800}};
static const Global g_netGlobals[] = {
    {0x497cd8, g_abNetRelayDirtyOwnerAssign, 0x400}, {0x4980d8, g_abNetStageDirtyStateUpdate, 0x40}, {0x498118, g_NetworkTables, sizeof(g_NetworkTables)},
    {0x498da8, g_abNetStageDirtyChallenge, 0x8},
    {0x498db0, g_abNetStageDirtySessionInWorld, 0x8},
    {0x498dd0, g_abNetRelayDirtyRiderPos, 0x80},
    {0x498e50, g_abNetStageDirtyRemount, 0x80},
    {0x498ed0, g_abNetStageDirtyUnusedTable, 0x80},
    {0x4990d0, g_abNetStageDirtyTraffic, 0x8},
    {0x499258, g_abNetStageDirtyPace, 0x8},
    {0x499260, g_abNetRelayDirtyRemountFlags, 0x80},
    {0x4992e0, g_abNetStageDirtyTransitions, 0x40},
    {0x499320, g_abNetStageDirtyHazard, 0x8},
    {0x499328, g_abNetStageDirtyDamage, 0x80},
    {0x4993a8, g_abNetStageDirtySessionOwners, 0x8},
    {0x4993b0, g_abNetRelayDirtyEjection, 0x80},
    {0x4996b0, g_abNetStageDirtyOwnerAssign, 0x80},
    {0x499730, g_abNetRelayDirtyRacerStatus, 0x400},
    {0x499b30, g_abNetStageDirtyRacerStatus, 0x80},
    {0x499bb0, g_abNetStageDirtyOwnerRequest, 0x80},
    {0x499c30, g_abNetRelayDirtyUnusedFlags, 0x80},
    {0x499cb0, g_abNetRelayDirtyDamage, 0x80},
    {0x499d30, g_abNetStageDirtyCopState, 0x40},
    {0x499d70, g_abNetStageDirtyLight, 0x8},
    {0x49aaf8, g_abNetQueueDirtyHazards, 0x40},
    {0x49ab38, g_abNetStageDirtyBikePos, 0x80},
    {0x49abd8, g_abNetStageDirtyInput, 0x80},
    {0x49ac58, g_abNetRelayDirtyInput, 0x80},
    {0x49acd8, g_abNetStageDirtyRiderPos, 0x80},
    {0x49bc58, g_abNetRelayDirtyCopState, 0x40}, {0x49bca8, g_abNetQueueDirtyTraffic, 0x40}};
static const Window g_renderWindows[] = {{0x46f000, 0x4540}, {0x4bc7c0, 0x4a40}};
static const Global g_renderGlobals[] = {
    {0x46f098, g_anPerspectiveScale, sizeof(g_anPerspectiveScale)}, {0x47349c, &g_bDepthRampReady, 1}, {0x4734a0, g_anDepthRampBase, 0x80},
    {0x4bc800, g_aRenderSlots, sizeof(g_aRenderSlots), 1}, {0x4c10d0, g_RenderBucketTemplate, 0x90}, {0x4c1160, g_anDepthRamp, 0x84},
    {0x4c11e4, &g_nDepthRampLast, 4}, {0x4c11e8, &g_nMatteLoadCount, 4}};
static const Window g_trafficWindows[] = {{0x4b7e78, 0x38}};
static const Global g_trafficGlobals[] = {
    {0x4b7e80, &g_nBehindSpawnTimer, 4}, {0x4b7e84, &g_nOncomingTrafficSpeed, 4}, {0x4b7e88, &g_nOncomingSpawnGap, 4}, {0x4b7e8c, &g_bTrafficSpeed, 1},
    {0x4b7e90, &g_nOncomingSpawnTimer, 4}, {0x4b7e94, &g_nAheadSpawnTimer, 4}, {0x4b7e9c, &g_nForwardSpawnPeriod, 4}, {0x4b7ea0, &g_bTrafficSpacingSetting, 1},
    {0x4b7ea4, &g_nForwardTrafficSpeed, 4}};
static const struct { const Window *w; int windows; const Global *g; int globals; } g_sets[] = {
    {0, 0, 0, 0}, {g_netWindows, 1, g_netGlobals, 31}, {g_renderWindows, 2, g_renderGlobals, 9}, {g_trafficWindows, 1, g_trafficGlobals, 9}};

static BYTE *g_image;
static BYTE g_nodes[NODE_COUNT][NODE_SIZE], g_saved[NODE_COUNT][NODE_SIZE];
static BYTE g_fill[FILL_SIZE], g_view[FILL_SIZE], g_original[FILL_SIZE];
static int g_side, g_kind, g_cases, g_faults, g_seed, g_mode, g_node, g_lane, g_z, g_value, g_second, g_serial, g_ipx;
static DWORD g_code;
static const int g_bounds[] = {0xe0, 0xe4, 0xe8, 0xec, 0xf0, 0xf8, 0x100, 0x108, 0x110, 0x118, 0x14c, 0x150, 0x158, 0x15c};

static DWORD Next(DWORD *r)
{
    *r = *r * 1664525 + 1013904223;
    return *r;
}
static int Pick(DWORD *r)
{
    static const int extremes[] = {0, 1, -1, 2, -2, 0x7fffffff, (int)0x80000000, 0x40000000,
                                   -0x40000000, 0x7fff, -0x8000, 0x10000, 0xff, 0x100, 0x7fffff, -0x800000};
    DWORD v = Next(r) >> 12;
    return v & 0x10 ? extremes[v & 15] : (int)Next(r);
}
static BYTE *Retail(DWORD va) { return g_image + va - 0x400000; }
static Result Call(void)
{
    Result result;
    result.value = 0; g_code = 0;
    __try {
        switch (g_kind * 2 + g_side) {
        case 0: result.value = ((int (__fastcall *)(BYTE *, int, int))(g_image + 0x39b10))(g_nodes[g_node], g_lane, g_z); break;
        case 1: result.value = GetSurfaceHeightAtOffset(g_nodes[g_node], g_lane, g_z); break;
        case 2: ((void (*)(void))(g_image + 0x3d280))(); break;
        case 3: ClearNetworkBuffers(); break;
        case 4: ((void (*)(void))(g_image + 0x44e70))(); break;
        case 5: InitializeRenderSlots(); break;
        case 6: ((void (__fastcall *)(signed char))(g_image + 0x4dd00))((signed char)g_value);
            if (g_second) ((void (__fastcall *)(signed char))(g_image + 0x4dd00))((signed char)g_second); break;
        case 7: SetTrafficSpacing((signed char)g_value); if (g_second) SetTrafficSpacing((signed char)g_second); break;
        }
    } __except (g_code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        result.value = 0;
    }
    result.code = g_code;
    return result;
}
static int Field(BYTE *node, int offset) { return *(int *)(node + offset); }
static void Set(BYTE *node, int offset, int value) { *(int *)(node + offset) = value; }
static int Step(DWORD *r)
{
    DWORD v = Next(r) >> 16;
    return (int)(v & 0x300 ? v % 7 : v % 41);
}
static void Build(DWORD *r)
{
    static const BYTE shapes[] = {0, 4, 1, 3, 4, 5, 2, 4, 0, 1, 6, 4, 3, 5, 0xff, 4};
    static const int heights[] = {0x140, 0x144, 0xf4, 0xfc, 0x104, 0x10c, 0x114, 0x11c};
    int i, j, center = (int)(Next(r) % 401) - 200;
    BYTE *node;
    for (i = 0; i < NODE_COUNT; ++i) for (j = 0; j < NODE_SIZE; j += 4) Set(g_nodes[i], j, (int)Next(r));
    for (i = 0; i < NODE_COUNT; ++i) {
        node = g_nodes[i];
        *(BYTE **)(node + 0xc) = g_nodes[i + 1 < NODE_COUNT ? i + 1 : (g_seed & 1 ? i : 0)];
        node[0x3c] = shapes[(i + g_seed) & 15]; node[0x37] = (BYTE)(Next(r) >> 24);
        node[0x148] = Next(r) & 0x10000 ? 0xff : (BYTE)(Next(r) >> 24);
        node[0x149] = Next(r) & 0x10000 ? 0xff : (BYTE)(Next(r) >> 24);
        if (i && g_mode == 0 && (Next(r) & 0x70000) == 0) {
            memcpy(node + 0xe0, g_nodes[i - 1] + 0xe0, 0x84);
            continue;
        }
        switch (g_mode) {
        case 0:
            center += (int)(Next(r) >> 16) % 9 - 4;
            Set(node, 0xe0, center - Step(r)); Set(node, 0xe4, center + Step(r));
            Set(node, 0xe8, Field(node, 0xe0) - Step(r)); Set(node, 0xf0, Field(node, 0xe8) - Step(r));
            Set(node, 0x100, Field(node, 0xf0) - Step(r)); Set(node, 0x110, Field(node, 0x100) - Step(r));
            Set(node, 0xec, Field(node, 0xe4) + Step(r)); Set(node, 0xf8, Field(node, 0xec) + Step(r));
            Set(node, 0x108, Field(node, 0xf8) + Step(r)); Set(node, 0x118, Field(node, 0x108) + Step(r));
            Set(node, 0x14c, Field(node, 0xe0) - Step(r)); Set(node, 0x150, Field(node, 0x14c) - Step(r));
            Set(node, 0x158, Field(node, 0xe4) + Step(r)); Set(node, 0x15c, Field(node, 0x158) + Step(r));
            for (j = 0; j < 8; ++j) Set(node, heights[j], (int)(Next(r) % 0x1001) - 0x800);
            Set(node, 0x154, Next(r) & 0x30000 ? (int)(Next(r) % 61) - 30 : 0);
            Set(node, 0x160, Next(r) & 0x30000 ? (int)(Next(r) % 61) - 30 : 0);
            break;
        case 1:
            for (j = 0; j < 14; ++j) Set(node, g_bounds[j], (int)(Next(r) % 81) - 40);
            for (j = 0; j < 8; ++j) Set(node, heights[j], (int)(Next(r) % 0x1001) - 0x800);
            Set(node, 0x154, (int)(Next(r) % 121) - 60); Set(node, 0x160, (int)(Next(r) % 121) - 60);
            break;
        default:
            for (j = 0; j < 14; ++j) Set(node, g_bounds[j], Pick(r));
            for (j = 0; j < 8; ++j) Set(node, heights[j], Pick(r));
            Set(node, 0x154, Pick(r)); Set(node, 0x160, Pick(r));
            break;
        }
    }
}
static void Surface(int lane, DWORD *r)
{
    static const int zs[] = {0, 0xff, 0x80, 1, 0x100, -1, 0x7f, (int)0x80000000};
    Result a, b;
    int j, count = g_nodes[g_node][0x3c] == 4 ? 12 : 4;
    for (j = 0; j < count; ++j) {
        g_lane = lane; g_z = j < 2 ? zs[(j + lane) & 7] : j < 4 ? (int)Next(r) : j * 23 - 20;
        g_side = 1; b = Call(); g_side = 0; a = Call();
        if (a.value != b.value || a.code != b.code) {
            fprintf(stderr, "Surface mismatch seed=%d mode=%d node=%d shape=%x flags=%x lane=%x z=%x retail=%x/%lx c=%x/%lx\n",
                g_seed, g_mode, g_node, g_nodes[g_node][0x3c], g_nodes[g_node][0x37], g_lane, g_z, a.value, a.code, b.value, b.code);
            Fail("Retail and C surface height differ");
        }
        if (a.code) ++g_faults;
        ++g_cases;
    }
}
static void CheckSurface(void)
{
    DWORD r = g_seed * 0x9e3779b1UL + g_mode * 0x85ebca6bUL + 1;
    int i, j, lane, low, high, value;
    BYTE *next;
    g_kind = 0; Build(&r); memcpy(g_saved, g_nodes, sizeof(g_nodes));
    for (g_node = 0; g_node < NODE_COUNT; ++g_node) {
        next = *(BYTE **)(g_nodes[g_node] + 0xc); low = 0x7fffff; high = -0x800000;
        for (i = 0; i < 14; ++i) for (j = 0; j < 2; ++j) {
            value = Field(j ? next : g_nodes[g_node], g_bounds[i]);
            if (g_mode == 2) {
                if (value > -0x7ffffe && value < 0x7ffffe) for (lane = value - 1; lane <= value + 1; ++lane)
                    Surface(lane * 256 + (int)(Next(&r) >> 24), &r);
                continue;
            }
            if (value < low) low = value;
            if (value > high) high = value;
        }
        if (g_mode == 2) {
            for (i = 0; i < 16; ++i) Surface(Pick(&r), &r);
            continue;
        }
        for (lane = low - 3; lane <= high + 3; ++lane) {
            Surface(lane * 256 + (lane & 1 ? 0xff : 0), &r);
            Surface(lane * 256 + (int)(Next(&r) >> 24), &r);
        }
    }
    if (memcmp(g_saved, g_nodes, sizeof(g_nodes))) Fail("Surface height wrote to a track node");
}
static void Distribute(void)
{
    const Window *w = g_sets[g_kind].w;
    const Global *g = g_sets[g_kind].g;
    DWORD offset = 0;
    int i, j;
    for (i = 0; i < g_sets[g_kind].windows; offset += w[i++].size) {
        memcpy(Retail(w[i].va), g_fill + offset, w[i].size);
        for (j = 0; j < g_sets[g_kind].globals; ++j) {
            if (g[j].va >= w[i].va && g[j].va + g[j].size <= w[i].va + w[i].size) {
                memcpy(g[j].p, g_fill + offset + g[j].va - w[i].va, g[j].size);
            }
        }
    }
    if (g_kind == 3) {
        g_image[0xc5af9] = (BYTE)g_serial; g_image[0xc5b00] = (BYTE)g_ipx;
        g_bIsNetworkHost = (BYTE)g_serial; g_bHasJoinedNetwork = (BYTE)g_ipx;
    }
}
static void Collect(void)
{
    const Window *w = g_sets[g_kind].w;
    const Global *g = g_sets[g_kind].g;
    DWORD offset = 0, k, *value, low, high;
    int i, j;
    memcpy(g_view, g_fill, sizeof(g_view));
    for (i = 0; i < g_sets[g_kind].windows; offset += w[i++].size) {
        for (j = 0; j < g_sets[g_kind].globals; ++j) {
            if (g[j].va < w[i].va || g[j].va + g[j].size > w[i].va + w[i].size) continue;
            memcpy(g_view + offset + g[j].va - w[i].va, g[j].p, g[j].size);
            if (!g[j].relocate) continue;
            low = (DWORD)g[j].p; high = low + g[j].size;
            for (k = 0; k < g[j].size; k += 4) {
                value = (DWORD *)(g_view + offset + g[j].va - w[i].va + k);
                if (*value >= low && *value < high && *value != *(DWORD *)(g_fill + offset + g[j].va - w[i].va + k)) {
                    *value = *value - low + (DWORD)Retail(g[j].va);
                }
            }
        }
    }
}
static void Fill(DWORD *r)
{
    static const int divisors[] = {1, -1, 2, -3, 7, 0x100, -0x10000, 0x7fffffff, (int)0x80000000, 5, 0x28000, 0};
    static const int ramps[] = {0, 1, -1, 0x7fff, 0x8000, -0x8000, 0xffff, 3000, 700, 0x18000, -0x7fff, 0x12345};
    const Window *w = g_sets[g_kind].w;
    DWORD i, size = 0;
    int j;
    for (j = 0; j < g_sets[g_kind].windows; ++j) size += w[j].size;
    for (i = 0; i < size; ++i) g_fill[i] = g_mode == 4 ? g_original[i] : g_mode == 1 ? 0 : g_mode == 2 ? 0xff :
                                          g_mode == 3 ? (BYTE)(i * 7 + (i >> 8)) : (BYTE)(Next(r) >> 24);
    if (g_kind == 2 && g_mode == 5) {
        for (j = 0; j < 32; ++j) {
            *(int *)(g_fill + 0x46f098 + (0x100 + j * 0x80) * 4 - 0x46f000) = divisors[(Next(r) >> 16) % (g_seed & 7 ? 11 : 12)];
            *(int *)(g_fill + 0x4734a0 - 0x46f000 + j * 4) = ramps[(Next(r) >> 16) % 12];
        }
    }
    if (g_kind == 3) {
        *(int *)(g_fill + 0x4b7e84 - 0x4b7e78) = g_mode == 5 ? (int)(Next(r) % 0x10001) - 0x8000 : Pick(r);
        *(int *)(g_fill + 0x4b7ea4 - 0x4b7e78) = g_mode == 5 ? (int)(Next(r) % 0x10001) - 0x8000 : Pick(r);
    }
}
static void Check(int kind)
{
    const Window *w = g_sets[kind].w;
    DWORD r = g_seed * 0x9e3779b1UL + g_mode * 0x85ebca6bUL + kind * 0xc2b2ae35UL + 1, offset = 0, i;
    Result a, b;
    int j;
    g_kind = kind; Fill(&r); Distribute();
    g_side = 0; a = Call(); g_side = 1; b = Call();
    Collect();
    for (j = 0; j < g_sets[kind].windows; offset += w[j++].size) {
        for (i = 0; i < w[j].size; ++i) if (Retail(w[j].va)[i] != g_view[offset + i]) {
            fprintf(stderr, "World mismatch kind=%d seed=%d mode=%d value=%d second=%d serial=%x ipx=%x at %lx: retail=%x c=%x fill=%x codes=%lx/%lx\n",
                kind, g_seed, g_mode, g_value, g_second, g_serial, g_ipx, w[j].va + i, Retail(w[j].va)[i], g_view[offset + i],
                g_fill[offset + i], a.code, b.code);
            Fail("Retail and C world state differ");
        }
    }
    if (a.code != b.code) {
        fprintf(stderr, "Fault mismatch kind=%d seed=%d mode=%d: retail=%lx c=%lx\n", kind, g_seed, g_mode, a.code, b.code);
        Fail("Retail and C faults differ");
    }
    if (a.code) ++g_faults;
    ++g_cases;
}
static void Capture(int kind)
{
    const Window *w = g_sets[kind].w;
    DWORD offset = 0;
    int j;
    for (j = 0; j < g_sets[kind].windows; offset += w[j++].size) memcpy(g_original + offset, Retail(w[j].va), w[j].size);
}
int main(int argc, char **argv)
{
    static const int modes[] = {0, 1, 0x80, 2, 0x40, 0xff};
    int i, surfaces, clears, renders;
    if (argc != 2) Fail("Usage: WORLDPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    if (memcmp(g_image + 0x39b10, "\x83\xec\x08\x53", 4) || g_image[0x3d280] != 0x57 || g_image[0x44e70] != 0x53 ||
        memcmp(g_image + 0x4dd00, "\x84\xc9", 2) || *(DWORD *)(g_image + 0x3a0b4) != (DWORD)(g_image + 0x39cbc) ||
        *(DWORD *)(g_image + 0x3a0a4) != (DWORD)(g_image + 0x39b51)) Fail("World image state differs from retail");
    if (memcmp(g_image + 0x6f098, g_anPerspectiveScale, sizeof(g_anPerspectiveScale)) || memcmp(g_image + 0x734a0, g_anDepthRampBase, 0x80)) {
        Fail("Depth tables differ from retail");
    }
    Capture(2);
    for (g_seed = 0; g_seed < 48; ++g_seed) for (g_mode = 0; g_mode < 3; ++g_mode) CheckSurface();
    surfaces = g_cases;
    for (g_seed = 0; g_seed < 64; ++g_seed) for (g_mode = 0; g_mode < 4; ++g_mode) Check(1);
    clears = g_cases - surfaces;
    for (g_mode = 4; g_mode < 6; ++g_mode) for (g_seed = 0; g_seed < (g_mode == 4 ? 1 : 256); ++g_seed) Check(2);
    for (g_seed = 0; g_seed < 64; ++g_seed) for (g_mode = 0; g_mode < 4; ++g_mode) Check(2);
    renders = g_cases - surfaces - clears;
    for (g_value = -128; g_value < 128; ++g_value) for (i = 0; i < 36; ++i) {
        g_serial = modes[i % 6]; g_ipx = modes[i / 6]; g_seed = g_value * 64 + i; g_second = 0;
        g_mode = i & 1 ? 5 : 0; Check(3);
        g_second = (int)(signed char)(g_value * 37 + i); Check(3);
    }
    printf("World: %d paired retail/C cases passed (%d surface, %d clear, %d render, %d traffic; %d identical faults)\n",
        g_cases, surfaces, clears, renders, g_cases - surfaces - clears - renders, g_faults);
    return 0;
}
