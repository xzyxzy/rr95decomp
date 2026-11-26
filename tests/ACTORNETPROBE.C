#include "RETAIL.H"
#include "../src/ACTORNET.H"
#include "../src/TRAFFICVIEW.H"
#include "../src/GAMEEVENT.H"
#include "../src/RACEWIRE.H"
#include "../src/TRAFFICBUILD.H"
#include "../src/TRAFFICART.H"
#include "../src/LIGHTBUILD.H"
#include "../src/ATTACKANIM.H"
#include <limits.h>

ObjList *g_pTrafficPool;
BYTE *g_pSegmentTable[128];
DWORD g_TrafficAnimRequestCar2[16][2];
AnimFrame **g_apTrafficAnimSlots[15];
extern DWORD g_dwGameMode;
extern int g_dwFixedRandomSeed;
ObjList *g_pTrafficLightPool, *g_pTrafficLightSetPool;
WORD g_wNextTrafficLightNumber;
int g_nTrafficCarNumber;
char g_nTrafficTypeCount;
int g_nNetworkTrafficEnabled;
DWORD g_adwTrafficTypeFlags[15];
extern DWORD g_aTrafficLightKindFlags[4];
extern int g_anHazardActorHeadings[4];
void __fastcall UpdateHazardActor(BYTE *pActor);
extern int g_nNetworkRiderAhead, g_nNetworkRiderBehind;
char __fastcall IsAttackAnimPlaying(BYTE *pBike);
DWORD __fastcall ByteSwap32(DWORD dwValue);
void __fastcall HandleHazardActorImpact(BYTE *pActor);
#include "../src/CAMERAFRAME.H"
int g_nMafStreamCount, g_anCameraFrame[10];
void *g_pMafStreamBank[4];
DWORD g_adwMafBankLock[4];
extern int g_nBehindSpawnTimer, g_nOncomingTrafficSpeed, g_nOncomingSpawnGap, g_nOncomingSpawnTimer, g_nAheadSpawnTimer, g_nForwardSpawnPeriod, g_nForwardTrafficSpeed;
extern signed char g_bTrafficSpeed, g_bTrafficSpacingSetting;
DWORD __fastcall GetTrafficVehicleFlags(char);
void *g_pTrafficLightPoleShape, *g_apTrafficLightLampShape[3];
void __fastcall EmitTrackSpriteQuad(struct TileView *view, struct SpriteState *sprite, int scale, int x, int y, DWORD position, char clip) { Fail("Unexpected light draw callback"); }

void __fastcall UpdateTrafficVehicle(BYTE *entity) { Fail("Unexpected traffic callback"); }
DWORD *__fastcall LoadTaggedChunk(DWORD dwTag, int nId, DWORD nFlags) { Fail("Unexpected car art load"); return 0; }
DWORD *__fastcall LoadPreparedArchive(const char *pszPath, BYTE bPreferVxd) { Fail("Unexpected car art load"); return 0; }
BYTE g_bHiResCars;
#include "../src/RACESELECT.H"
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall AppendListNode(ObjList *pList, ObjNode *pNode);
void __fastcall ApplyHazardPacket(const struct HazardReplicationPacket *pRecord);
void __fastcall ApplyTrafficLightPacket(const struct LightReplicationPacket *pRecord);
int __fastcall FindTrafficLightById(short nId, struct TrafficLight **ppEntity);
void __fastcall ProcessTrafficZoneRecord(struct EventRecord *pRecord, struct RoadTile *pTile);
char *g_CourseDataNames[5];
void *g_pTrafficArchive;
struct ShapeFrame *__fastcall ResolveAnimFrameCel(AnimChunkPair *pChunks, int nIndex, int nFrame, DWORD *pFlags) { Fail("Unexpected car art load"); return 0; }
int __fastcall SendTrafficSnapshot(struct TrafficVehicle *pEntity, struct Racer *pRacer) { Fail("Unexpected nearby replication"); return 0; }
void __fastcall SendTrafficLightSnapshot(struct TrafficLight *pEntity, short nFirstId, char bFirstPhase, struct Racer *pRacer) { Fail("Unexpected nearby replication"); }
void __fastcall SendHazardSnapshot(struct HazardActor *pEntity, struct Racer *pRacer) { Fail("Unexpected nearby replication"); }
void __fastcall UpdatePassiveEntityMotion(struct Entity *pRacer);
char __fastcall BuildAnimTableFromIdList(AnimChunkPair *pChunks, const int *pIds, AnimFrame *pFrames, int nCount) { Fail("Unexpected hazard animation table"); return 0; }
void __fastcall UpdateRacerVerticalMotion(struct Entity *pRacer) { Fail("Unexpected vertical motion"); }
void __fastcall CalculateRacerSpeed(BYTE *pRacer) { Fail("Unexpected racer speed"); }
void __fastcall LatchForkBranch(int nBranch) { Fail("Unexpected fork latch"); }
void __fastcall SelectRacerAnimFrame(struct Entity *pEntity, struct TileView *pView) { Fail("Unexpected hazard frame"); }
void __fastcall SendForkChoice(struct Racer *pRacer, int nBranch, int nPosition) { Fail("Unexpected fork choice"); }
void __fastcall SpawnCopRacer(BYTE *pTrack, DWORD dwAnnouncement) { Fail("Unexpected cop spawn"); }
void __fastcall ThrowRiderFromBike(struct Racer *pBike, const int *pRiderImpulse, const int *pBikeImpulse, int nReason) { Fail("Unexpected rider ejection"); }
void __fastcall UpdateRacerSteering(struct Racer *pBike) { Fail("Unexpected racer steering"); }
signed char g_abNetPaceCorrections[16];
int g_nRacerAcceleration;
DWORD *__fastcall PoolAlloc(unsigned int size) { Fail("Unexpected arena allocation"); return 0; }
void __fastcall PoolFree(void *allocation) { Fail("Unexpected arena release"); }
int __fastcall ApplyBikeImpact(int a0, int a1, int a2, int a3) { Fail("Unexpected ApplyBikeImpact"); return 0; }
int __fastcall ApplyReceivedRiderEjection(int a0) { Fail("Unexpected ApplyReceivedRiderEjection"); return 0; }
int __fastcall CalculateCorneringSpeed(int a0) { Fail("Unexpected CalculateCorneringSpeed"); return 0; }
int __fastcall PredictRemoteRacerState(int a0, int a1) { Fail("Unexpected PredictRemoteRacerState"); return 0; }
int __fastcall EndRaceWithOutcome(int a0, int a1) { Fail("Unexpected EndRaceWithOutcome"); return 0; }
int __fastcall FindCopInBustRange(int a0) { Fail("Unexpected FindCopInBustRange"); return 0; }
int __fastcall GetCameraScrollBase(int a0) { Fail("Unexpected GetCameraScrollBase"); return 0; }
int __fastcall HandleRacerStateCombatFollow(int a0) { Fail("Unexpected HandleRacerStateCombatFollow"); return 0; }
int __fastcall IntegrateBikeLeanAngle(int a0, int a1, int a2) { Fail("Unexpected IntegrateBikeLeanAngle"); return 0; }
int __fastcall LoadRacerPositionData(int a0, int a1) { Fail("Unexpected LoadRacerPositionData"); return 0; }
int __fastcall PublishWeaponHandover(int a0, int a1) { Fail("Unexpected PublishWeaponHandover"); return 0; }
int __fastcall ApplyReceivedRemount(int a0) { Fail("Unexpected ApplyReceivedRemount"); return 0; }
int __fastcall ResetRiderState(int a0) { Fail("Unexpected ResetRiderState"); return 0; }
int __fastcall SetLaneCruiseTargets(int a0) { Fail("Unexpected SetLaneCruiseTargets"); return 0; }
int __fastcall SetRacerStartPosition(int a0, int a1) { Fail("Unexpected SetRacerStartPosition"); return 0; }
int __fastcall TakeReceivedRacerInput(int a0) { Fail("Unexpected TakeReceivedRacerInput"); return 0; }
int __fastcall UpdateRemoteFallenRiderWalk(int a0) { Fail("Unexpected UpdateRemoteFallenRiderWalk"); return 0; }
int __fastcall UpdateOpponentBehavior(int a0) { Fail("Unexpected UpdateOpponentBehavior"); return 0; }
int __fastcall ValidateCombatHit(int a0, int a1, int a2, int a3) { Fail("Unexpected ValidateCombatHit"); return 0; }
void ResetCopAfterBust(void) { Fail("Unexpected ResetCopAfterBust"); }
int g_abBikeSpecDataTable;
int g_abNetRecvEjection;
int g_abNetRecvRemount;
int g_adwJitteredRacerSpecs;
int g_bJoystickEnabled;
int g_nJoySteerAxis;
int g_nJoyThrottleAxis;

ObjList *g_pEntityList;
int g_nMaxRacerCount, g_nTrackScrollBase, g_nRenderFarClip;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork, g_abSessionRoster[0x108];
BYTE g_bEntityReleasePending, g_abLocalPlayer[32];
// OBJSCHED.C's outside references, which these cases never reach.
int g_anRenderCameraSnapshot[10];
BYTE g_bDemoMode;
BYTE g_bPlayerFinishOrder;
int g_nRaceEndDelay;
int g_nGameRaceState;
int g_nTrackPosition;
char **g_pLocaleStrings;
struct Rider *g_pNearestRider;
int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer) { Fail("Unexpected finish distance update"); return 0; }
BYTE __fastcall DetectCollisions(ObjNode **ppHead) { Fail("Unexpected collision scan"); return 0; }
void __fastcall DispatchTileSpriteList(struct TileView *pView, int nMinPos, int nMaxPos) { Fail("Unexpected tile sprites"); }
void __fastcall EmitTileHazards(struct TileView *pView, DWORD dwKinds, int nMinPos, int nMaxPos) { Fail("Unexpected tile hazards"); }
void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal) { Fail("Unexpected race result"); }
void AdjustRacerPacingByPlace(void) { Fail("Unexpected pacing adjustment"); }
CRITICAL_SECTION g_RaceSyncLock;
RaceStatePacket g_aNetSendFork[16], g_aNetSendRaceCommand[16], g_aNetRecvFork[16], g_aNetRecvRaceCommand[16];

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define FN(rva, fn, type) (g_side ? (type)fn : (type)(g_image + (rva)))
#define GLOBAL(type, name, rva) (*(type *)(g_side ? (BYTE *)&name : g_image + (rva)))
#define ARRAY(type, name, rva) ((type *)(g_side ? (BYTE *)name : g_image + (rva)))


typedef int (__fastcall *LookupFn)(short, BYTE **);
typedef void (__fastcall *PacketFn)(const BYTE *);
typedef void (__fastcall *SyncFn)(struct TrafficVehicle *, const BYTE *);
typedef char (__fastcall *ZoneFn)(struct TrafficVehicle *);
typedef void (__fastcall *LogFn)(DWORD, const DWORD *, const DWORD *);
typedef DWORD *(__cdecl *PopFn)(void);
typedef void (__cdecl *NullFn)(void);

typedef struct Fixture {
    ObjList list;
    BYTE entities[17][0x32c];
    BYTE riders[17][0x32c];
    BYTE packet[48];
    BYTE tile[0x164], descriptor[0x40];
    DWORD position[4], velocity;
    BYTE *output;
    ObjList pool;
    BYTE spawned[3][0x210];
    BYTE segments[128][0x10], tiles[4][0x164], owners[4][0x40], lightData[2][0x120];
    AnimFrame frames[15][4];
    AnimFrame *sequences[15][3];
    ObjList lightPool, setPool;
    BYTE lights[4][0x108], lightSet[0x114];
    int lightRecord[3];
    BYTE hazard[0x468];
    AnimFrame hazardFrames[7];
    DWORD hazardBank[4], hazardTable[2], hazardLeaves[5], hazardSounds[4][3];
    AnimFrame hazardUpdateFrames[7][4];
    DWORD hazardAnimChunk[4];
} Fixture;
static Fixture g_work, g_savedWork;
static BYTE *g_image;
static int g_side, g_cases, g_seed;
static DWORD g_random, g_result[32], g_savedResult[32];
static BYTE g_saved[0x4000];
static const char *g_label;
static DWORD g_initialTemplate[26], g_initialRows[4][6];
static int g_created[4], g_noPool, g_dryPool, g_lightBound, g_reused, g_exhausted;

typedef ObjList *(__fastcall *ListFn)(ObjList *);
typedef void (__fastcall *AppendFn)(ObjList *, ObjNode *);
typedef void (__fastcall *TrafficAnimFn)(AnimChannel *, signed char);

extern BYTE g_abNetStageDirtyChallenge[0x8], g_abNetStageDirtySessionInWorld[0x8], g_abNetStageDirtyRemount[0x80], g_abNetStageDirtyTraffic[0x8], g_abNetStageDirtyPace[0x8], g_abNetStageDirtyHazard[0x8], g_abNetStageDirtyDamage[0x80], g_abNetStageDirtySessionOwners[0x8], g_abNetStageDirtyOwnerAssign[0x80], g_abNetStageDirtyRacerStatus[0x80], g_abNetStageDirtyOwnerRequest[0x80], g_abNetStageDirtyCopState[0x40], g_abNetStageDirtyLight[0x8], g_abNetStageDirtyBikePos[0x80], g_abNetStageDirtyInput[0x80], g_abNetStageDirtyRiderPos[0x80];
typedef struct Block { BYTE *data; DWORD rva, size; } Block;
static Block g_blocks[] = {
    {(BYTE *)g_adwAudioQueue, 0x97698, sizeof(g_adwAudioQueue)},
    {(BYTE *)&g_NetworkTables, 0x98118, sizeof(g_NetworkTables)},
    {g_abNetStageDirtyChallenge, 0x98da8, 0x8},
    {g_abNetStageDirtySessionInWorld, 0x98db0, 0x8},
    {g_abNetStageDirtyRemount, 0x98e50, 0x80},
    {g_abNetStageDirtyTraffic, 0x990d0, 0x8},
    {g_abNetStageDirtyPace, 0x99258, 0x8},
    {g_abNetStageDirtyHazard, 0x99320, 0x8},
    {g_abNetStageDirtyDamage, 0x99328, 0x80},
    {g_abNetStageDirtySessionOwners, 0x993a8, 0x8},
    {g_abNetStageDirtyOwnerAssign, 0x996b0, 0x80},
    {g_abNetStageDirtyRacerStatus, 0x99b30, 0x80},
    {g_abNetStageDirtyOwnerRequest, 0x99bb0, 0x80},
    {g_abNetStageDirtyCopState, 0x99d30, 0x40},
    {g_abNetStageDirtyLight, 0x99d70, 0x8},
    {g_abNetStageDirtyBikePos, 0x9ab38, 0x80},
    {g_abNetStageDirtyInput, 0x9abd8, 0x80},
    {g_abNetStageDirtyRiderPos, 0x9acd8, 0x80},
    {(BYTE *)g_abNetworkRacerOwner, 0xc4fb0, sizeof(g_abNetworkRacerOwner)},
    {(BYTE *)g_awClientInWorldMasks, 0xc4e20, sizeof(g_awClientInWorldMasks)},
    {(BYTE *)&g_apRacers, 0xc7f70, sizeof(g_apRacers)},
    {g_abNetSendCopStateBuf, 0xc5780, sizeof(g_abNetSendCopStateBuf)}
};

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Actor network %s: case=%d seed=%d side=%d\n", g_label, g_cases, g_seed, g_side);
        Fail(message);
    }
}

static void Equal(const void *a, const void *b, DWORD size, DWORD address)
{
    DWORD i;
    if (!memcmp(a, b, size)) return;
    for (i = 0; i < size; ++i) if (((BYTE *)a)[i] != ((BYTE *)b)[i]) {
        fprintf(stderr, "At 0x%08lx + 0x%lx: retail=%02x C=%02x\n", address, i, ((BYTE *)a)[i], ((BYTE *)b)[i]);
        break;
    }
    Check(0, "Retail and C state differ");
}

static DWORD Next(void)
{
    g_random = g_random * 1664525UL + 1013904223UL;
    return g_random;
}

static void Fill(void *buffer, DWORD size)
{
    BYTE *p = (BYTE *)buffer;
    while (size--) *p++ = (BYTE)(Next() >> 24);
}

static void Reset(void)
{
    int i;
    g_random = g_seed + 41;
    Fill(&g_work, sizeof(g_work));
    for (i = 0; i < COUNT(g_blocks); ++i) Fill(g_side ? g_blocks[i].data : g_image + g_blocks[i].rva, g_blocks[i].size);
    memset(&g_work.list, 0, sizeof(g_work.list));
    g_work.list.pHead = &g_work.list.headSentinel;
    g_work.list.pTail = &g_work.list.tailSentinel;
    g_work.list.headSentinel.pNext = (ObjNode *)g_work.entities[0];
    for (i = 0; i < 17; ++i) {
        *(BYTE **)g_work.entities[i] = i == 16 ? (BYTE *)&g_work.list.tailSentinel : g_work.entities[i + 1];
        g_work.entities[i][0x328] = (BYTE)(i < 16 ? i : 15);
        *(BYTE **)(g_work.entities[i] + 0x2fc) = g_work.riders[i];
        *(int *)(g_work.entities[i] + 0x324) = -1;
        ARRAY(BYTE *, &g_apRacers, 0xc7f70)[i < 16 ? i : 15] = g_work.entities[i];
        if (i < 16) ARRAY(BYTE *, &g_apRacers, 0xc7f70)[i + 16] = g_work.riders[i];
    }
    GLOBAL(ObjList *, g_pEntityList, 0x6dcc8) = &g_work.list;
    GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = g_work.entities[0];
    GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = g_work.entities[16];
    GLOBAL(int, g_nMaxRacerCount, 0x642d4) = 16;
    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = 0;
    GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = 0;
    GLOBAL(BYTE, g_bCopReleasePending, 0x6cf20) = 0x55;
    GLOBAL(BYTE, g_bCopAnnouncementPending, 0x6cf24) = 0xab;
    GLOBAL(BYTE, g_bRacerTableReady, 0x6ddd4) = 1;
    GLOBAL(BYTE, g_bEntityReleasePending, 0x977b8) = 0;
    GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = 0xfffffff8;
    GLOBAL(int, g_dwAudioQueueCount, 0x6d984) = 0;
    GLOBAL(int, g_dwAudioQueueWriteCursor, 0x6d988) = 9;
    GLOBAL(int, g_dwAudioQueueReadCursor, 0x6d98c) = 9;
    memset(ARRAY(BYTE, g_abSessionRoster, 0x97300), 0, sizeof(g_abSessionRoster));
    memset(ARRAY(BYTE, g_abClientRaceFinished, 0x972d8), 0, sizeof(g_abClientRaceFinished));
    memset(g_result, 0, sizeof(g_result));
}

static void Compare(void)
{
    int i;
    DWORD offset = 0;
    g_result[1] = GLOBAL(int, g_dwAudioQueueCount, 0x6d984);
    g_result[2] = GLOBAL(int, g_dwAudioQueueWriteCursor, 0x6d988);
    g_result[3] = GLOBAL(int, g_dwAudioQueueReadCursor, 0x6d98c);
    g_result[4] = GLOBAL(BYTE, g_bEntityReleasePending, 0x977b8);
    g_result[5] = GLOBAL(BYTE, g_bCopReleasePending, 0x6cf20);
    g_result[6] = GLOBAL(BYTE, g_bCopAnnouncementPending, 0x6cf24);
    g_result[7] = (DWORD)GLOBAL(BYTE *, g_pCopRacer, 0x642dc);
    for (i = 0; i < COUNT(g_blocks); ++i) {
        BYTE *p = g_side ? g_blocks[i].data : g_image + g_blocks[i].rva;
        Check(offset + g_blocks[i].size <= sizeof(g_saved), "Snapshot overflow");
        if (!g_side) memcpy(g_saved + offset, p, g_blocks[i].size);
        else Equal(g_saved + offset, p, g_blocks[i].size, g_blocks[i].rva + 0x400000);
        offset += g_blocks[i].size;
    }
    if (!g_side) {
        memcpy(&g_savedWork, &g_work, sizeof(g_work));
        memcpy(g_savedResult, g_result, sizeof(g_result));
    } else {
        Equal(&g_savedWork, &g_work, sizeof(g_work), 0);
        Equal(g_savedResult, g_result, sizeof(g_result), 0);
        ++g_cases;
    }
}

static void SetupList(int count, DWORD mask, int duplicate)
{
    int i;
    for (i = 0; i < count; ++i) {
        *(DWORD *)(g_work.entities[i] + 0xc4) = (i & 1) ? mask : 0xffffffff;
        *(short *)(g_work.entities[i] + 0x104) = (short)(duplicate ? 2 : i - 2);
        *(short *)(g_work.entities[i] + 0x1c4) = (short)(duplicate ? 2 : i - 2);
    }
    if (count) *(BYTE **)g_work.entities[count - 1] = (BYTE *)&g_work.list.tailSentinel;
    else g_work.list.headSentinel.pNext = &g_work.list.tailSentinel;
}

static void TestLookup(void)
{
    int fn, count, target, mask, alias, duplicate;
    static const DWORD masks[] = {0, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x3c0, 0x400, 0xffffffff};
    BYTE **output;
    g_label = "sentinel lookup and unchanged failure output";
    for (fn = 0; fn < 2; ++fn) for (count = 0; count <= 8; ++count) for (target = -3; target < 8; ++target) {
        for (mask = 0; mask < COUNT(masks); ++mask) for (alias = 0; alias < 2; ++alias) for (duplicate = 0; duplicate < 2; ++duplicate) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = count * 33 + target;
                Reset();
                SetupList(count, masks[mask], duplicate);
                output = alias ? (BYTE **)(g_work.entities[0] + 0xec) : &g_work.output;
                if (!fn) g_result[0] = FN(0x1f350, FindTrafficLightById, LookupFn)((short)target, output);
                else g_result[0] = FN(0x41660, FindEntityByShortId, LookupFn)((short)target, output);
                Compare();
            }
        }
    }
    for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        g_work.list.headSentinel.pNext = 0;
        g_result[0] = FN(0x1f350, FindTrafficLightById, LookupFn)(0, &g_work.output);
        Compare();
    }
}

static void TestActorPackets(void)
{
    int fn, ids, phase, alias;
    BYTE *packet;
    static const int offsets[] = {-1, 0xe8, 0xec, 0xf0, 0xf4, 0x100, 0x1dc, 0x1e0, 0x1e4, 0x1ec, 0x1f0};
    g_label = "tag-7/tag-8 application with aliased records";
    for (fn = 0; fn < 2; ++fn) for (ids = 0; ids < 5; ++ids) for (phase = 0; phase < 256; ++phase) {
        for (alias = 0; alias < COUNT(offsets); ++alias) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = phase * 5 + ids;
            Reset();
            SetupList(8, 0xffffffff, 0);
            packet = offsets[alias] < 0 ? g_work.packet : g_work.entities[4] + offsets[alias];
            packet[5] = (BYTE)phase;
            if (!fn) {
                *(short *)(packet + 6) = (short)(ids == 0 ? -20 : 2);
                *(short *)(packet + 8) = (short)(ids == 1 ? -20 : ids == 2 ? 2 : 3);
                FN(0x1f3a0, ApplyTrafficLightPacket, PacketFn)(packet);
            } else {
                *(WORD *)(packet + 6) = (WORD)(((ids == 0 ? 0xfff : 2) << 4) | (phase & 15));
                *(short *)(packet + 20) = (short)(phase * 257);
                FN(0x416a0, ApplyHazardPacket, PacketFn)(packet);
            }
            Compare();
        }
    }
}

static void TestTrafficSync(void)
{
    static const int ages[] = {INT_MIN, INT_MIN + 1, -65537, -46341, -481, -5, -1, 0, 1, 2, 3, 4, 5, 479, 480, 46340, 46341, 65536, INT_MAX};
    static const short speeds[] = {-32768, -32767, -481, -1, 0, 1, 479, 32767};
    static const int offsets[] = {-1, 0x14, 0x18, 0x1c, 0x20, 0xe8, 0xec, 0xf0, 0x100, 0x104, 0x108};
    int kind, age, old, speed, alias;
    BYTE *packet;
    g_label = "traffic timestamp gates, signed overflow and x87 interpolation";
    for (kind = 0; kind < 8; ++kind) for (age = 0; age < COUNT(ages); ++age) for (old = 0; old < 5; ++old) {
        for (speed = 0; speed < COUNT(speeds); ++speed) for (alias = 0; alias < COUNT(offsets); ++alias) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = age * 83 + kind + speed;
                Reset();
                packet = offsets[alias] < 0 ? g_work.packet : g_work.entities[0] + offsets[alias];
                *(DWORD *)(packet + 1) = 0xfffffff8U - ages[age];
                packet[10] = (BYTE)kind;
                *(short *)(packet + 18) = speeds[speed];
                *(int *)(g_work.entities[0] + 0x20c) = old == 0 ? 0 : old == 1 ? ages[age] :
                    old == 2 ? INT_MIN : old == 3 ? INT_MAX : -500;
                FN(0x4e5a0, SyncTrafficVehicleFromPacket, SyncFn)((struct TrafficVehicle *)g_work.entities[0], packet);
                Compare();
            }
        }
    }
    for (kind = 0; kind < 3; ++kind) for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        FN(0x4e5a0, SyncTrafficVehicleFromPacket, SyncFn)((struct TrafficVehicle *)(kind & 1 ? g_work.entities[0] : 0), kind & 2 ? g_work.packet : 0);
        Compare();
    }
}

static void TestEvents(void)
{
    int count, index, position, velocity, step;
    DWORD *ring, *pPosition, *pVelocity, *pEvent;
    g_label = "event capacity, raw words and aliased input ordering";
    for (count = -1; count <= 11; ++count) for (index = 0; index < 10; ++index) {
        for (position = 0; position < 6; ++position) for (velocity = 0; velocity < 9; ++velocity) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = index + count * 83;
                Reset();
                GLOBAL(int, g_dwAudioQueueCount, 0x6d984) = count;
                GLOBAL(int, g_dwAudioQueueWriteCursor, 0x6d988) = index;
                ring = ARRAY(DWORD, g_adwAudioQueue, 0x97698) + index * 7;
                pPosition = position == 0 ? 0 : position == 1 ? g_work.position : ring + position - 2;
                pVelocity = velocity == 0 ? 0 : velocity == 1 ? &g_work.velocity : ring + velocity - 2;
                FN(0x36830, QueueAudioEvent, LogFn)(0x7f800001U + index, pPosition, pVelocity);
                Compare();
            }
        }
    }
    g_label = "borrowed dequeue slots and long FIFO sequences";
    for (index = 0; index < 10; ++index) for (count = 0; count <= 10; ++count) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = count;
        Reset();
        GLOBAL(int, g_dwAudioQueueCount, 0x6d984) = count;
        GLOBAL(int, g_dwAudioQueueReadCursor, 0x6d98c) = index;
        pEvent = FN(0x367f0, DequeueAudioEvent, PopFn)();
        g_result[0] = pEvent ? (DWORD)((BYTE *)pEvent - ARRAY(BYTE, g_adwAudioQueue, 0x97698)) : 0xffffffff;
        Compare();
    }
    for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        for (step = 0; step < 20000; ++step) {
            if ((Next() & 7) < 5) FN(0x36830, QueueAudioEvent, LogFn)(step, g_work.position, &g_work.velocity);
            else {
                pEvent = FN(0x367f0, DequeueAudioEvent, PopFn)();
                g_result[0] = g_result[0] * 33 + (pEvent ? pEvent[0] : 0xffffffff);
                if (pEvent) pEvent[4] = step;
            }
        }
        Compare();
    }
}

static void TestCopRelease(void)
{
    int fn, mode, local, pattern, present, full, i;
    g_label = "cop teardown, ring saturation and real ownership publication";
    for (fn = 0; fn < 2; ++fn) for (mode = 0; mode < 4; ++mode) for (local = 0; local < 8; ++local) {
        for (pattern = 0; pattern < 4; ++pattern) for (present = 0; present < 2; ++present) for (full = 0; full < 2; ++full) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = local * 71 + pattern;
                Reset();
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 1);
                GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 2);
                g_work.entities[0][0x328] = (BYTE)local;
                GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = present ? g_work.entities[16] : 0;
                GLOBAL(int, g_dwAudioQueueCount, 0x6d984) = full ? 10 : 0;
                for (i = 1; i < 8; ++i) {
                    ARRAY(BYTE, g_abSessionRoster, 0x97300)[i * 0x20 + 7] = (BYTE)((i + pattern) & 1);
                    ARRAY(BYTE, g_abClientRaceFinished, 0x972d8)[i] = (BYTE)(i % 3 == pattern);
                    if (i % 3 == (pattern + 1) % 3) ARRAY(BYTE *, &g_apRacers, 0xc7f70)[i] = 0;
                    *(int *)(g_work.entities[i] + 0x324) = (i & 1) ? -1 : 1;
                }
                if (fn) FN(0x73a0, DespawnCopRacer, NullFn)();
                else FN(0x7310, ReleaseCopRacer, NullFn)();
                Compare();
            }
        }
    }
}

static void TestTrafficZone(void)
{
    int kind, flags, position, lateral, width, state;
    static const int positions[] = {-1, 0, 99, 100};
    static const int xs[] = {INT_MIN, -257, -256, -255, -1, 0, 1, 255, 256, 257, INT_MAX};
    static const int widths[] = {-257, -3, -1, 0, 1, 3, 257};
    g_label = "traffic zone gates and signed boundary rounding";
    for (kind = 0; kind < 5; ++kind) for (flags = 0; flags < 8; ++flags) for (position = 0; position < COUNT(positions); ++position) {
        for (lateral = 0; lateral < COUNT(xs); ++lateral) for (width = 0; width < COUNT(widths); ++width) for (state = 0; state < 8; ++state) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = kind * 33 + width;
                Reset();
                GLOBAL(int, g_nTrackScrollBase, 0x9f240) = 0;
                GLOBAL(int, g_nRenderFarClip, 0xb6e50) = 100;
                *(int *)(g_work.entities[0] + 0x1cc) = kind;
                *(int *)(g_work.entities[0] + 0x1c) = positions[position];
                *(int *)(g_work.entities[0] + 0x28) = xs[lateral];
                *(BYTE **)(g_work.entities[0] + 0x2c) = g_work.tile;
                *(BYTE **)(g_work.tile + 0x28) = g_work.descriptor;
                g_work.tile[0x36] = (BYTE)(flags & 3);
                g_work.tile[0x37] = flags & 4 ? 0x20 : 0;
                g_work.descriptor[0x1c] = (state & 4) ? 2 : 0;
                *(int *)(g_work.entities[0] + 0x1d4) = state & 1;
                g_work.entities[0][0x1d9] = (BYTE)(state & 2);
                *(int *)(g_work.descriptor + 0x24) = widths[width];
                *(int *)(g_work.tile + 0xe0) = -1;
                *(int *)(g_work.tile + 0xe4) = 1;
                g_result[0] = FN(0x4dc10, CheckTrafficVehicleInZone, ZoneFn)((struct TrafficVehicle *)g_work.entities[0]);
                Compare();
            }
        }
    }
}

typedef void (__fastcall *HitFn)(BYTE *);

static void TestTrafficCollision(void)
{
    int seed, mode, partner, kind, timer, full;
    int events = 0, suppressed = 0;
    DWORD rng;
    g_label = "collision randomness, event saturation and timer gates";
    for (seed = 0; seed < 128; ++seed) for (mode = 0; mode < 4; ++mode) for (partner = 0; partner < 4; ++partner) {
        for (kind = 0; kind < 4; ++kind) for (timer = 0; timer < 3; ++timer) for (full = 0; full < 2; ++full) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = seed;
                Reset();
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 1);
                GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 2);
                GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = partner == 3 ? 0 : g_work.entities[1];
                *(BYTE **)(g_work.entities[0] + 0x1a0) = g_work.entities[partner == 0 ? 1 : partner == 1 ? 2 : 0];
                *(int *)(g_work.entities[0] + 0x1cc) = kind;
                *(int *)(g_work.entities[0] + 0x1f8) = timer == 0 ? 0 : timer == 1 ? 99 : -1;
                *(DWORD *)(g_work.entities[0] + 0xc4) = (seed & 3) * 4;
                *(DWORD *)(g_work.entities[1] + 0xc4) = (seed & 3) * 4;
                *(DWORD *)(g_work.entities[2] + 0xc4) = (seed & 3) * 4;
                GLOBAL(int, g_dwAudioQueueCount, 0x6d984) = full ? 10 : 0;
                srand(seed);
                FN(0x4efa0, HandleTrafficVehicleCollision, HitFn)(g_work.entities[0]);
                rng = rand();
                g_result[8] = rng;
                if (g_side) {
                    if (GLOBAL(int, g_dwAudioQueueCount, 0x6d984) > (full ? 10 : 0)) ++events;
                    else ++suppressed;
                }
                Compare();
            }
        }
    }
    Check(events && suppressed, "Collision fixtures missed an event outcome");
}

static int EntityCount(void)
{
    ObjNode *node = g_work.list.pHead->pNext;
    int count = 0;
    while (node->pNext) {
        Check(++count <= 20, "Entity list cycle");
        Check(node->pNext->pPrev == node, "Broken next/previous link");
        node = node->pNext;
    }
    return count;
}

static void SetupTrafficBuild(int scenario, int poolMode)
{
    int i, j, count;
    BYTE *tile, *entity;
    Reset();
    memcpy(ARRAY(DWORD, g_adwTrafficEntityTemplate, 0x75698), g_initialTemplate, sizeof(g_initialTemplate));
    memcpy(ARRAY(DWORD, g_aTrafficTypeTemplateRows, 0x75700), g_initialRows, sizeof(g_initialRows));
    FN(0x38b20, InitializeList, ListFn)(&g_work.list);
    FN(0x38b20, InitializeList, ListFn)(&g_work.pool);
    GLOBAL(ObjList *, g_pTrafficPool, 0x9e654) = poolMode ? &g_work.pool : 0;
    count = poolMode < 2 ? 0 : poolMode == 2 ? 1 : 3;
    for (i = 0; i < count; ++i) {
        ObjNode *node = (ObjNode *)g_work.spawned[i];
        node->pOwner = &g_work.pool;
        FN(0x38a60, AppendListNode, AppendFn)(&g_work.pool, node);
    }
    for (i = 0; i < 4; ++i) {
        tile = g_work.tiles[i];
        memset(tile, 0, 0x164);
        memset(g_work.owners[i], 0, 0x40);
        *(BYTE **)(tile + 0x28) = g_work.owners[i];
        *(int *)(g_work.owners[i] + 8) = i * 256;
        *(int *)(tile + 0xcc) = (i - 2) * 33;
        *(int *)(tile + 0xe0) = -100;
        *(int *)(tile + 0xe4) = 100;
        *(int *)(tile + 0xe8) = -40000;
        *(int *)(tile + 0xec) = 40000;
        tile[0x36] = (BYTE)(scenario & 3);
        tile[0x37] = (BYTE)(scenario & 4 ? 0x20 : 0);
        g_work.owners[i][0x1c] = (BYTE)(scenario & 8 ? 2 : 0);
        *(int *)(g_work.owners[i] + 0x24) = scenario % 513 - 256;
    }
    for (i = 0; i < 128; ++i) {
        *(BYTE **)(g_work.segments[i] + 12) = g_work.tiles[(i + scenario) & 3];
        ARRAY(BYTE *, g_pSegmentTable, 0x9e820)[i] = g_work.segments[i];
    }
    for (i = 0; i < 15; ++i) {
        for (j = 0; j < 3; ++j) g_work.sequences[i][j] = &g_work.frames[i][j];
        g_work.frames[i][0].bTransition = (BYTE)((scenario & 1) ? 1 : 0);
        g_work.frames[i][0].bTicks = (signed char)(scenario % 255 - 128);
        g_work.frames[i][0].pFlagList = (DWORD *)g_work.packet;
        ARRAY(AnimFrame **, g_apTrafficAnimSlots, 0x74ee8)[i] = g_work.sequences[i];
        ARRAY(DWORD, g_TrafficAnimRequestCar2, 0x74db0)[(i + 1) * 2] = 0x11110000 + i;
        ARRAY(DWORD, g_TrafficAnimRequestCar2, 0x74db0)[(i + 1) * 2 + 1] = 0x22220000 + i;
    }
    if (scenario & 16) g_work.sequences[scenario % 15][0] = 0;
    for (i = 0; i < 2; ++i) {
        entity = g_work.entities[i];
        *(int *)(entity + 0xc4) = 0x40 << i;
        *(short *)(entity + 0x104) = (short)(scenario & 32 ? 5 : 5 + i);
        *(BYTE **)(entity + 0xec) = g_work.lightData[i];
        *(int *)(g_work.lightData[i] + 0x10c) = scenario & 1;
        *(int *)(g_work.lightData[i] + 0x110) = scenario & 2 ? 0x100 : 0;
        FN(0x38a60, AppendListNode, AppendFn)(&g_work.list, (ObjNode *)entity);
    }
    GLOBAL(int, g_nTrackScrollBase, 0x9f240) = scenario & 64 ? INT_MIN : 0;
    GLOBAL(int, g_nRenderFarClip, 0xb6e50) = scenario & 128 ? INT_MAX : 0x4000;
    GLOBAL(DWORD, g_dwGameMode, 0x753b0) = scenario % 4;
    GLOBAL(int, g_dwFixedRandomSeed, 0x9bce8) = scenario * 0x712345;
    srand(scenario);
}

static void CheckTrafficImages(void)
{
    int i;
    DWORD expected[26], rows[4][6];
    memcpy(expected, g_image + 0x75698, sizeof(expected));
    memcpy(rows, g_image + 0x75700, sizeof(rows));
    Check(expected[3] == (DWORD)(g_image + 0x46830) && expected[4] == (DWORD)(g_image + 0x4e710) &&
          expected[5] == (DWORD)(g_image + 0x3adc0) && expected[22] == (DWORD)(g_image + 0x4efa0),
          "Retail template callbacks differ");
    expected[3] = (DWORD)DrawTrafficVehicleSprite;
    expected[4] = (DWORD)UpdateTrafficVehicle;
    expected[5] = (DWORD)UpdatePassiveEntityMotion;
    expected[22] = (DWORD)HandleTrafficVehicleCollision;
    for (i = 0; i < 4; ++i) {
        Check(rows[i][5] == (DWORD)(g_image + 0x4efa0), "Retail row callback differs");
        rows[i][5] = (DWORD)HandleTrafficVehicleCollision;
    }
    Equal(expected, g_adwTrafficEntityTemplate, sizeof(expected), 0x475698);
    Equal(rows, g_aTrafficTypeTemplateRows, sizeof(rows), 0x475700);
    memcpy(g_initialTemplate, expected, sizeof(expected));
    memcpy(g_initialRows, rows, sizeof(rows));
}

static void CompareTrafficBuild(void)
{
    static DWORD savedTemplate[26], savedRows[4][6];
    DWORD *current = ARRAY(DWORD, g_adwTrafficEntityTemplate, 0x75698);
    DWORD *rows = ARRAY(DWORD, g_aTrafficTypeTemplateRows, 0x75700);
    g_result[8] = rand();
    g_result[9] = EntityCount();
    if (!g_side) {
        memcpy(savedTemplate, current, sizeof(savedTemplate));
        memcpy(savedRows, rows, sizeof(savedRows));
    } else {
        Equal(savedTemplate, current, sizeof(savedTemplate), 0x475698);
        Equal(savedRows, rows, sizeof(savedRows), 0x475700);
    }
    Compare();
}

static void TestTrafficAnim(void)
{
    static const DWORD frames[] = {0, 1, 0xfffff000, 0xfffffff0, 0xffffffff};
    int type, frame, seed;
    g_label = "traffic animation channel initialization";
    for (type = 0; type < 15; ++type) for (frame = 0; frame < COUNT(frames); ++frame) {
        for (seed = 0; seed < 128; ++seed) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = seed;
            SetupTrafficBuild(seed, 0);
            GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = frames[frame];
            FN(0x467e0, InitializeTrafficVehicleAnim, TrafficAnimFn)((AnimChannel *)(g_work.entities[2] + 0x70), (signed char)type);
            Compare();
        }
    }
}

static void TestTrafficBuild(void)
{
    static const int ages[] = {INT_MIN, INT_MIN + 1, -65537, -46341, -481, -5, -1, 0, 1, 2, 3, 4, 5, 479, 480, 46340, 46341, 65536, INT_MAX};
    static const short speeds[] = {-32768, -32767, -481, -1, 0, 1, 479, 32767};
    int scenario, fn, repeat, step, i, before;
    BYTE *packet;
    g_label = "traffic packet reconstruction and repeated lookup";
    for (scenario = 0; scenario < 16000; ++scenario) for (fn = 0; fn < 2; ++fn) {
        for (repeat = 1; repeat <= 4; ++repeat) for (g_side = 0; g_side < 2; ++g_side) {
            int poolMode = (scenario / 7) % 4;
            g_seed = scenario;
            SetupTrafficBuild(scenario, poolMode);
            packet = g_work.packet;
            *(DWORD *)(packet + 1) = 0xfffffff8UL - ages[(scenario / 4) % COUNT(ages)];
            *(int *)(packet + 5) = scenario % 17;
            packet[9] = (BYTE)(scenario % 15);
            packet[10] = (BYTE)(scenario % 4);
            packet[11] = (BYTE)(scenario / 3);
            *(int *)(packet + 12) = (scenario & 256) ? INT_MAX - scenario : scenario * 17 - 0x9000;
            *(short *)(packet + 16) = (short)(scenario % 5 == 0 ? -1 : scenario % 5 + 3);
            *(short *)(packet + 18) = speeds[(scenario / 11) % COUNT(speeds)];
            *(int *)(packet + 20) = (scenario & 512) ? INT_MIN + scenario : scenario * 251;
            if (scenario % 5 == 0) {
                BYTE *existing = g_work.entities[2];
                *(int *)(existing + 0xc4) = scenario & 1 ? 0x10 : 0x20;
                *(int *)(existing + 0x208) = *(int *)(packet + 5);
                *(int *)(existing + 0x20c) = INT_MAX;
                FN(0x38a60, AppendListNode, AppendFn)(&g_work.list, (ObjNode *)existing);
            }
            before = EntityCount();
            for (step = 0; step < repeat; ++step) {
                if (scenario & 1024) *(int *)(packet + 5) += step;
                if (fn) FN(0x4e220, ReceiveTrafficPacket, PacketFn)(packet);
                else FN(0x4e270, RebuildTrafficVehicleFromPacket, PacketFn)(packet);
            }
            if (g_side) {
                int created = EntityCount() - before;
                if (created) g_created[scenario % 4] += created;
                if (!poolMode) ++g_noPool;
                if (poolMode == 1) ++g_dryPool;
                if (fn && !created && poolMode >= 2) ++g_reused;
                if (repeat == 4 && g_work.pool.pHead->pNext == g_work.pool.pTail && poolMode >= 2) ++g_exhausted;
                for (i = 0; i < 3; ++i) if (((ObjNode *)g_work.spawned[i])->pOwner == &g_work.pool &&
                    (*(BYTE **)(g_work.spawned[i] + 0x1ec) == g_work.entities[0] ||
                     *(BYTE **)(g_work.spawned[i] + 0x1ec) == g_work.entities[1])) ++g_lightBound;
            }
            CompareTrafficBuild();
        }
    }
    for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = 42;
        SetupTrafficBuild(42, 3);
        FN(0x4e220, ReceiveTrafficPacket, PacketFn)(0);
        CompareTrafficBuild();
    }
    Check(g_created[0] && g_created[1] && g_created[2] && g_created[3] && g_noPool && g_dryPool &&
          g_lightBound && g_reused && g_exhausted, "Missing reconstruction path coverage");
    printf("Traffic reconstruction: created %d/%d/%d/%d, absent %d, dry %d, lights %d, reused %d, exhausted %d\n",
           g_created[0], g_created[1], g_created[2], g_created[3], g_noPool, g_dryPool, g_lightBound, g_reused, g_exhausted);
}

typedef BYTE *(__fastcall *LightAllocFn)(DWORD, int, int, BYTE *, char, BYTE *);
typedef void (__fastcall *LightSetFn)(int *, BYTE *);
typedef void (__fastcall *LightPhaseFn)(BYTE *);
typedef void (__fastcall *TrafficSpawnFn)(DWORD, char, int, BYTE *, BYTE *);
typedef DWORD (__fastcall *TrafficFlagsFn)(char);
static DWORD g_initialLight[7], g_initialSet[7];
static int g_lightCreated, g_setCreated, g_partialSets, g_hiddenLights, g_spawnKinds[4], g_phaseSpawns;

static void CheckLightImages(void)
{
    DWORD light[7], set[7];
    memcpy(light, g_image + 0x68f30, sizeof(light));
    memcpy(set, g_image + 0x68f10, sizeof(set));
    Check(light[3] == (DWORD)(g_image + 0x1f220) && light[6] == (DWORD)(g_image + 0x1f1e0), "Light callbacks differ");
    Check(set[4] == (DWORD)(g_image + 0x1f040) && set[6] == (DWORD)(g_image + 0x1f1f0), "Set callbacks differ");
    light[3] = (DWORD)DrawTrafficLight;
    light[6] = (DWORD)HandleTrafficLightDespawnNull;
    set[4] = (DWORD)UpdateTrafficLightPhase;
    set[6] = (DWORD)RetireTrafficLightSet;
    Equal(light, g_adwTrafficLightTemplate, sizeof(light), 0x468f30);
    Equal(set, g_adwTrafficLightSetTemplate, sizeof(set), 0x468f10);
    Equal(g_aTrafficLightKindFlags, g_image + 0x68f00, sizeof(g_aTrafficLightKindFlags), 0x468f00);
    memcpy(g_initialLight, light, sizeof(light));
    memcpy(g_initialSet, set, sizeof(set));
    Check(!*(int *)(g_image + 0x75688) && !*(int *)(g_image + 0x7568c), "Spawn gate image values differ");
}

static void SetupLightBuild(int scenario, int lightCount, int setCount)
{
    static const int widths[] = {-513, -256, -1, 0, 255, 256, 257, 512, 1024};
    int i, j;
    SetupTrafficBuild(scenario, scenario % 4);
    memcpy(ARRAY(DWORD, g_adwTrafficLightTemplate, 0x68f30), g_initialLight, sizeof(g_initialLight));
    memcpy(ARRAY(DWORD, g_adwTrafficLightSetTemplate, 0x68f10), g_initialSet, sizeof(g_initialSet));
    FN(0x38b20, InitializeList, ListFn)(&g_work.lightPool);
    FN(0x38b20, InitializeList, ListFn)(&g_work.setPool);
    GLOBAL(ObjList *, g_pTrafficLightPool, 0x68ee0) = &g_work.lightPool;
    GLOBAL(ObjList *, g_pTrafficLightSetPool, 0x68ee4) = &g_work.setPool;
    for (i = 0; i < lightCount; ++i) {
        ((ObjNode *)g_work.lights[i])->pOwner = &g_work.lightPool;
        FN(0x38a60, AppendListNode, AppendFn)(&g_work.lightPool, (ObjNode *)g_work.lights[i]);
    }
    if (setCount) {
        ((ObjNode *)g_work.lightSet)->pOwner = &g_work.setPool;
        FN(0x38a60, AppendListNode, AppendFn)(&g_work.setPool, (ObjNode *)g_work.lightSet);
    }
    for (i = 0; i < 4; ++i) {
        BYTE *tile = g_work.tiles[i];
        for (j = 0; j < 4; ++j) {
            *(BYTE **)(tile + 8 + j * 4) = g_work.tiles[i < 3 ? i + 1 : 3];
            *(BYTE **)(tile + 24 + j * 4) = g_work.tiles[i ? i - 1 : 0];
        }
        *(int *)(tile + 0x2c) = widths[(scenario + i) % COUNT(widths)];
        *(int *)(tile + 0x30) = widths[(scenario / 7 + i) % COUNT(widths)];
    }
    GLOBAL(int, g_nTrackScrollBase, 0x9f240) = 0;
    GLOBAL(int, g_nRenderFarClip, 0xb6e50) = 1024;
    GLOBAL(WORD, g_wNextTrafficLightNumber, 0xc5cd2) = (WORD)(0xfffd + scenario);
    GLOBAL(int, g_nTrafficCarNumber, 0xb7e98) = INT_MAX - scenario % 3;
    GLOBAL(char, g_nTrafficTypeCount, 0x74d88) = (char)(scenario % 18 - 2);
    for (i = 0; i < 15; ++i) ARRAY(DWORD, g_adwTrafficTypeFlags, 0xb8fe0)[i] = (Next() & 0x1fffff);
    GLOBAL(int, g_nNetworkRiderAhead, 0x75688) = scenario & 1;
    GLOBAL(int, g_nNetworkRiderBehind, 0x7568c) = scenario & 2;
    GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)((scenario / 13) % 3 == 1);
    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)((scenario / 13) % 3 == 2);
    *(int *)(g_work.entities[0] + 0x1c) = (scenario % 5) * 256 - 256;
    GLOBAL(int, g_nBehindSpawnTimer, 0xb7e80) = 17;
    GLOBAL(int, g_nAheadSpawnTimer, 0xb7e94) = 18;
    GLOBAL(int, g_nOncomingTrafficSpeed, 0xb7e84) = scenario * 129 + 17;
    GLOBAL(int, g_nForwardTrafficSpeed, 0xb7ea4) = -scenario * 311;
    GLOBAL(int, g_nOncomingSpawnGap, 0xb7e88) = 41;
    GLOBAL(int, g_nOncomingSpawnTimer, 0xb7e90) = 42;
    GLOBAL(int, g_nForwardSpawnPeriod, 0xb7e9c) = 43;
    GLOBAL(signed char, g_bTrafficSpeed, 0xb7e8c) = 44;
    GLOBAL(signed char, g_bTrafficSpacingSetting, 0xb7ea0) = 45;
}

static void CompareLightBuild(void)
{
    DWORD state[14];
    static DWORD saved[14];
    memcpy(state, ARRAY(DWORD, g_adwTrafficLightTemplate, 0x68f30), 28);
    memcpy(state + 7, ARRAY(DWORD, g_adwTrafficLightSetTemplate, 0x68f10), 28);
    if (!g_side) memcpy(saved, state, sizeof(state));
    else Equal(saved, state, sizeof(state), 0x468f10);
    g_result[10] = GLOBAL(WORD, g_wNextTrafficLightNumber, 0xc5cd2);
    g_result[11] = GLOBAL(int, g_nTrafficCarNumber, 0xb7e98);
    g_result[12] = GLOBAL(int, g_dwFixedRandomSeed, 0x9bce8);
    g_result[13] = GLOBAL(int, g_nOncomingTrafficSpeed, 0xb7e84);
    g_result[14] = GLOBAL(int, g_nForwardTrafficSpeed, 0xb7ea4);
    g_result[15] = GLOBAL(int, g_nOncomingSpawnGap, 0xb7e88);
    g_result[16] = GLOBAL(int, g_nOncomingSpawnTimer, 0xb7e90);
    g_result[17] = GLOBAL(int, g_nForwardSpawnPeriod, 0xb7e9c);
    g_result[18] = GLOBAL(signed char, g_bTrafficSpeed, 0xb7e8c);
    g_result[19] = GLOBAL(signed char, g_bTrafficSpacingSetting, 0xb7ea0);
    g_result[26] = GLOBAL(int, g_nBehindSpawnTimer, 0xb7e80);
    g_result[27] = GLOBAL(int, g_nAheadSpawnTimer, 0xb7e94);
    CompareTrafficBuild();
}

static void TestLightAlloc(void)
{
    static const int edges[] = {INT_MIN, INT_MAX, -65537, -40001, -257, -1, 0, 1, 255, 256, 65537};
    static const int offsets[] = {INT_MIN, INT_MAX, -256, -1, 0, 80, 128, 176, 255, 256};
    int scenario, repeat, step, i;
    g_label = "light allocation with signed midpoint overflow and pool exhaustion";
    for (scenario = 0; scenario < 2048; ++scenario) for (repeat = 1; repeat <= 5; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            SetupLightBuild(scenario, scenario % 5, 0);
            for (i = 0; i < 4; ++i) {
                *(int *)(g_work.tiles[1] + 0xe0 + i * 4) = edges[(scenario + i) % COUNT(edges)];
                *(int *)(g_work.tiles[2] + 0xe0 + i * 4) = edges[(scenario / 11 + i) % COUNT(edges)];
            }
            for (step = 0; step < repeat; ++step) {
                BYTE *light = FN(0x1ef60, AllocateTrafficLight, LightAllocFn)(scenario % 4, (scenario / 4) % 2,
                    offsets[(scenario / 8) % COUNT(offsets)], g_work.tiles[1], (char)scenario, g_work.lightSet);
                g_result[20 + step] = (DWORD)light;
                if (g_side && light) ++g_lightCreated;
            }
            CompareLightBuild();
        }
    }
}

static void TestLightSets(void)
{
    int scenario, fn, i, count;
    g_label = "light set creation, partial allocation, hidden crossing, traffic speed and spacing";
    for (scenario = 0; scenario < 12288; ++scenario) for (fn = 0; fn < 2; ++fn) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            SetupLightBuild(scenario, (scenario / 256) % 5, scenario % 7 != 0);
            g_work.lightRecord[0] = scenario % 7 - 2;
            g_work.lightRecord[1] = scenario % 9;
            ((BYTE *)g_work.lightRecord)[8] = (BYTE)scenario;
            ((BYTE *)g_work.lightRecord)[9] = (BYTE)(scenario / 256);
            ((BYTE *)g_work.lightRecord)[10] = (BYTE)(scenario * 11);
            ((BYTE *)g_work.lightRecord)[11] = (BYTE)((scenario / 7) & 1);
            g_work.tiles[1][0x3c] = (BYTE)((scenario & 4) ? 4 : 0);
            if (fn) FN(0x1ec70, ProcessTrafficZoneRecord, LightSetFn)(g_work.lightRecord, g_work.tiles[1]);
            else FN(0x1eca0, CreateTrafficLightSet, LightSetFn)(g_work.lightRecord, g_work.tiles[1]);
            if (g_side && g_work.setPool.pHead->pNext == g_work.setPool.pTail && scenario % 7) {
                ++g_setCreated;
                count = 0;
                for (i = 0; i < 4; ++i) {
                    BYTE *light = ((BYTE **)(g_work.lightSet + 0xec))[i];
                    if (light) {
                        ++count;
                        if (!*(DWORD *)(light + 0xdc)) ++g_hiddenLights;
                    }
                }
                if (count && count < 4) ++g_partialSets;
            }
            CompareLightBuild();
        }
    }
}

static void TestTrafficSpawns(void)
{
    int scenario, repeat, step, before;
    g_label = "traffic spawn eligibility, candidate filtering, PRNG and exhaustion";
    for (scenario = 0; scenario < 12000; ++scenario) for (repeat = 1; repeat <= 4; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            SetupLightBuild(scenario, 0, 0);
            before = EntityCount();
            for (step = 0; step < repeat; ++step) {
                FN(0x4df60, SpawnTrafficVehicle, TrafficSpawnFn)((scenario / 3) % 4, (char)(scenario / 12),
                    scenario & 4 ? INT_MIN + scenario : scenario * 250, scenario & 8 ? g_work.entities[0] : 0, g_work.tiles[1]);
            }
            if (g_side) g_spawnKinds[(scenario / 3) % 4] += EntityCount() - before;
            g_result[25] = FN(0x46790, GetTrafficVehicleFlags, TrafficFlagsFn)((char)(scenario % 15));
            CompareLightBuild();
        }
    }
}

static void TestLightPhases(void)
{
    static const int ticks[] = {-1561, -1, 0, 1, 60, 179, 180, 599, 600, 779, 780, 781, 1561, 3000};
    int scenario, repeat, step, i, before;
    BYTE *set, *light;
    g_label = "light phase sequence prefixes with real traffic spawning";
    for (scenario = 0; scenario < 6144; ++scenario) for (repeat = 1; repeat <= 3; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            SetupLightBuild(scenario, 0, 0);
            set = g_work.lightSet;
            *(int *)(set + 0x18) = ticks[scenario % COUNT(ticks)];
            *(int *)(set + 0xfc) = scenario & 1 ? 75 : 600;
            *(int *)(set + 0x100) = scenario & 1 ? 0 : 180;
            *(int *)(set + 0x104) = scenario & 1 ? 240 : 780;
            *(int *)(set + 0x108) = 0;
            *(int *)(set + 0x10c) = 1024;
            set[0x110] = (BYTE)(scenario % 3 + 1);
            set[0x111] = (BYTE)(scenario % 10 + 2);
            set[0x112] = 0;
            set[0x113] = 0;
            for (i = 0; i < 4; ++i) {
                light = g_work.lights[i];
                ((BYTE **)(set + 0xec))[i] = (scenario & (16 << i)) ? light : 0;
                *(BYTE **)(light + 0xec) = set;
                *(int *)(light + 0xf0) = (scenario + i) % 3;
                *(int *)(light + 0xf4) = ticks[(scenario / 5 + i) % COUNT(ticks)];
                *(int *)(light + 0xf8) = i;
                *(int *)(light + 0x1c) = (scenario / 7 + i) % 6 * 256 - 256;
                *(BYTE **)(light + 0x2c) = g_work.tiles[1];
            }
            GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = (DWORD)(scenario & 8);
            before = EntityCount();
            for (step = 0; step < repeat; ++step) FN(0x1f040, UpdateTrafficLightPhase, LightPhaseFn)(set);
            if (g_side) g_phaseSpawns += EntityCount() - before;
            CompareLightBuild();
        }
    }
    Check(g_lightCreated && g_setCreated && g_partialSets && g_hiddenLights && g_phaseSpawns &&
          g_spawnKinds[0] && g_spawnKinds[1] && g_spawnKinds[2] && g_spawnKinds[3], "Missing light/spawn path coverage");
    printf("Light chain: %d allocated, %d sets, %d partial, %d hidden; traffic %d/%d/%d/%d, phase spawns %d\n",
        g_lightCreated, g_setCreated, g_partialSets, g_hiddenLights,
        g_spawnKinds[0], g_spawnKinds[1], g_spawnKinds[2], g_spawnKinds[3], g_phaseSpawns);
}

void __fastcall UpdateTrafficSpawnTimers(int nStep);
typedef void (__fastcall *TrafficTimerFn)(int);

static void TestTrafficTimers(void)
{
    static const int values[] = {INT_MIN, INT_MIN + 1, -65537, -32768, -513, -256, -255, -1, 0, 1, 255, 256, 257, 32767, 65536, INT_MAX};
    int scenario, repeat, step, before, i, created = 0, unchanged = 0;
    g_label = "traffic timer prefixes, ring edges, signed lane byte and overflow";
    for (scenario = 0; scenario < 16000; ++scenario) for (repeat = 1; repeat <= 4; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            SetupLightBuild(scenario, 0, 0);
            GLOBAL(int, g_nBehindSpawnTimer, 0xb7e80) = values[scenario % COUNT(values)];
            GLOBAL(int, g_nAheadSpawnTimer, 0xb7e94) = values[(scenario / 5) % COUNT(values)];
            GLOBAL(int, g_nOncomingSpawnTimer, 0xb7e90) = values[(scenario / 9) % COUNT(values)];
            GLOBAL(int, g_nOncomingTrafficSpeed, 0xb7e84) = values[(scenario / 13) % COUNT(values)];
            GLOBAL(int, g_nForwardTrafficSpeed, 0xb7ea4) = values[(scenario / 17) % COUNT(values)];
            GLOBAL(int, g_nOncomingSpawnGap, 0xb7e88) = values[(scenario / 23) % COUNT(values)];
            GLOBAL(int, g_nForwardSpawnPeriod, 0xb7e9c) = values[(scenario / 29) % COUNT(values)];
            GLOBAL(int, g_nRenderFarClip, 0xb6e50) = values[(scenario / 7) % COUNT(values)];
            GLOBAL(int, g_nTrackScrollBase, 0x9f240) = values[(scenario / 11) % COUNT(values)];
            for (i = 0; i < 4; ++i) {
                *(int *)(g_work.tiles[i] + 0x30) = values[(scenario + i) % COUNT(values)];
                *(int *)(g_work.tiles[i] + 0x2c) = values[(scenario / 3 + i) % COUNT(values)];
            }
            before = EntityCount();
            for (step = 0; step < repeat; ++step) {
                FN(0x4dd90, UpdateTrafficSpawnTimers, TrafficTimerFn)(values[(scenario / 31 + step) % COUNT(values)]);
            }
            if (g_side) {
                if (EntityCount() == before) ++unchanged;
                else created += EntityCount() - before;
            }
            CompareLightBuild();
        }
    }
    Check(created && unchanged, "Traffic timer fixtures missed an allocation outcome");
    printf("Traffic timer: %d created vehicles, %d unchanged prefixes\n", created, unchanged);
}

static void TestHazardPrimitives(void)
{
    typedef char (__fastcall *AttackFn)(BYTE *);
    typedef DWORD (__fastcall *SwapFn)(DWORD);
    DWORD value = 0x12345678, expected, results[2];
    int i, weapon, sequence;
    BYTE *bike, *rider;

    g_label = "hazard tag byte swap and signed attack animation";
    Equal(g_image + 0x64430, g_anRiderAnimMap, sizeof(g_anRiderAnimMap), 0x00464430);
    for (i = 0; i < 65536; ++i) {
        value = value * 1664525UL + 1013904223UL;
        expected = (value >> 24) | ((value >> 8) & 0xff00) |
                   ((value << 8) & 0xff0000) | (value << 24);
        for (g_side = 0; g_side < 2; ++g_side) results[g_side] = FN(0x40730, ByteSwap32, SwapFn)(value);
        Check(results[0] == expected && results[1] == expected, "Byte swap differs");
        ++g_cases;
    }
    for (weapon = 0; weapon < 4; ++weapon) for (sequence = 0; sequence < 256; ++sequence) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = weapon * 256 + sequence;
            Reset();
            bike = g_work.entities[1];
            rider = g_work.riders[1];
            rider[0x1d4] = (BYTE)weapon;
            rider[0x80] = (BYTE)sequence;
            g_result[0] = FN(0x9510, IsAttackAnimPlaying, AttackFn)(bike);
            expected = (signed char)sequence == g_anRiderAnimMap[ATTACK_LEFT_PRIMARY + weapon] ||
                       (signed char)sequence == g_anRiderAnimMap[ATTACK_RIGHT_PRIMARY + weapon] ||
                       (signed char)sequence == g_anRiderAnimMap[ATTACK_LEFT_BACKHAND + weapon] ||
                       (signed char)sequence == g_anRiderAnimMap[ATTACK_RIGHT_BACKHAND + weapon];
            Check(g_result[0] == expected, "Attack sequence table or signed byte differs");
            Compare();
        }
    }
}

static void SetupHazardImpact(int scenario)
{
    static const int speeds[] = {INT_MIN, INT_MIN + 1, -16001, -16000, -1001, -1000, -999,
                                -17, -16, -15, -1, 0, 1, 15, 16, 17, 999, 1000, 1001, 16000, INT_MAX};
    static const int distances[] = {INT_MIN, -1, 0, 1, 0x3ff, 0x400, 0x401, INT_MAX};
    static const DWORD ages[] = {0, 1, 179, 180, 181, 182, 0x7fffffff, 0xffffffff};
    static const DWORD kinds[] = {4, 8, 1, 0x10, 0xc};
    int i, weapon;
    BYTE *actor, *collider, *rider;
    AnimChannel *channel;

    Reset();
    actor = g_work.hazard;
    collider = g_work.entities[2];
    rider = g_work.riders[2];
    channel = (AnimChannel *)(actor + 0x70);
    memset(channel, 0, sizeof(*channel));
    channel->ppSequences = (AnimFrame **)(actor + 0x208);
    channel->bSeq = (BYTE)(scenario % 7);
    channel->bNextSeq = 0xff;
    channel->dwDeadline = 0x12345678;
    for (i = 0; i < 7; ++i) {
        channel->ppSequences[i] = scenario & (1 << i) ? &g_work.hazardFrames[i] : 0;
        g_work.hazardFrames[i].pFlagList = scenario & 0x80 ? (DWORD *)actor : 0;
    }
    actor[0x1e0] = (BYTE)(scenario % 17 != 0);
    *(BYTE **)(actor + 0x1a0) = actor[0x1e0] ? collider : 0;
    *(int *)(actor + 0x1e8) = scenario % 8;
    *(DWORD *)(actor + 0x1c) = 0xfffffff0 + (DWORD)distances[(scenario / 3) % COUNT(distances)];
    *(DWORD *)(actor + 0x1dc) = ((scenario & 3) << 6) | (scenario % 7 == 0);
    *(int *)(actor + 0x18) = scenario % 5 - 2;
    *(int *)(actor + 0xec) = speeds[(scenario / 7) % COUNT(speeds)];
    GLOBAL(int, g_nCameraZ, 0xb7ef4) = -16;
    GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = scenario & 0x100 ? 0xfffffff8 : 200;
    *(DWORD *)(actor + 0x200) = GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) - ages[(scenario / 5) % COUNT(ages)];
    *(DWORD *)(collider + 0xc4) = kinds[(scenario / 7) % COUNT(kinds)];
    *(int *)(collider + 0xec) = speeds[scenario % COUNT(speeds)];
    *(BYTE **)(collider + 0x1c4) = g_work.entities[3];
    *(int *)(g_work.entities[3] + 0x2f4) = (scenario / 11) % 3;
    weapon = (scenario / 3) % 4;
    rider[0x1d4] = (BYTE)weapon;
    rider[0x80] = (BYTE)(scenario & 1 ? g_anRiderAnimMap[ATTACK_LEFT_PRIMARY + weapon] : scenario / 13);
    GLOBAL(DWORD, g_dwGameMode, 0x753b0) = scenario & 0x200 ? 3 : 1;
    GLOBAL(int, g_dwFixedRandomSeed, 0x9bce8) = scenario % 16 - 8;
    srand(scenario + 17);
    GLOBAL(int, g_dwAudioQueueCount, 0x6d984) = scenario % 13 ? 0 : AUDIO_EVENT_CAPACITY;
    GLOBAL(int, g_nMafStreamCount, 0x755f8) = scenario % 19 ? 4 : 1;
    g_work.hazardBank[0] = 3;
    g_work.hazardBank[3] = (DWORD)(g_work.hazardTable + 1);
    g_work.hazardTable[0] = 1;
    g_work.hazardTable[1] = (DWORD)(g_work.hazardLeaves + 1);
    g_work.hazardLeaves[0] = scenario % 11 ? 4 : 2;
    for (i = 0; i < 4; ++i) {
        ARRAY(void *, g_pMafStreamBank, 0x9e550)[i] = g_work.hazardBank;
        ARRAY(DWORD, g_adwMafBankLock, 0x9e630)[i] = scenario % 23 == 0;
        g_work.hazardLeaves[i + 1] = scenario % 29 ? (DWORD)g_work.hazardSounds[i] : 0;
        g_work.hazardSounds[i][2] = 0x53667830 + i;
    }
}

static void TestHazardImpact(void)
{
    typedef void (__fastcall *ImpactFn)(BYTE *);
    int scenario, repeat, step, i, count, index;
    int down = 0, gesture = 0, inactive = 0, terminal = 0, sounds = 0, full = 0;
    DWORD before, raw, expected, *record;
    BYTE *actor;

    g_label = "hazard collision prefixes and real animation, MAF, PRNG and event chains";
    for (scenario = 0; scenario < 8192; ++scenario) for (repeat = 1; repeat <= 3; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            SetupHazardImpact(scenario);
            actor = g_work.hazard;
            for (step = 0; step < repeat; ++step) {
                count = GLOBAL(int, g_dwAudioQueueCount, 0x6d984);
                index = GLOBAL(int, g_dwAudioQueueWriteCursor, 0x6d988);
                before = *(DWORD *)(actor + 0x200);
                FN(0x40760, HandleHazardActorImpact, ImpactFn)(actor);
                if (GLOBAL(int, g_dwAudioQueueCount, 0x6d984) != count) {
                    record = ARRAY(DWORD, g_adwAudioQueue, 0x97698) + index * (sizeof(struct AudioEvent) / sizeof(DWORD));
                    raw = g_work.hazardSounds[*(int *)(actor + 0x1e8) == 2 ? 2 : 3][2];
                    expected = (raw >> 24) | ((raw >> 8) & 0xff00) | ((raw << 8) & 0xff0000) | (raw << 24);
                    Check(record[0] == 0x16 && record[3] == expected, "Hazard sound tag or byte order differs");
                    // Retail leaves these two source stack words uninitialized; the tag and all other queue fields still compare.
                    record[1] = record[2] = 0;
                    if (g_side) ++sounds;
                }
                if (g_side && count == AUDIO_EVENT_CAPACITY && before != *(DWORD *)(actor + 0x200)) ++full;
                GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) += scenario & 0x400 ? 181 : 1;
            }
            g_result[16] = rand();
            g_result[17] = GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc);
            for (i = 0; i < 4; ++i) g_result[20 + i] = ARRAY(DWORD, g_adwMafBankLock, 0x9e630)[i];
            if (g_side) {
                if (!actor[0x1e0]) ++inactive;
                else if (scenario % 8 == 2) ++terminal;
                else if (*(int *)(actor + 0x1e8) == 2) ++down;
                else if (*(int *)(actor + 0x1e8) == 3) ++gesture;
            }
            Compare();
        }
    }
    printf("Hazard impact: %d down, %d gestures, %d inactive, %d terminal, %d sounds, %d full-queue cooldowns\n",
           down, gesture, inactive, terminal, sounds, full);
    Check(down && gesture && inactive && terminal && sounds && full, "Hazard impact coverage missed a branch");
}

static void SetupHazardUpdate(int scenario)
{
    static const int states[] = {0, 1, 2, 3, 4, 5, 7, 8, -1};
    static const int kinds[] = {5, 6, 7, 4, 10, 0, 1, 2, 3, 8, 9, -1};
    static const int lateral[] = {-64001, -38401, -38400, -38399, -1, 0, 1, 38399, 38400, 38401, 63999, 64000};
    static const int leads[] = {INT_MIN, -1, 0, 0x3f00, 0x4000, 0x4001, 0x4100, INT_MAX};
    int i, j, lightMode, lane;
    BYTE *actor, *node, *tile;
    AnimChannel *channel;

    SetupHazardImpact(scenario);
    actor = g_work.hazard;
    channel = (AnimChannel *)(actor + 0x70);
    lightMode = (scenario / 7) % 5;
    *(int *)(actor + 0x1e8) = states[scenario % COUNT(states)];
    *(int *)(actor + 0x1e4) = kinds[(scenario / COUNT(states)) % COUNT(kinds)];
    *(int *)(actor + 0x1ec) = (scenario / 11) % 4;
    *(int *)(actor + 0x1c) = 0x4000;
    *(int *)(actor + 0x28) = lateral[(scenario / 13) % COUNT(lateral)];
    *(int *)(actor + 0x1f8) = 0x4000 + (scenario % 7 - 3) * 128;
    *(int *)(actor + 0x1f0) = 0x12345678;
    *(int *)(actor + 0x1f4) = 0x87654321;
    actor[0x1fd] = 1;
    *(BYTE **)(actor + 0x2c) = g_work.tile;
    *(BYTE **)actor = g_work.entities[5];
    *(BYTE **)(actor + 4) = g_work.entities[3];
    for (i = 0; i < 4; ++i) {
        tile = g_work.tiles[i];
        tile[0x36] = scenario & 0x80 ? (BYTE)(1 << (i & 1)) : 3;
        *(int *)(tile + 0xcc) = 0;
    }
    g_work.tile[0x36] = 3;
    g_work.tile[0x37] = lightMode ? 0x18 : 0;
    *(int *)(g_work.tile + 0xcc) = 0;
    *(int *)(g_work.tile + 0xe0) = -100;
    *(int *)(g_work.tile + 0xe4) = 100;
    *(int *)(g_work.tile + 0xe8) = -200;
    *(int *)(g_work.tile + 0xec) = 200;
    for (i = 0; i < 9; ++i) {
        node = g_work.entities[i];
        *(BYTE **)node = i == 8 ? 0 : i == 3 ? actor : g_work.entities[i + 1];
        *(BYTE **)(node + 4) = i == 0 ? 0 : i == 5 ? actor : g_work.entities[i - 1];
        *(BYTE **)(node + 0x2c) = g_work.tiles[i % 4];
        *(int *)(node + 0x1c) = 0x4000 + (i - 4) * 64;
        *(int *)(node + 0x28) = *(int *)(actor + 0x28) + (scenario & 0x100 ? (i - 4) * 64000 : 0);
        *(DWORD *)(node + 0xc4) = (i + scenario) % 3 ? 4 : 0x10;
        *(int *)(node + 0x324) = (scenario + i) % 3 - 1;
        *(int *)(node + 0x108) = (scenario & 0x200 ? -1 : 1) * (scenario % 16 + 1) * 1024;
        *(int *)(node + 0xf0) = lightMode - 2;
    }
    if (lightMode >= 2) {
        *(DWORD *)(g_work.entities[3] + 0xc4) = 0x40;
        *(DWORD *)(g_work.entities[5] + 0xc4) = 0x100;
    }
    lane = *(int *)(actor + 0x28) / 256 / 250 - (*(int *)(actor + 0x28) < 0);
    actor[0x1fc] = (BYTE)(lane + (scenario & 0x400 ? 1 : 0));
    GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = scenario % 23 ? g_work.entities[0] : 0;
    *(int *)(g_work.riders[0] + 0x1c) = leads[(scenario / 17) % COUNT(leads)];
    GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)((scenario / 19) & 1);
    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)((scenario / 37) & 1);
    GLOBAL(signed char, g_bTrafficSpeed, 0xb7e8c) = (signed char)(scenario % 8);
    for (i = 0; i < 7; ++i) {
        channel->ppSequences[i] = scenario & (1 << i) ? g_work.hazardUpdateFrames[i] : 0;
        for (j = 0; j < 4; ++j) {
            memset(&g_work.hazardUpdateFrames[i][j], 0, sizeof(AnimFrame));
            g_work.hazardUpdateFrames[i][j].pFlagList = scenario & 0x40 ? (DWORD *)actor : 0;
            g_work.hazardUpdateFrames[i][j].bTicks = (signed char)(scenario % 5);
            g_work.hazardUpdateFrames[i][j].bTransition = (char)(j == 3 ? 1 : scenario % 3);
        }
    }
    channel->bSeq = (BYTE)((scenario / 108) % 8);
    if (channel->bSeq == 7) channel->bSeq = 0xff;
    channel->bFrame = 0;
    channel->bNextSeq = (BYTE)(scenario % 9 < 7 ? scenario % 7 : 0xff);
    channel->chunks.pCans = g_work.hazardBank;
    channel->chunks.pAnim = g_work.hazardAnimChunk;
    g_work.hazardAnimChunk[0] = scenario % 11 ? 0x5252414e : 0xdeadbeef;
    channel->dwDeadline = scenario & 0x20 ? (DWORD)-1 : GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) + scenario % 3;
}

static void TestHazardUpdate(void)
{
    typedef void (__fastcall *UpdateFn)(BYTE *);
    int scenario, repeat, step, i, before, after, count, index;
    int transitions[9][9] = {{0}}, ticks = 0, invalidated = 0, sounds = 0;
    DWORD *record, raw, expected;
    BYTE *actor, loaded;
    AnimChannel *channel;

    g_label = "hazard state machine, traffic signals, network lead and animation residency";
    Equal(g_image + 0x6df30, g_anHazardActorHeadings, 16, 0x0046df30);
    for (scenario = 0; scenario < 8192; ++scenario) for (repeat = 1; repeat <= 4; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            SetupHazardUpdate(scenario);
            actor = g_work.hazard;
            channel = (AnimChannel *)(actor + 0x70);
            for (step = 0; step < repeat; ++step) {
                count = GLOBAL(int, g_dwAudioQueueCount, 0x6d984);
                index = GLOBAL(int, g_dwAudioQueueWriteCursor, 0x6d988);
                before = *(int *)(actor + 0x1e8);
                loaded = actor[0x1e0];
                FN(0x40dd0, UpdateHazardActor, UpdateFn)(actor);
                if (GLOBAL(int, g_dwAudioQueueCount, 0x6d984) != count) {
                    record = ARRAY(DWORD, g_adwAudioQueue, 0x97698) + index * (sizeof(struct AudioEvent) / sizeof(DWORD));
                    raw = g_work.hazardSounds[3][2];
                    expected = (raw >> 24) | ((raw >> 8) & 0xff00) | ((raw << 8) & 0xff0000) | (raw << 24);
                    Check(record[0] == 0x16 && record[3] == expected, "Hazard update sound differs");
                    // As in the impact callback, retail supplies only the tag word of this stack payload.
                    record[1] = record[2] = 0;
                    if (g_side) ++sounds;
                }
                after = *(int *)(actor + 0x1e8);
                if (g_side) {
                    ++transitions[before >= 0 && before < 8 ? before : 8][after >= 0 && after < 8 ? after : 8];
                    if (actor[0x1e0] && channel->pFrame) ++ticks;
                    if (loaded && !actor[0x1e0]) ++invalidated;
                }
                GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) += scenario & 0x800 ? 181 : 1;
            }
            g_result[16] = rand();
            g_result[17] = GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc);
            for (i = 0; i < 4; ++i) g_result[20 + i] = ARRAY(DWORD, g_adwMafBankLock, 0x9e630)[i];
            Compare();
        }
    }
    printf("Hazard update: %d ticks, %d invalidations, %d sounds; wait/cross %d, cross/wait %d, cross/gesture %d, down %d, flag %d\n",
           ticks, invalidated, sounds, transitions[0][1], transitions[1][0], transitions[1][3], transitions[2][2], transitions[0][7]);
    Check(ticks && invalidated && sounds && transitions[0][1] && transitions[1][0] && transitions[1][3] &&
          transitions[2][2] && transitions[3][4] && transitions[3][5] && transitions[4][1] && transitions[5][1] && transitions[0][7],
          "Hazard update fixtures missed a state or residency branch");
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: ACTORNETPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Check(*(float *)(g_image + 0x626c4) == 0.25f && *(float *)(g_image + 0x626c8) == 54.0f,
          "Traffic interpolation image constants differ");
    Check(!*(int *)(g_image + 0x6d984) && !*(int *)(g_image + 0x6d988) && !*(int *)(g_image + 0x6d98c),
          "Event queue image counters differ");
    // Both sides use the linked VC4 CRT's seeded PRNG; its next result detects extra or omitted calls.
    g_image[0x55eb0] = 0xe9;
    *(DWORD *)(g_image + 0x55eb1) = (DWORD)rand - (DWORD)(g_image + 0x55eb5);
    FlushInstructionCache(GetCurrentProcess(), g_image + 0x55eb0, 5);
    *(void **)(g_image + 0xca698) = EnterCriticalSection;
    *(void **)(g_image + 0xca69c) = LeaveCriticalSection;
    InitializeCriticalSection(&g_RaceSyncLock);
    InitializeCriticalSection((CRITICAL_SECTION *)(g_image + 0xb88c0));
    TestHazardPrimitives();
    TestHazardImpact();
    TestHazardUpdate();
    TestLookup();
    TestActorPackets();
    TestTrafficSync();
    TestEvents();
    TestCopRelease();
    TestTrafficZone();
    TestTrafficCollision();
    CheckTrafficImages();
    TestTrafficAnim();
    TestTrafficBuild();
    CheckLightImages();
    TestLightAlloc();
    TestLightSets();
    TestTrafficSpawns();
    TestLightPhases();
    TestTrafficTimers();
    DeleteCriticalSection((CRITICAL_SECTION *)(g_image + 0xb88c0));
    DeleteCriticalSection(&g_RaceSyncLock);
    VirtualFree(g_image, 0, MEM_RELEASE);
    printf("PASS: %d paired actor-network cases; real lookup, event, retirement and ownership chains\n", g_cases);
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
