#include "RETAIL.H"
#include "../src/OBJPOOL.H"
#include "../src/RACEWIRE.H"
#include "../src/RACEINIT.H"
#include "../src/OPPONENTDATA.H"
#include <stddef.h>

void __fastcall LoadRacerSpecs(BYTE *, int, int);
void __fastcall PlaceNodeAtNativeScale(BYTE *, int, int);
void __fastcall UpdateOpponentBehavior(BYTE *);
BYTE *__fastcall FindRacerInProximity(BYTE *, char, int);
void __fastcall UpdateRemoteRider(BYTE *);
DWORD g_adwAiBikeTemplate[26], g_adwAiRiderTemplate[26], g_adwHumanBikeTemplate[26], g_adwHumanRiderTemplate[26];
extern RacerStart g_aAiStartGrid[16], g_aAiStartGridLevel5[16], g_aHumanStartGrid[8], g_aHumanStartGridOver4[8], *g_pHumanStartGrid;
BYTE *g_pSegmentTable[RACER_SEGMENT_COUNT];
extern int g_nNextPaceFrame, g_anOpponentSpeedTable[20];
// LoadBikeSpec's literal arguments are compared by the PATH_EVENT traces below.
struct Racer *g_pPlayerRacer, *g_pCopRacer;
struct RacerTable g_apRacers;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork, g_abLocalPlayer[32], g_abBikeTypeTable[80];
BYTE g_abBikeSpecDataTable[10 * 0x204];
signed char g_abNetworkRacerOwner[RACER_SLOT_COUNT];
char g_bCopNameIndex, g_szDataPath[] = "Data/", g_szRscExtension[] = ".RSC";
char g_abRaceSelection[2];
#include "../src/RACESELECT.H"
int g_nMaxRacerCount, g_nNetworkBikerMode, g_nGameRaceState;
DWORD g_dwGameMode, g_adwJitteredRacerSpecs[6 * 0x81 + 2];
ObjList *g_pBikePool, *g_pRiderPool;
void *g_pBikeSpecArchive;
CRITICAL_SECTION g_RaceStateCritSec;

enum { PATH_EVENT = 1, SAMPLE_EVENT, CHUNK_EVENT, ENTITY_EVENT, ACTIVE_EVENT, POOL_EVENT, ROSTER_EVENT,
       COUNT_EVENT, PAIR_EVENT, NITRO_EVENT, RENDER_EVENT, FORK_INDEX_EVENT, RAND_EVENT, NAME_EVENT, DATA_EVENT,
       DEACTIVATE_EVENT, LEAVE_EVENT, ALLOC_EVENT, RELEASE_EVENT, FIND_EVENT, INVITE_EVENT, ABS_EVENT };
enum { NODE_KIND, SPEC_KIND, SETUP_KIND, RIVAL_KIND, RACE_KIND };
typedef struct World {
    BYTE bikes[16][0x330], riders[16][0x210], specs[16][0x1f0], records[16][0x40], ai[6][0xc00];
    BYTE chunks[15][0x164], segments[RACER_SEGMENT_COUNT][0x18], node[0x40], path[0x80], block[0x400];
    ObjList pools[2];
} World;
typedef struct Event { DWORD kind, a, b, c, d; } Event;
typedef struct Snapshot {
    DWORD max, pools[2], cop, player, grid, racers[32], cache[15], bikeSpec;
    int nameIndex, selected, state, mode;
    BYTE flags[32], colors[16];
    BYTE tables[sizeof(g_adwJitteredRacerSpecs) + sizeof(g_abBikeSpecDataTable)];
    World world;
} Snapshot;

static BYTE *g_image;
static World g_world;
static Snapshot g_snapshots[2];
static Event g_events[2][160];
static int g_side, g_cases, g_count[2], g_kind, g_seed, g_pairs, g_null, g_x, g_y, g_width, g_height;
static int g_type, g_mass, g_weight, g_gear[2], g_divisor, g_style, g_racer, g_net, g_fail, g_subject, g_cop;
static int g_player, g_ahead, g_behind, g_level, g_mode, g_active, g_entries, g_game, g_selected, g_grid;
static int g_asset, g_copRacer, g_kinds[5];
static DWORD g_chunk, g_cache, g_invite, g_present;
static BOOL (WINAPI *g_leave)(CRITICAL_SECTION *);
static const char *g_names[] = {"PlaceNodeAtNativeScale", "LoadRacerSpecs", "SetupOpponentAI",
                                "UpdateOpponentBehavior", "InitializeRace"};

static void *At(DWORD rva, void *symbol) { return g_side ? symbol : (void *)(g_image + rva); }
#define G(type, rva, symbol) (*(type *)At(rva, (void *)&(symbol)))
static DWORD Next(DWORD *r)
{
    *r = *r * 1664525 + 1013904223;
    return *r;
}
static DWORD TextHash(const char *s)
{
    DWORD h = 2166136261UL;
    while (*s) { h ^= (BYTE)*s++; h *= 16777619UL; }
    return h;
}
static Event *Trace(DWORD kind, DWORD a, DWORD b, DWORD c, DWORD d)
{
    Event *e;
    if (g_count[g_side] == 160) Fail("Race trace overflow");
    e = &g_events[g_side][g_count[g_side]++]; e->kind = kind; e->a = a; e->b = b; e->c = c; e->d = d;
    return e;
}
static DWORD Canon(DWORD v)
{
    static const struct { void *symbol; DWORD rva, size; } map[] = {
        {g_adwJitteredRacerSpecs, 0xc5f20, sizeof(g_adwJitteredRacerSpecs)}, {g_abBikeSpecDataTable, 0xc6b40, sizeof(g_abBikeSpecDataTable)},
        {g_aHumanStartGrid, 0x64218, 0x40}, {g_aHumanStartGridOver4, 0x64258, 0x40}, {(void *)UpdateRemoteRider, 0x7d40, 1}};
    int i;
    if (!g_side) return v - (DWORD)g_image < 0xd0000 ? v - (DWORD)g_image + 0x400000 : v;
    for (i = 0; i < 5; ++i) if (v - (DWORD)map[i].symbol < map[i].size) return v - (DWORD)map[i].symbol + 0x400000 + map[i].rva;
    return v;
}
static DWORD Index(BYTE *p)
{
    DWORD n = (DWORD)(p - g_world.bikes[0]);
    return p && n < sizeof(g_world.bikes) && !(n % 0x330) ? n / 0x330 : 0xff;
}
static DWORD Template(BYTE *p)
{
    if (p == At(0x63ad8, g_adwAiBikeTemplate)) return 0;
    if (p == At(0x63b40, g_adwAiRiderTemplate)) return 1;
    if (p == At(0x63ba8, g_adwHumanBikeTemplate)) return 2;
    if (p == At(0x63c10, g_adwHumanRiderTemplate)) return 3;
    return 0xff;
}
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension)
{
    Trace(PATH_EVENT, TextHash(pszDirectory), TextHash(pszName), TextHash(pszExtension), 0);
    if (g_asset == 1) return 0;
    sprintf((char *)g_world.path, "%s%s%s", pszDirectory, pszName, pszExtension);
    return (char *)g_world.path;
}
void *__fastcall OpenIndexedArchive(const char *pszPath, int nMode, char bPreferVxd)
{
    Trace(SAMPLE_EVENT, (DWORD)pszPath, nMode, (BYTE)bPreferVxd, 0);
    return g_asset == 2 ? 0 : g_world.node;
}
DWORD *__fastcall LoadTaggedChunk(DWORD dwTag, int nId, DWORD dwFlags)
{
    Trace(CHUNK_EVENT, dwTag, nId, dwFlags, 0);
    if (nId < 1 || nId > 15) Fail("Unexpected SPEC chunk id");
    return (g_chunk >> nId) & 1 ? 0 : (DWORD *)g_world.chunks[nId - 1];
}
void InitializeEntitySystem(void) { Trace(ENTITY_EVENT, 0, 0, 0, 0); }
int GetNetworkClientCount(void) { Trace(ACTIVE_EVENT, 0, 0, 0, 0); return g_active; }
ObjList *__fastcall CreateObjectPool(int nNodeSize, int nCount, ObjList *pList)
{
    Trace(POOL_EVENT, nNodeSize, nCount, (DWORD)pList, 0);
    return &g_world.pools[nNodeSize == 0x208];
}
void __fastcall BuildRosterTable(RosterEntry *pRoster)
{
    static const int kinds[] = {1, 1, -1, 0, 2, 1, -1, 1};
    DWORD r = g_seed * 0x2545f491UL + g_mode * 131 + g_game, h = 0;
    int i;
    for (i = 0; i < RACER_SLOT_COUNT * (int)sizeof(*pRoster); ++i) h = h * 31 + ((BYTE *)pRoster)[i];
    Trace(ROSTER_EVENT, h, 0, 0, 0);
    for (i = 0; i < RACER_SLOT_COUNT; ++i) {
        pRoster[i].nKind = kinds[(Next(&r) >> 16) & 7];
        pRoster[i].bClient = (char)((Next(&r) >> 16) & 7);
        pRoster[i].bRacer = (char)((Next(&r) >> 16) & 15);
    }
}
int CountRiderDataEntries(void) { Trace(COUNT_EVENT, 0, 0, 0, 0); return g_entries; }
static BYTE *__fastcall Pair(BYTE *pBikeTemplate, BYTE *pRiderTemplate, BYTE *pOwner, int nRoadX, int nKind,
                             char bRacer, BYTE bSlot)
{
    int n = g_pairs++;
    BYTE *pBike, *pRider;
    Trace(PAIR_EVENT, Template(pBikeTemplate) | Template(pRiderTemplate) << 8, (DWORD)pOwner, nRoadX,
          (nKind & 0xffff) | (DWORD)(BYTE)bRacer << 16 | (DWORD)bSlot << 24);
    if (n >= 16) Fail("Race setup built too many racers");
    // Both builds write the remote rider's callback through the result without testing it.
    if (nKind != -1 && (g_fail >> n) & 1) return 0;
    pBike = g_world.bikes[n]; pRider = g_world.riders[n];
    *(int *)(pBike + 0x324) = nKind; pBike[0x328] = bSlot; *(BYTE **)(pBike + 0x2fc) = pRider;
    *(BYTE **)(pRider + 0x1d8) = g_world.specs[n]; *(BYTE **)(pRider + 0x1e0) = g_world.records[n];
    g_world.records[n][5] = (BYTE)(((BYTE)bRacer + g_seed) % 15);
    if ((BYTE)bRacer == g_copRacer) {
        G(BYTE *, 0x642dc, g_pCopRacer) = pBike;
        if (g_seed & 1) *(int *)(pBike + 0x324) = 2;
    }
    return pBike;
}
void __fastcall PublishNitroParamsToGlobals(DWORD *pParams) { Trace(NITRO_EVENT, (DWORD)pParams, 0, 0, 0); }
void MarkRacerTableReady(void) { Trace(RENDER_EVENT, 0, 0, 0, 0); }
void ResetForkCommandIndex(void) { Trace(FORK_INDEX_EVENT, 0, 0, 0, 0); }
static int __cdecl Rand(void) { Trace(RAND_EVENT, 0, 0, 0, 0); return (g_seed * 7919 + g_mode * 13 + 12345) & 0x7fff; }
void __fastcall SelectPackRiderNameSet(int nRoll) { Trace(NAME_EVENT, nRoll, 0, 0, 0); }
char __fastcall GetRiderDataByte(int nClient)
{
    Trace(DATA_EVENT, nClient, 0, 0, 0);
    return (char)((g_present >> (nClient & 31)) & 1 ? 0x41 + nClient : 0);
}
void __fastcall DeactivateNetworkRacer(int nClient) { Trace(DEACTIVATE_EVENT, nClient, 0, 0, 0); }
static BOOL WINAPI Leave(CRITICAL_SECTION *pLock)
{
    if (pLock != &g_RaceStateCritSec && pLock != (CRITICAL_SECTION *)(g_image + 0xb88a0)) return g_leave(pLock);
    Trace(LEAVE_EVENT, pLock == At(0xb88a0, &g_RaceStateCritSec), 0, 0, 0);
    return 1;
}
DWORD *__fastcall PoolAlloc(unsigned int nBytes)
{
    Trace(ALLOC_EVENT, nBytes, 0, 0, 0);
    return g_fail ? 0 : (DWORD *)g_world.block;
}
int __fastcall ReleaseGameResources(int nCode) { Trace(RELEASE_EVENT, nCode, 0, 0, 0); return 0; }
static BYTE *__fastcall Find(BYTE *pRacer, char bAhead, int nRange)
{
    int n = bAhead ? g_ahead : g_behind;
    Trace(FIND_EVENT, Index(pRacer), (BYTE)bAhead, nRange, 0);
    return n < 0 ? 0 : g_world.bikes[n];
}
char __fastcall HasRaceInvitation(BYTE *pRacer)
{
    Trace(INVITE_EVENT, Index(pRacer), 0, 0, 0);
    return (char)((g_invite >> (Index(pRacer) & 31)) & 1);
}
int __fastcall AbsDifference(int nA, int nB)
{
    Trace(ABS_EVENT, nA, nB, 0, 0);
    return nA > nB ? (int)((DWORD)nA - (DWORD)nB) : (int)((DWORD)nB - (DWORD)nA);
}
static void __fastcall UnexpectedRacerState(BYTE *pRacer) { Fail("Unexpected InitializeRacerState"); }
void __fastcall DestroyObjectPool(ObjList *pPool) { Fail("Unexpected DestroyObjectPool"); }
void __fastcall SetRacerTableReady(BYTE bMode) { Fail("Unexpected SetRacerTableReady"); }
void ClearRacerAnimChunks(void) { Fail("Unexpected ClearRacerAnimChunks"); }
DWORD __fastcall FreeAssetCache(void *pCache) { Fail("Unexpected FreeAssetCache"); return 0; }
int __fastcall CalculateRacerFinishDistance(BYTE *pRacer) { Fail("Unexpected CalculateRacerFinishDistance"); return 0; }
void __fastcall InitRacerAnimChannel(BYTE *pChannel, int nKind) { Fail("Unexpected InitRacerAnimChannel"); }
void __fastcall TickAnimSequenceState(BYTE *pChannel) { Fail("Unexpected TickAnimSequenceState"); }
void __fastcall ClearRiderCommands(BYTE *pBike) { Fail("Unexpected ClearRiderCommands"); }
int GetRandomInt(void) { Fail("Unexpected GetRandomInt"); return 0; }
BYTE *__fastcall CreateEntity(ObjList *pPool, BYTE *pTemplate, int nLane, int nOffset, BYTE *pOwner)
{
    Fail("Unexpected CreateEntity");
    return 0;
}
BYTE *__fastcall FindEntityOfKindAheadOrBehind(BYTE *pNode, DWORD dwMask, char bAhead, int nRange) { Fail("Unexpected FindEntityOfKindAheadOrBehind"); return 0; }
struct RoadTile;
int __fastcall AverageCurveAngle(struct RoadTile *pTile, char bCount) { Fail("Unexpected AverageCurveAngle"); return 0; }
struct RoadTile *__fastcall StepTileByDistance(struct RoadTile *pTile, int nDistance) { Fail("Unexpected StepTileByDistance"); return 0; }
int __fastcall ApplyBikeImpact(int a0, int a1, int a2, int a3) { Fail("Unexpected ApplyBikeImpact"); return 0; }
int __fastcall ApplyRacerDriveInput(int a0, int a1) { Fail("Unexpected ApplyRacerDriveInput"); return 0; }
int __fastcall ApplyReceivedRiderEjection(int a0) { Fail("Unexpected ApplyReceivedRiderEjection"); return 0; }
int __fastcall CalculateBearingToward(int a0, int a1) { Fail("Unexpected CalculateBearingToward"); return 0; }
int __fastcall PredictRemoteRacerState(int a0, int a1) { Fail("Unexpected PredictRemoteRacerState"); return 0; }
int __fastcall ComputeVectorAngle(int a0, int a1) { Fail("Unexpected ComputeVectorAngle"); return 0; }
int __fastcall EndRaceWithOutcome(int a0, int a1) { Fail("Unexpected EndRaceWithOutcome"); return 0; }
int __fastcall FindCopInBustRange(int a0) { Fail("Unexpected FindCopInBustRange"); return 0; }
int __fastcall FindNearestEntityOfKind(int a0, int a1, int a2) { Fail("Unexpected FindNearestEntityOfKind"); return 0; }
int __fastcall FindSoonestEntityInPath(int a0, int a1, int a2, int a3, int a4, int a5, int a6, int a7) { Fail("Unexpected FindSoonestEntityInPath"); return 0; }
int __fastcall GetCameraScrollBase(int a0) { Fail("Unexpected GetCameraScrollBase"); return 0; }
int __fastcall GetEntityAvoidanceWidth(int a0) { Fail("Unexpected GetEntityAvoidanceWidth"); return 0; }
int __fastcall HandleRacerStateCombatFollow(int a0) { Fail("Unexpected HandleRacerStateCombatFollow"); return 0; }
int __fastcall IntegrateBikeLeanAngle(int a0, int a1, int a2) { Fail("Unexpected IntegrateBikeLeanAngle"); return 0; }
int __fastcall LoadRacerPositionData(int a0, int a1) { Fail("Unexpected LoadRacerPositionData"); return 0; }
int __fastcall QueueAudioEvent(int a0, int a1, int a2) { Fail("Unexpected QueueAudioEvent"); return 0; }
int __fastcall PublishWeaponHandover(int a0, int a1) { Fail("Unexpected PublishWeaponHandover"); return 0; }
int __fastcall ApplyReceivedRemount(int a0) { Fail("Unexpected ApplyReceivedRemount"); return 0; }
int __fastcall ResetRiderState(int a0) { Fail("Unexpected ResetRiderState"); return 0; }
int __fastcall SetRacerAnimation(int a0, int a1) { Fail("Unexpected SetRacerAnimation"); return 0; }
int __fastcall SetRacerNextAnimation(int a0, int a1) { Fail("Unexpected SetRacerNextAnimation"); return 0; }
int __fastcall SetRacerStartPosition(int a0, int a1) { Fail("Unexpected SetRacerStartPosition"); return 0; }
int __fastcall SetRiderAnimNext(int a0, int a1) { Fail("Unexpected SetRiderAnimNext"); return 0; }
int __fastcall SpawnCopRacer(int a0, int a1) { Fail("Unexpected SpawnCopRacer"); return 0; }
int __fastcall TakeReceivedRacerInput(int a0) { Fail("Unexpected TakeReceivedRacerInput"); return 0; }
int __fastcall UpdateRemoteFallenRiderWalk(int a0) { Fail("Unexpected UpdateRemoteFallenRiderWalk"); return 0; }
int __fastcall UpdateNitroBoost(int a0) { Fail("Unexpected UpdateNitroBoost"); return 0; }
int __fastcall ValidateCombatHit(int a0, int a1, int a2, int a3) { Fail("Unexpected ValidateCombatHit"); return 0; }
void ResetCopAfterBust(void) { Fail("Unexpected ResetCopAfterBust"); }
int g_abNetRecvEjection;
int g_abNetRecvRemount;
int g_anCameraFrame;
int g_anRiderAnimMap;
int g_bDemoMode;
int g_bPlayerFinishPlace;
DWORD g_dwFrameCounter;
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static void Redirect(void *pAddress, void *pFunction)
{
    DWORD old;
    BYTE *p = (BYTE *)pAddress;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) Fail("Cannot patch probe call boundary");
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pFunction - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    VirtualProtect(p, 5, old, &old);
}
static void Seed(void)
{
    BYTE *tables = (BYTE *)At(0xc5f20, g_adwJitteredRacerSpecs), *flags = (BYTE *)At(0xb8a10, g_abLocalPlayer);
    BYTE **segments = (BYTE **)At(0x9e820, g_pSegmentTable), **racers = (BYTE **)At(0xc7f70, &g_apRacers);
    BYTE **cache = (BYTE **)At(0x7ea40, g_apBikeTypeSpecChunks);
    signed char *colors = (signed char *)At(0xc4fb0, g_abNetworkRacerOwner);
    DWORD r = g_seed * 0x9e3779b1UL + g_kind * 0x85ebca6bUL + 1;
    int i;
    g_count[g_side] = 0; memset(g_events[g_side], 0, sizeof(g_events[g_side])); g_pairs = 0;
    for (i = 0; i < (int)(sizeof(g_world) / 4); ++i) ((DWORD *)&g_world)[i] = Next(&r);
    for (i = 0; i < 16; ++i) {
        *(DWORD *)(g_world.riders[i] + 0xe0) = 0xe0e0e0e0; *(DWORD *)(g_world.riders[i] + 0x1d8) = 0xd8d8d8d8;
        *(DWORD *)(g_world.riders[i] + 0x1dc) = 0xdcdcdcdc;
    }
    for (i = 0; i < (int)sizeof(g_adwJitteredRacerSpecs); ++i) tables[i] = (BYTE)(Next(&r) >> 24);
    tables = (BYTE *)At(0xc6b40, g_abBikeSpecDataTable);
    for (i = 0; i < (int)sizeof(g_abBikeSpecDataTable); ++i) tables[i] = (BYTE)(Next(&r) >> 24);
    for (i = 0; i < 32; ++i) { flags[i] = (BYTE)(Next(&r) >> 24); racers[i] = (BYTE *)(0xa5a50000UL + i); }
    flags[0] = (BYTE)g_grid; flags[2] = (BYTE)g_level;
    for (i = 0; i < 16; ++i) colors[i] = (signed char)((Next(&r) >> 16) % 9) - 1;
    for (i = 0; i < RACER_SEGMENT_COUNT; ++i) segments[i] = g_world.segments[i];
    for (i = 0; i < 15; ++i) cache[i] = (g_cache >> i) & 1 ? g_world.chunks[i] : 0;
    G(BYTE, 0xc5b00, g_bHasJoinedNetwork) = (BYTE)(g_net & 1); G(BYTE, 0xc5af9, g_bIsNetworkHost) = (BYTE)(g_net >> 1);
    G(int, 0xb88f8, g_nNetworkBikerMode) = g_mode; G(int, 0x642d4, g_nMaxRacerCount) = 0x5a5a;
    G(ObjList *, 0x63ad0, g_pBikePool) = (ObjList *)0xad0ad0; G(ObjList *, 0x63ad4, g_pRiderPool) = (ObjList *)0xad4ad4;
    G(BYTE *, 0x642dc, g_pCopRacer) = (BYTE *)0xc0bc0b; G(BYTE *, 0x642d8, g_pPlayerRacer) = (BYTE *)0x9a9a9a;
    G(char, 0x642e0, g_bCopNameIndex) = 0x77; G(int, 0x642e4, g_nNextPaceFrame) = 0x12345678;
    G(RacerStart *, 0x64298, g_pHumanStartGrid) = (RacerStart *)At(0x64258, g_aHumanStartGridOver4);
    G(char, 0x67a6c, g_bSelectedRacerIndex) = (char)g_selected; G(DWORD, 0x753b0, g_dwGameMode) = g_game;
    G(void *, 0x7ea7c, g_pBikeSpecArchive) = (void *)0x7ea7c7ea; G(int, 0xc5d7c, g_nGameRaceState) = g_seed % 3 ? 4 : g_seed & 3;
}
static void Rivals(void)
{
    static const signed char channels[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 127, -1, -3, -128};
    static const int lives[] = {15, 4, 3, 2, 1, 0, -2, 0x7fffffff};
    static const int counters[] = {-5, 0, 59, 60, 61, 119, 120, 300, 600, 59};
    static const int bases[] = {0, 0x10000, 0x7fff8000, -0x7fff8000};
    static const int speeds[] = {49, 50, 51, 52, 0, -5, 0x1234, 0x7fffffff};
    DWORD r = g_seed * 0x6c8e9cf5UL + g_subject * 977 + 3;
    int i, j, wide = g_seed % 5 == 4, base = bases[g_seed & 3];
    for (i = 0; i < 6; ++i) {
        BYTE *bike = g_world.bikes[i], *rider = g_world.riders[i], *ai = g_world.ai[i] + 0x600;
        *(BYTE **)(bike + 0x2fc) = rider; *(BYTE **)(rider + 0x1d8) = ai;
        *(int *)(bike + 0x1c) = base + ((int)((Next(&r) >> 16) % 25) - 12) * 256 + (int)(Next(&r) >> 24);
        *(int *)(bike + 0x324) = (int)((Next(&r) >> 16) % 3) - 1; *(int *)(bike + 0x2f4) = Next(&r) >> 31;
        *(int *)(rider + 0x1fc) = lives[(Next(&r) >> 16) & 7];
        ai[0x165] = channels[(Next(&r) >> 16) & 15];
        *(int *)(ai + 0x188) = counters[(Next(&r) >> 16) % 10];
        if (!wide) {
            for (j = 0; j < 60; ++j) ((int *)ai)[j] = (int)((Next(&r) >> 16) % 40000) - 8000;
            for (j = 0; j < 3; ++j) ((int *)(ai + 0x12c))[j] = (int)((Next(&r) >> 16) % 3000);
            for (j = 0; j < 12; ++j) ((int *)(ai + 0x1a0))[j] = (int)((Next(&r) >> 16) % 0x20000) - 0x1000;
        }
        *(int *)(ai + 0x1a4) = speeds[(Next(&r) >> 16) & 7];
        if (g_seed % 3 == 0) *(int *)(bike + 0x1c) = base + ((int)((Next(&r) >> 16) % 5) - 2) * 0x300;
    }
    if (g_cop == 3) *(BYTE **)(g_world.bikes[(g_subject + 2) % 6] + 0x2fc) = g_world.riders[g_subject];
    G(BYTE *, 0x642dc, g_pCopRacer) = g_cop ? g_world.bikes[(g_subject + g_cop - 1) % 6] : 0;
    G(BYTE *, 0x642d8, g_pPlayerRacer) = g_player ? g_world.bikes[(g_subject + (g_player - 1) * 3) % 6] : 0;
}
static int Divisible(void)
{
    int load = g_mass + g_weight / 4, load2 = g_mass + (g_weight - 75) / 8 + 75, a, b;
    if (!load || load == -1 || !load2 || load2 == -1) return 0;
    a = g_gear[0] * (g_mass + 75) / load; b = g_gear[1] * (g_mass + 75) / load;
    return a && b;
}
static void Run(Snapshot *s)
{
    static const int divisors[] = {1, 2, 7, 14, 15, 16, 100, -3, 0x7fffffff};
    BYTE *p = g_world.bikes[0], *tables;
    DWORD r = g_seed * 0x2545f491UL + 11;
    int i;
    Seed(); memset(s, 0, sizeof(*s));
    switch (g_kind) {
    case NODE_KIND:
        *(int *)(p + 0x3c) = g_width; *(int *)(p + 0x40) = g_height;
        if (g_side) PlaceNodeAtNativeScale(g_null ? 0 : p, g_x, g_y);
        else ((void (__fastcall *)(BYTE *, int, int))(g_image + 0x4ffc0))(g_null ? 0 : p, g_x, g_y);
        break;
    case SPEC_KIND:
        // The handling block lands on bike +0x1c4..+0x2f3, so the scaled fields are planted in the chunk.
        p = (BYTE *)((BikeSpec *)g_world.chunks[g_type])->handling.an - 0x1c4;
        ((BikeSpec *)g_world.chunks[g_type])->nMass = g_mass;
        *(int *)(p + 0x2a0) = g_gear[0]; *(int *)(p + 0x2a4) = g_gear[1];
        *(int *)(p + 0x250) = (int)(Next(&r) & 0xfffff) - 0x40000;
        *(int *)(p + 0x26c) = (int)(Next(&r) & 0x3ffff) - 0x10000;
        for (i = 0; i < 4; ++i) *(int *)(p + (i < 2 ? 0x254 + i * 4 : 0x270 + (i - 2) * 4)) = divisors[(g_divisor + i * 2 + g_type) % 9];
        p = g_world.bikes[0];
        if (g_side) LoadRacerSpecs(p, g_weight, g_type);
        else ((void (__fastcall *)(BYTE *, int, int))(g_image + 0x5ea0))(p, g_weight, g_type);
        break;
    case SETUP_KIND:
        *(BYTE **)(g_world.riders[0] + 0x1d8) = g_world.specs[1];
        if (g_side) SetupOpponentAI(g_world.riders[0], g_style, g_x, (char)g_racer);
        else ((void (__fastcall *)(BYTE *, int, int, char))(g_image + 0x7990))(g_world.riders[0], g_style, g_x, (char)g_racer);
        break;
    case RIVAL_KIND:
        Rivals();
        if (g_side) UpdateOpponentBehavior(g_world.bikes[g_subject]);
        else ((void (__fastcall *)(BYTE *))(g_image + 0x82f0))(g_world.bikes[g_subject]);
        break;
    case RACE_KIND:
        if (g_side) InitializeRace(); else ((void (*)(void))(g_image + 0x5600))();
        break;
    }
    for (i = 0; i < 16; ++i) {
        *(DWORD *)(g_world.riders[i] + 0xe0) = Canon(*(DWORD *)(g_world.riders[i] + 0xe0));
        *(DWORD *)(g_world.riders[i] + 0x1d8) = Canon(*(DWORD *)(g_world.riders[i] + 0x1d8));
        *(DWORD *)(g_world.riders[i] + 0x1dc) = Canon(*(DWORD *)(g_world.riders[i] + 0x1dc));
    }
    memcpy(&s->world, &g_world, sizeof(g_world));
    tables = (BYTE *)At(0xc5f20, g_adwJitteredRacerSpecs);
    memcpy(s->tables, tables, sizeof(g_adwJitteredRacerSpecs));
    memcpy(s->tables + sizeof(g_adwJitteredRacerSpecs), At(0xc6b40, g_abBikeSpecDataTable), sizeof(g_abBikeSpecDataTable));
    memcpy(s->flags, At(0xb8a10, g_abLocalPlayer), 32); memcpy(s->colors, At(0xc4fb0, g_abNetworkRacerOwner), 16);
    memcpy(s->racers, At(0xc7f70, &g_apRacers), sizeof(s->racers)); memcpy(s->cache, At(0x7ea40, g_apBikeTypeSpecChunks), sizeof(s->cache));
    s->max = G(int, 0x642d4, g_nMaxRacerCount); s->pools[0] = (DWORD)G(ObjList *, 0x63ad0, g_pBikePool);
    s->pools[1] = (DWORD)G(ObjList *, 0x63ad4, g_pRiderPool); s->cop = (DWORD)G(BYTE *, 0x642dc, g_pCopRacer);
    s->player = (DWORD)G(BYTE *, 0x642d8, g_pPlayerRacer); s->grid = Canon((DWORD)G(RacerStart *, 0x64298, g_pHumanStartGrid));
    s->bikeSpec = (DWORD)G(void *, 0x7ea7c, g_pBikeSpecArchive); s->nameIndex = G(char, 0x642e0, g_bCopNameIndex) << 16 | G(int, 0x642e4, g_nNextPaceFrame);
    s->selected = G(char, 0x67a6c, g_bSelectedRacerIndex); s->state = G(int, 0xc5d7c, g_nGameRaceState);
    s->mode = G(DWORD, 0x753b0, g_dwGameMode) << 16 | G(int, 0xb88f8, g_nNetworkBikerMode) << 8 |
              G(BYTE, 0xc5b00, g_bHasJoinedNetwork) << 1 | G(BYTE, 0xc5af9, g_bIsNetworkHost);
}
static void Check(int kind)
{
    Snapshot *s = g_snapshots;
    unsigned int i;
    g_kind = kind; g_side = 0; Run(s); g_side = 1; Run(s + 1);
    if (memcmp(s, s + 1, sizeof(*s)) || g_count[0] != g_count[1] ||
        memcmp(g_events[0], g_events[1], sizeof(g_events[0]))) {
        fprintf(stderr, "%s mismatch case=%d seed=%d null=%d x=%x y=%x width=%x height=%x type=%d mass=%d weight=%d gear=%x/%x divisor=%d\n",
            g_names[kind], g_cases, g_seed, g_null, g_x, g_y, g_width, g_height, g_type, g_mass, g_weight, g_gear[0], g_gear[1], g_divisor);
        fprintf(stderr, "  style=%x racer=%d net=%d fail=%x subject=%d cop=%d player=%d ahead=%d behind=%d level=%d mode=%d active=%d entries=%d\n",
            g_style, g_racer, g_net, g_fail, g_subject, g_cop, g_player, g_ahead, g_behind, g_level, g_mode, g_active, g_entries);
        fprintf(stderr, "  game=%d selected=%d grid=%d asset=%d cop racer=%d chunk=%lx cache=%lx invite=%lx present=%lx events=%d/%d\n",
            g_game, g_selected, g_grid, g_asset, g_copRacer, g_chunk, g_cache, g_invite, g_present, g_count[0], g_count[1]);
        for (i = 0; i < sizeof(*s); ++i) if (((BYTE *)s)[i] != ((BYTE *)(s + 1))[i]) {
            fprintf(stderr, "snapshot %u (world +%x): %x/%x\n", i, i - offsetof(Snapshot, world), ((BYTE *)s)[i], ((BYTE *)(s + 1))[i]); break;
        }
        for (i = 0; i < 160; ++i) if (memcmp(&g_events[0][i], &g_events[1][i], sizeof(Event))) {
            Event *a = &g_events[0][i], *b = &g_events[1][i];
            fprintf(stderr, "event %u: retail %lu(%lx,%lx,%lx,%lx) C %lu(%lx,%lx,%lx,%lx)\n", i, a->kind, a->a, a->b, a->c, a->d,
                    b->kind, b->a, b->b, b->c, b->d); break;
        }
        Fail("Retail and C race setup/rival behavior differ");
    }
    ++g_cases; ++g_kinds[kind];
}
int main(int argc, char **argv)
{
    static const int sizes[] = {0, 1, 0x1ff, 0x200, 0x3ff, 0x7fffffff, -1, (int)0x80000000, -16, (int)0xffffffe5};
    static const int points[] = {0, 1, -1, 234, 200, 0x7fff, 0x8000, -0x8000, 0x7fffffff, (int)0x80000000};
    static const int masses[] = {0, 1, 2, 60, 75, 76, 180, 400, -1, -74, -75, -200};
    static const int weights[] = {0, 1, 2, 3, 4, 5, 7, 8, 74, 75, 76, 82, 83, 90, 150, 151, 300, 2500,
                                  -1, -4, -5, -80, -81, 0x7fffffff, (int)0x80000000};
    static const int gears[] = {1, 3, 0x40, 0x100, 0x2e00, -5, 0x12345};
    static const int styles[] = {0, 1, 2, 3, -1, 0x100, 0x7fffffff};
    static const int roads[] = {0, 1, -1, 0x4000, -0xe20, 0x7fffffff, (int)0x80000000};
    static const int levels[] = {0, 1, 2, 3, 4, 5, 7, 255};
    static const int actives[] = {1, 2, 5, 8, 15};
    static const int copRacers[] = {15, 3, 0xff};
    int i, j, k, net;
    if (argc != 2) Fail("Usage: RACEPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    if (memcmp(g_image + 0x63c78, g_abRiderStatsTable, sizeof(g_abRiderStatsTable))) Fail("Rider stats table differs");
    if (memcmp(g_image + 0x64088, g_aAiStartGrid, sizeof(RacerStart) * 16) || memcmp(g_image + 0x64108, g_aAiStartGridLevel5, sizeof(RacerStart) * 16) ||
        memcmp(g_image + 0x64218, g_aHumanStartGrid, sizeof(RacerStart) * 8) || memcmp(g_image + 0x64258, g_aHumanStartGridOver4, sizeof(RacerStart) * 8) ||
        memcmp(g_image + 0x659b0, g_anOpponentSpeedTable, sizeof(int) * 20) || strcmp((char *)g_image + 0x642b4, g_szDataPath) ||
        strcmp((char *)g_image + 0x642bc, "BikeSpec") || strcmp((char *)g_image + 0x642c8, g_szRscExtension) ||
        *(DWORD *)(g_image + 0x64298) != (DWORD)(g_image + 0x64218)) Fail("Race image constants differ");
    g_leave = (BOOL (WINAPI *)(CRITICAL_SECTION *))GetProcAddress(GetModuleHandle("kernel32.dll"), "LeaveCriticalSection");
    if (!g_leave) Fail("Cannot find LeaveCriticalSection");
    Hook(0x43380, BuildAssetPath); Hook(0x14ef0, OpenIndexedArchive); Hook(0x153a0, LoadTaggedChunk);
    Hook(0x37b20, InitializeEntitySystem); Hook(0x31840, GetNetworkClientCount); Hook(0x38b70, CreateObjectPool);
    Hook(0x317a0, BuildRosterTable); Hook(0x2fbb0, CountRiderDataEntries); Hook(0x5990, Pair);
    Hook(0xb0e0, PublishNitroParamsToGlobals); Hook(0x40630, MarkRacerTableReady); Hook(0x32b90, ResetForkCommandIndex);
    Hook(0x55eb0, Rand); Hook(0x2e10, SelectPackRiderNameSet); Hook(0x2fb40, GetRiderDataByte);
    Hook(0x32440, DeactivateNetworkRacer); Hook(0x14910, PoolAlloc); Hook(0x48080, ReleaseGameResources);
    Hook(0x8cd0, Find); Hook(0x32500, HasRaceInvitation); Hook(0x49c20, AbsDifference);
    *(void **)(g_image + 0xca69c) = Leave;
    FlushInstructionCache(GetCurrentProcess(), g_image, 0xd0000);
    Redirect((void *)CreateBikeRiderPair, Pair); Redirect((void *)FindRacerInProximity, Find); Redirect((void *)rand, Rand);
    Redirect((void *)InitializeRacerState, UnexpectedRacerState);
    HookImport("LeaveCriticalSection", Leave);

    for (g_null = 0; g_null < 2; ++g_null) for (i = 0; i < 10; ++i) for (j = 0; j < 10; ++j) for (k = 0; k < 10; ++k) {
        g_width = sizes[i]; g_height = sizes[j]; g_x = points[k]; g_y = points[(i + j + k) % 10]; g_seed = i * 100 + j * 10 + k;
        Check(NODE_KIND);
    }
    for (g_type = 0; g_type < 15; ++g_type) for (i = 0; i < 12; ++i) for (j = 0; j < 25; ++j)
        for (g_divisor = 0; g_divisor < 3; ++g_divisor) {
            k = (i + j + g_type) % 7; g_mass = masses[i]; g_weight = weights[j];
            g_gear[0] = gears[k]; g_gear[1] = gears[(k + g_divisor + 1) % 7];
            g_cache = g_divisor == 0 ? 0 : 0x7fff; g_chunk = (i + j) % 4 == 3 ? 0xffff : 0;
            g_seed = ((g_type * 12 + i) * 25 + j) * 3 + g_divisor;
            if (Divisible()) Check(SPEC_KIND);
        }
    g_cache = 0; g_chunk = 0;
    for (g_racer = 0; g_racer < 16; ++g_racer) for (i = 0; i < 7; ++i) for (j = 0; j < 7; ++j)
        for (g_net = 0; g_net < 4; ++g_net) for (g_fail = 0; g_fail < 2; ++g_fail) {
            g_style = styles[i]; g_x = roads[j]; g_seed = g_racer * 49 + i * 7 + j + g_net * 1000; Check(SETUP_KIND);
        }
    g_net = 0; g_fail = 0;
    for (g_subject = 0; g_subject < 6; ++g_subject) for (g_cop = 0; g_cop < 4; ++g_cop) for (g_player = 0; g_player < 3; ++g_player)
        for (g_ahead = -1; g_ahead < 6; ++g_ahead) for (g_behind = -1; g_behind < 6; ++g_behind) for (i = 0; i < 8; ++i) {
            g_level = levels[i]; g_seed = (((g_subject * 4 + g_cop) * 3 + g_player) * 7 + g_ahead + 1) * 7 + g_behind + 1;
            g_invite = g_seed * 0x9e3779b1UL >> 3; Check(RIVAL_KIND);
        }
    for (net = 1; net <= 4; ++net) for (g_mode = 0; g_mode < 4; ++g_mode) for (i = 0; i < 5; ++i)
        for (g_game = 1; g_game <= 3; ++g_game) for (g_seed = 0; g_seed < 24; ++g_seed) {
            g_net = net & 3; g_active = actives[i]; g_entries = g_seed % 9; g_selected = (g_seed * 5 + i) % 16;
            g_grid = (g_seed + i) & 7; g_level = g_seed % 7; g_fail = g_seed % 4 == 3 ? 0x2a4 : 0;
            g_asset = g_seed % 5 == 4 ? 1 + (g_seed & 1) : 0; g_chunk = g_seed % 6 == 5 ? 0x8420 : 0;
            g_cache = g_seed * 0x2545f491UL >> 9; g_present = g_seed * 0x9e3779b1UL >> 5; g_copRacer = copRacers[g_seed % 3];
            Check(RACE_KIND);
        }
    printf("Race setup/rival AI: %d paired retail/C cases passed (node %d, specs %d, setup %d, rival %d, race %d;"
           " asset loads, pools, racer pairs and rival lookups controlled)\n", g_cases, g_kinds[NODE_KIND],
           g_kinds[SPEC_KIND], g_kinds[SETUP_KIND], g_kinds[RIVAL_KIND], g_kinds[RACE_KIND]);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}

// What MAF.obj and DISPCEL.obj call beyond this probe: none of it runs here.
void __fastcall PoolFree(void *pAllocation) { Fail("Unexpected cel release"); }
void __fastcall SetRenderDimensions(DWORD dwX, DWORD dwY, DWORD dwWidth, DWORD dwHeight) { Fail("Unexpected viewport change"); }
DWORD __fastcall BuildSceneRenderList(struct RenderNode *pList) { Fail("Unexpected render list"); return 0; }
void __fastcall GetSinCosForAngle(DWORD dwAngle, int *pSin, int *pCos) { Fail("Unexpected cel rotation"); }
