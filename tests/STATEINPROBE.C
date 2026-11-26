#include "RETAIL.H"
#include "../src/NETSTATEIN.H"
#include "../src/NETOWN.H"
#include "../src/ANIMCHAN.H"
#include "../src/TEXTURE.H"
#include "../src/TEXTAB.H"
#include "../src/BIKEIMPACT.H"
#include "../src/GAMEEVENT.H"
#include "../src/RACEMOVE.H"
#include "../src/OBJPOOL.H"
#include "../src/TILEFORK.H"
#include "../src/ATTACKANIM.H"
#include "../src/BIKECONTROL.H"
#include "../src/RACERCONTROL.H"
#include "../src/AISTEER.H"
#include "../src/RACERCONTACT.H"
#include "../src/RACERMOUNT.H"
#include "../src/RACERLIFE.H"
#include "../src/BIKEBOX.H"

BYTE g_bEntityReleasePending;
signed char g_bChatState;
#include <limits.h>

extern int g_nTrackScrollBase, g_nRenderFarClip;
void __fastcall PublishNitroParamsToGlobals(DWORD *pParams);

RaceStatePacket g_abNetSendRemount[16], g_abNetRecvInput[16];
BYTE g_bDemoMode;
BYTE g_bJoystickEnabled;
int g_nJoyThrottleAxis, g_nJoySteerAxis;

RaceStatePacket g_abNetRecvRiderPos[16], g_abNetRecvEjection[32], g_abNetRecvBikePos[16], g_abChallengeRecord;

extern int g_nRacerAcceleration, g_nForkCommandIndex, g_anQuarterSine[1024];
extern signed char g_abSurfaceZoneDrag[4];
extern int g_anAttackDamageScale[4];
void __fastcall ApplyAttackHitDamage(BYTE *, BYTE *);
void __fastcall ProcessCombatInteraction(BYTE *);
extern DWORD g_dwGameMode;
extern int g_dwFixedRandomSeed;
BYTE g_abLocalPlayer[32];
RaceStatePacket g_abNetSendBikePos[16];

RaceStatePacket g_abNetSendDamage[16], g_abNetSendEjection[32];
BYTE g_bRaceOver, g_bPlayerFinishOrder;
int g_nRaceEndDelay, g_nGameRaceState;
char **g_pLocaleStrings;
extern BYTE g_bRaceMessageIsPinned;
extern char g_szHudRaceMessage[256];
extern int DAT_0046dcd8;

int g_nMaxRacerCount;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork, g_abSessionRoster[0x108];
DWORD g_dwNetworkSampleStage, g_dwLatencyProbeFrame;
signed char g_abNetPaceCorrections[16];
BYTE g_bLinkLatencyFrames;
RaceStatePacket g_abNetPaceRecords[8], g_abNetRecvDamagePackets[16], g_abNetRecvRemount[16];
CRITICAL_SECTION g_RaceSyncLock;
RaceStatePacket g_aNetSendFork[16], g_aNetSendRaceCommand[16], g_aNetRecvFork[16], g_aNetRecvRaceCommand[16];
extern int g_anRiderAnimMap[74];
extern int g_nFinishLinePosition, g_aCameraScrollBases[16];
char __fastcall SetRacerAnimation(AnimChannel *, signed char);
char __fastcall SetRacerNextAnimation(AnimChannel *, signed char);
void __fastcall SyncRacerState(BYTE *);
void __fastcall ApplyReceivedRemount(BYTE *);
void __fastcall ApplyRacerOwnerSnapshot(const RaceStatePacket *);
void __fastcall ApplyInWorldMaskSnapshot(const RaceStatePacket *);
void __fastcall SetChallengeState(const RaceStatePacket *);

BYTE g_abNetBikeMountState[16];
char g_bCopNameIndex;
int g_nNetworkTransport, g_anRacerNameLocaleIds[16];
CRITICAL_SECTION g_NetSendLock;
struct Racer *__fastcall FindCopInBustRange(struct Racer *pBike) { Fail("Unexpected FindCopInBustRange"); return 0; }
int __fastcall ReleaseGameResources(int a0) { Fail("Unexpected ReleaseGameResources"); return 0; }
int g_abBikeSpecDataTable;
int g_adwJitteredRacerSpecs;
void __fastcall DrawRiderSpriteAndHazardEffect(BYTE *pRider, int *pView) { Fail("Unexpected rider draw"); }
void __fastcall DrawBikeSpritePasses(BYTE *pBike, int *pView) { Fail("Unexpected bike draw"); }
// OBJSCHED.C's outside references, which these cases never reach.
int g_anCameraFrame[10];
int g_anRenderCameraSnapshot[10];
struct Rider *g_pNearestRider;
ObjNode *__fastcall AcquirePoolNode(ObjList *pPool) { Fail("Unexpected pool node"); return 0; }
void __fastcall ReturnNodeToPool(ObjNode *pNode) { Fail("Unexpected entity release"); }
void __fastcall UnlinkListNode(ObjNode *pNode) { Fail("Unexpected entity unlink"); }
void __fastcall FreeListIfEmpty(ObjList *pList) { Fail("Unexpected list release"); }
ObjList *__fastcall InitializeList(ObjList *pList) { Fail("Unexpected list setup"); return 0; }
void __fastcall InsertSortedListNode(ObjList *pList, ObjNode *pNode, int nKeyOffset, char bAscending) { Fail("Unexpected sorted insert"); }
BYTE __fastcall DetectCollisions(ObjNode **ppHead) { Fail("Unexpected collision scan"); return 0; }
void __fastcall DispatchTileSpriteList(struct TileView *pView, int nMinPos, int nMaxPos) { Fail("Unexpected tile sprites"); }
void __fastcall EmitTileHazards(struct TileView *pView, DWORD dwKinds, int nMinPos, int nMaxPos) { Fail("Unexpected tile hazards"); }
void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal) { Fail("Unexpected race result"); }
void AdjustRacerPacingByPlace(void) { Fail("Unexpected pacing adjustment"); }
struct TileNode *__fastcall FindNextTrackSegment(struct TileNode *pTrack, int nId, struct Racer *pBike) { Fail("Unexpected track segment search"); return 0; }
void __fastcall SyncRacerPosition(BYTE *pEntity) { Fail("Unexpected position sync"); }
int g_nTrackPosition;
struct ObjList *g_pTilePool;
struct TileNode *g_pTileTreeRoot;
void __fastcall AdvanceEventState(int *pState, int nStep) { Fail("Unexpected AdvanceEventState in the state input probe"); }
void __fastcall AdvanceHazardState(int *pState, int nStep) { Fail("Unexpected AdvanceHazardState in the state input probe"); }
void __fastcall AdvanceLaneState(int *pState, int nStep) { Fail("Unexpected AdvanceLaneState in the state input probe"); }
void __fastcall AdvancePathState(int *pState, int nStep) { Fail("Unexpected AdvancePathState in the state input probe"); }
void __fastcall AdvanceResidencyState(int *pState, int nStep) { Fail("Unexpected AdvanceResidencyState in the state input probe"); }
void __fastcall AdvanceSceneryState(int *pState, int nStep) { Fail("Unexpected AdvanceSceneryState in the state input probe"); }
void __fastcall AdvanceShoulderState(int *pState, int nStep) { Fail("Unexpected AdvanceShoulderState in the state input probe"); }
void __fastcall AdvanceTileTypeState(int *pState, int nStep) { Fail("Unexpected AdvanceTileTypeState in the state input probe"); }
int *__fastcall CreateEventState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateEventState in the state input probe"); return 0; }
int *__fastcall CreateHazardState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateHazardState in the state input probe"); return 0; }
int *__fastcall CreateLaneState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateLaneState in the state input probe"); return 0; }
int *__fastcall CreatePathState(int *pState, BYTE *pChunk) { Fail("Unexpected CreatePathState in the state input probe"); return 0; }
int *__fastcall CreateResidencyState(int *pState, BYTE *pChunk, BYTE bForward) { Fail("Unexpected CreateResidencyState in the state input probe"); return 0; }
int *__fastcall CreateSceneryState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateSceneryState in the state input probe"); return 0; }
int *__fastcall CreateShoulderState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateShoulderState in the state input probe"); return 0; }
int *__fastcall CreateTileTypeState(int *pState, BYTE *pChunk) { Fail("Unexpected CreateTileTypeState in the state input probe"); return 0; }
void __fastcall InitEventState(int *pState, BYTE *pChunk, BYTE bStart) { Fail("Unexpected InitEventState in the state input probe"); }
void __fastcall InitHazardState(int *pState, BYTE *pChunk, int nLength, BYTE bStart) { Fail("Unexpected InitHazardState in the state input probe"); }
void __fastcall InitLaneState(int *pState, BYTE *pChunk, BYTE bStart) { Fail("Unexpected InitLaneState in the state input probe"); }
void __fastcall InitPathState(int *pState, BYTE *pChunk, BYTE bStart) { Fail("Unexpected InitPathState in the state input probe"); }
void __fastcall InitResidencyState(int *pState, BYTE *pChunk, int nPosition) { Fail("Unexpected InitResidencyState in the state input probe"); }
void __fastcall InitSceneryState(int *pState, BYTE *pChunk, BYTE bStart) { Fail("Unexpected InitSceneryState in the state input probe"); }
void __fastcall InitShoulderState(int *pState, BYTE *pChunk, BYTE bStart) { Fail("Unexpected InitShoulderState in the state input probe"); }
void __fastcall InitTileTypeState(int *pState, BYTE *pChunk, int nPosition) { Fail("Unexpected InitTileTypeState in the state input probe"); }
void __fastcall DestroyObjectPool(struct ObjList *pPool) { Fail("Unexpected DestroyObjectPool in the state input probe"); }
void __fastcall GetEventData(int *pState, BYTE *pType, BYTE *pParam0, BYTE *pParam1, BYTE *pParam2) { Fail("Unexpected GetEventData in the state input probe"); }
DWORD __fastcall GetEventFlags(int *pState) { Fail("Unexpected GetEventFlags in the state input probe"); return 0; }
void __fastcall GetLaneCounts(int *pState, int *pLeft, int *pRight) { Fail("Unexpected GetLaneCounts in the state input probe"); }
void __fastcall GetPathCurveAndGrade(int *pState, int *pCurve, int *pGrade) { Fail("Unexpected GetPathCurveAndGrade in the state input probe"); }
int __fastcall GetPathElevation(int *pState) { Fail("Unexpected GetPathElevation in the state input probe"); return 0; }
void __fastcall GetShoulderData(int *pState, int *pWidths, int *pHeights, BYTE *pEdgeSprite) { Fail("Unexpected GetShoulderData in the state input probe"); }
void __fastcall PlaceTileHazards(int *pState, BYTE *pTile) { Fail("Unexpected PlaceTileHazards in the state input probe"); }
void __fastcall PlaceTileScenery(int *pState, struct RoadTile *pTile) { Fail("Unexpected PlaceTileScenery in the state input probe"); }
int __fastcall ProcessTileType(int *pState, struct RoadTile *pTile) { Fail("Unexpected ProcessTileType in the state input probe"); return 0; }
void __fastcall ProcessTrafficZoneRecord(struct EventRecord *pRecord, struct RoadTile *pTile) { Fail("Unexpected ProcessTrafficZoneRecord in the state input probe"); }
void ReleaseRejoinEdges(void) { Fail("Unexpected ReleaseRejoinEdges in the state input probe"); }
void __fastcall ReleaseTreeSnapshots(struct TileNode *pNode) { Fail("Unexpected ReleaseTreeSnapshots in the state input probe"); }
void SegmentUpdateStub(void) { Fail("Unexpected SegmentUpdateStub in the state input probe"); }
void __fastcall SetSceneryAndHazardHeights(struct RoadTile *pTile) { Fail("Unexpected SetSceneryAndHazardHeights in the state input probe"); }
void TileResidencyStub(void) { Fail("Unexpected TileResidencyStub in the state input probe"); }
void __fastcall UpdateTileRenderState(struct RoadTile *pTile) { Fail("Unexpected UpdateTileRenderState in the state input probe"); }
void __fastcall AdvanceRejoinEdge(int nEdge, int nDistance) { Fail("Unexpected AdvanceRejoinEdge in the state input probe"); }
BYTE __fastcall AdvanceTileStrip(int *pStrip, int nStep) { Fail("Unexpected AdvanceTileStrip in the state input probe"); return 0; }
DWORD *__fastcall PoolAlloc(unsigned int nBytes) { Fail("Unexpected PoolAlloc in the state input probe"); return 0; }
char __fastcall BuildAnimTableFromIdList(AnimChunkPair *pChunks, const int *pIds, AnimFrame *pFrames, int nCount) { Fail("Unexpected hazard animation table"); return 0; }
ObjList *__fastcall CreateObjectPool(int nNodeSize, int nCount, ObjList *pList) { Fail("Unexpected hazard pool"); return 0; }
void __fastcall EmitTrackSpriteQuad(struct TileView *pView, struct SpriteState *pSprite, int nScale, int nX, int nY, DWORD dwPosition, char bClip) { Fail("Unexpected hazard draw"); }
void *__fastcall GetMafLeaf(DWORD dwEntry, DWORD dwTable, DWORD dwLeaf) { Fail("Unexpected hazard art"); return 0; }
void __fastcall SelectRacerAnimFrame(struct Entity *pEntity, struct TileView *pView) { Fail("Unexpected hazard frame"); }
void __fastcall UpdateHazardActor(BYTE *pActor) { Fail("Unexpected hazard update"); }
void __fastcall UpdateRacerSteering(struct Racer *pBike) { Fail("Unexpected racer steering"); }
signed char g_bTrafficSpeed;
DWORD g_dwNextHazardActorNum;
BYTE *__fastcall CreateBikeRiderPair(BYTE *pBikeTemplate, BYTE *pRiderTemplate, BYTE *pOwner,
                                     int nRoadX, int nKind, char bRacer, BYTE bSlot)
{ Fail("Unexpected racer pair"); return 0; }
void __fastcall SendRaceStateChange(DWORD dwValue, BYTE bCopName) { Fail("Unexpected race state change"); }
void __fastcall SetNetworkTransition(DWORD dwValue, BYTE bCopName, BYTE bSource) { Fail("Unexpected network transition"); }
void __fastcall SendCopAnnouncement(DWORD dwValue) { Fail("Unexpected color broadcast"); }
char GetCopNameIndex(void) { Fail("Unexpected cop name lookup"); return 0; }
void UpdateNetworkCounters(void) { Fail("Unexpected network pacing"); }
void __fastcall FlushNetworkStageFrame(int nClient) { Fail("Unexpected staging flush"); }
char __fastcall FlushNetworkQueue(int nClient) { Fail("Unexpected staging queue flush"); return 0; }
char __fastcall ProcessNetworkQueueSlot(int nClient) { Fail("Unexpected staging slot"); return 0; }
char __fastcall ProcessNetworkQueueRider(int nClient) { Fail("Unexpected staging rider"); return 0; }

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define FN(rva, fn, type) (g_side ? fn : (type)(g_image + (rva)))
#define GLOBAL(type, name, rva) (*(type *)(g_side ? (BYTE *)&name : g_image + (rva)))
#define ARRAY(type, name, rva) ((type *)(g_side ? (BYTE *)name : g_image + (rva)))


// Production definitions whose header prototypes now live in build-time records.
void __fastcall IntegrateBikeLeanAngle(struct Racer *pBike, Angle nAngle, int nInput);
int __fastcall LoadRacerPositionData(struct Entity *pEntity, struct RacerSpec *pState);

typedef void (__fastcall *SampleFn)(signed char, const NetworkInputSample *);
typedef BYTE *(__fastcall *LookupFn)(const BYTE *);
typedef int (__fastcall *StatsFn)(BYTE *);
typedef void (__fastcall *ClientFn)(int);
typedef void (__fastcall *BikeFn)(BYTE *);
typedef void (__cdecl *NullFn)(void);
typedef void (__fastcall *RecordFn)(const BYTE *);
typedef char (__fastcall *AnimFn)(AnimChannel *, signed char);
typedef void (__fastcall *OwnerPacketFn)(int, int);
typedef int (__fastcall *FindOwnerFn)(int);
typedef char (__cdecl *ReadyFn)(void);
typedef void (__fastcall *DirtyOwnerFn)(int, BYTE, BYTE, BYTE);
typedef void (__fastcall *BroadcastOwnerFn)(BYTE, BYTE, BYTE);
typedef void (__fastcall *ReceiveOwnerFn)(const BYTE *);
typedef int (__fastcall *DamageFn)(BYTE *, int);
typedef void (__fastcall *EjectFn)(BYTE *, const int *, const int *, int);
typedef char (__fastcall *ImpactFn)(BYTE *, int, int, int);
typedef void (__fastcall *OutcomeFn)(int, int);

typedef struct Fixture {
    BYTE bikes[17][0x32c];
    BYTE riders[17][0x32c];
    BYTE stats[17][0x40];
    BYTE overlap[0x400];
    BYTE node[0x30], descriptor[0x30], tile[0x164];
    AnimFrame frames[50];
    AnimFrame *sequences[50];
    NetworkInputSample sample;
    BYTE previousTile[0x164];
    BYTE links[8][0x164];
    int impulses[2][3];
    char message[256];
    char *locale[0x1af];
    BYTE combatSpecs[3][0x210];
    DWORD combatCel[4];
} Fixture;
static Fixture g_work, g_savedWork;
static BYTE *g_image;
static int g_side, g_cases, g_seed, g_stage, g_gap, g_alias;
static int g_ejectedPrefixes, g_verticalFaults, g_verticalEjections, g_verticalOutcomes;
static int g_boundaryHits[6], g_boundaryEjections, g_boundaryRewinds, g_simKinds[4];
static DWORD g_sends, g_sendHash;
static const char *g_label;
static DWORD g_random, g_result[10], g_savedResult[10];
static BYTE g_saved[0x8000];
extern BYTE g_abNetStageDirtyChallenge[0x8], g_abNetStageDirtySessionInWorld[0x8], g_abNetStageDirtyRemount[0x80], g_abNetStageDirtyTraffic[0x8], g_abNetStageDirtyPace[0x8], g_abNetStageDirtyHazard[0x8], g_abNetStageDirtyDamage[0x80], g_abNetStageDirtySessionOwners[0x8], g_abNetStageDirtyOwnerAssign[0x80], g_abNetStageDirtyRacerStatus[0x80], g_abNetStageDirtyOwnerRequest[0x80], g_abNetStageDirtyCopState[0x40], g_abNetStageDirtyLight[0x8], g_abNetStageDirtyBikePos[0x80], g_abNetStageDirtyInput[0x80], g_abNetStageDirtyRiderPos[0x80];
extern int g_anPredictedRacerState[6];
BYTE g_abNetStageFrames[0x260];
DWORD g_adwNetStageRecordCounts[8];
typedef struct Block {
    BYTE *data;
    DWORD rva, size;
} Block;
static Block g_blocks[] = {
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
    {(BYTE *)g_anPredictedRacerState, 0x98db8, sizeof(g_anPredictedRacerState)},
    {g_abNetStageFrames, 0x99430, sizeof(g_abNetStageFrames)},
    {(BYTE *)g_adwNetStageRecordCounts, 0x99690, sizeof(g_adwNetStageRecordCounts)},
    {g_abNetPaceRecords, 0xc2f10, sizeof(g_abNetPaceRecords)},
    {g_abNetRecvDamagePackets, 0xc3690, sizeof(g_abNetRecvDamagePackets)},
    {g_abNetRecvRemount, 0xc1a10, sizeof(g_abNetRecvRemount)},
    {(BYTE *)g_abNetPaceCorrections, 0xc1200, sizeof(g_abNetPaceCorrections)},
    {(BYTE *)g_abNetworkRacerOwner, 0xc4fb0, sizeof(g_abNetworkRacerOwner)},
    {(BYTE *)g_awClientInWorldMasks, 0xc4e20, sizeof(g_awClientInWorldMasks)},
    {g_abNetSendCopStateBuf, 0xc5780, sizeof(g_abNetSendCopStateBuf)},
    {(BYTE *)g_aNetIncomingOwnerRequest, 0xc4a40, sizeof(g_aNetIncomingOwnerRequest)},
    {(BYTE *)g_aNetworkReceivedRacerStatus, 0xc4bc0, sizeof(g_aNetworkReceivedRacerStatus)},
    {(BYTE *)g_aSendOwnerRequest, 0xc4e30, sizeof(g_aSendOwnerRequest)},
    {(BYTE *)g_aNetIncomingOwnerAssign, 0xc4fc0, sizeof(g_aNetIncomingOwnerAssign)},
    {(BYTE *)g_aNetRacerStateOut, 0xc5220, sizeof(g_aNetRacerStateOut)},
    {(BYTE *)g_aNetSentOwnerAssign, 0xc5480, sizeof(g_aNetSentOwnerAssign)},
    {g_abNetSendDamage, 0xc1890, sizeof(g_abNetSendDamage)},
    {g_abNetSendEjection, 0xc2610, sizeof(g_abNetSendEjection)},
    {(BYTE *)g_adwAudioQueue, 0x97698, sizeof(g_adwAudioQueue)},
    {(BYTE *)&g_dwAudioQueueCount, 0x6d984, sizeof(g_dwAudioQueueCount)},
    {(BYTE *)&g_dwAudioQueueWriteCursor, 0x6d988, sizeof(g_dwAudioQueueWriteCursor)},
    {(BYTE *)&g_dwAudioQueueReadCursor, 0x6d98c, sizeof(g_dwAudioQueueReadCursor)},
    {(BYTE *)&g_nRaceEndDelay, 0x753c4, sizeof(g_nRaceEndDelay)},
    {&g_bRaceOver, 0x753b4, sizeof(g_bRaceOver)},
    {(BYTE *)&g_nGameRaceState, 0xc5d7c, sizeof(g_nGameRaceState)},
    {&g_bRaceMessageIsPinned, 0xc5ba1, sizeof(g_bRaceMessageIsPinned)},
    {(BYTE *)g_szHudRaceMessage, 0xc5bd0, sizeof(g_szHudRaceMessage)},
    {(BYTE *)g_TileStripReverseTraversal, 0x9ea20, STRIP_BUFFER_SIZE},
    {(BYTE *)g_TileStripForwardTraversal, 0x9ee30, STRIP_BUFFER_SIZE},
    {(BYTE *)&g_nLatchedForkBranch, 0x76ce4, sizeof(g_nLatchedForkBranch)},
    {&g_bForkBranchLatched, 0x76cd4, sizeof(g_bForkBranchLatched)},
    {(BYTE *)&g_nRacerAcceleration, 0xc3cec, sizeof(g_nRacerAcceleration)},
    {(BYTE *)&g_nForkCommandIndex, 0x6cf28, sizeof(g_nForkCommandIndex)},
    {(BYTE *)g_aNetSendFork, 0xc4180, sizeof(g_aNetSendFork)},
    {g_abNetSendBikePos, 0xc3b30, sizeof(g_abNetSendBikePos)},
    {g_abNetRecvRiderPos, 0xc1400, sizeof(g_abNetRecvRiderPos)},
    {g_abNetRecvEjection, 0xc1580, sizeof(g_abNetRecvEjection)},
    {g_abNetRecvBikePos, 0xc2190, sizeof(g_abNetRecvBikePos)},
    {&g_abChallengeRecord, 0xc4d40, sizeof(g_abChallengeRecord)},
    {g_abNetSendRemount, 0xc39a0, sizeof(g_abNetSendRemount)},
    {g_abNetRecvInput, 0xc3810, sizeof(g_abNetRecvInput)},
    {(BYTE *)&g_dwInputMask, 0xb7ed0, sizeof(g_dwInputMask)},
    {&g_bDemoMode, 0x753c8, sizeof(g_bDemoMode)}
};

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "State input %s case=%d seed=%d side=%d stage=%d gap=%d alias=%d\n",
                g_label, g_cases, g_seed, g_side, g_stage, g_gap, g_alias);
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

void __fastcall RouteNetworkMessage(int client, DWORD tag, const void *data, DWORD size)
{
    DWORD i;
    Check(client == 0 && tag == 11 && size == 24, "Wrong fork transport metadata");
    Check((DWORD)data - (DWORD)ARRAY(BYTE, g_aNetSendFork, 0xc4180) < sizeof(g_aNetSendFork), "Wrong fork packet slot");
    ++g_sends;
    for (i = 0; i < size; ++i) g_sendHash = g_sendHash * 33 + ((const BYTE *)data)[i];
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
    g_random = g_seed + 23;
    Fill(&g_work, sizeof(g_work));
    for (i = 0; i < COUNT(g_blocks); ++i) {
        Fill(g_side ? g_blocks[i].data : g_image + g_blocks[i].rva, g_blocks[i].size);
    }
    memset(ARRAY(BYTE *, &g_apRacers, 0xc7f70), 0, sizeof(g_apRacers));
    for (i = 0; i < 17; ++i) {
        g_work.bikes[i][0x328] = (BYTE)(i < 16 ? i : 15);
        *(int *)(g_work.bikes[i] + 0xc4) = NETWORK_ACTOR_BIKE;
        *(BYTE **)(g_work.bikes[i] + 0x2fc) = g_work.riders[i];
        *(BYTE **)(g_work.riders[i] + 0x1c4) = g_work.bikes[i];
        *(BYTE **)(g_work.riders[i] + 0x1e0) = g_work.stats[i];
        *(int *)(g_work.bikes[i] + 0x324) = 2;
        if (i < 16) {
            ARRAY(BYTE *, &g_apRacers, 0xc7f70)[i] = g_work.bikes[i];
            ARRAY(signed char, g_abNetworkRacerOwner, 0xc4fb0)[i] = (signed char)(i & 7);
            ARRAY(int, g_aCameraScrollBases, 0xc4580)[i] = i * 2;
        }
    }
    for (i = 0; i < 50; ++i) {
        g_work.frames[i].pFlagList = (DWORD *)g_work.overlap;
        g_work.sequences[i] = g_work.frames + i;
    }
    GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = g_work.bikes[0];
    GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = g_work.bikes[16];
    GLOBAL(int, g_nMaxRacerCount, 0x642d4) = 16;
    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = 0;
    GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = 0;
    GLOBAL(BYTE, g_bRacerTableReady, 0x6ddd4) = 1;
    GLOBAL(BYTE, g_bCopReleasePending, 0x6cf20) = 0x55;
    GLOBAL(BYTE, g_bCopAnnouncementPending, 0x6cf24) = 0xab;
    GLOBAL(BYTE, g_bLinkLatencyFrames, 0x6ddd8) = 0xc7;
    GLOBAL(DWORD, g_dwNetworkSampleStage, 0x6dddc) = 0;
    GLOBAL(DWORD, g_dwLatencyProbeFrame, 0xc1880) = 0;
    GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = 0xfffffff8;
    GLOBAL(int, g_nFinishLinePosition, 0xb6e58) = 90000;
    GLOBAL(int, g_dwAudioQueueCount, 0x6d984) = g_seed % 11;
    GLOBAL(int, g_dwAudioQueueWriteCursor, 0x6d988) = g_seed % 10;
    GLOBAL(int, g_dwAudioQueueReadCursor, 0x6d98c) = g_seed % 10;
    GLOBAL(int, g_nRaceEndDelay, 0x753c4) = 0;
    GLOBAL(BYTE, g_bRaceOver, 0x753b4) = 0;
    GLOBAL(BYTE, g_bPlayerFinishOrder, 0xc5d78) = 2;
    g_work.message[g_seed & 255] = 0;
    g_work.locale[0x1ae] = g_work.message;
    GLOBAL(char **, g_pLocaleStrings, 0x75378) = g_work.locale;
    memset(g_result, 0, sizeof(g_result));
    g_sends = g_sendHash = 0;
}

static void Compare(void)
{
    int i;
    DWORD offset = 0;
    g_result[8] = g_sends;
    g_result[9] = g_sendHash;
    g_result[1] = GLOBAL(DWORD, g_dwNetworkSampleStage, 0x6dddc);
    g_result[2] = GLOBAL(BYTE, g_bLinkLatencyFrames, 0x6ddd8);
    g_result[3] = GLOBAL(BYTE, g_bCopReleasePending, 0x6cf20);
    g_result[4] = GLOBAL(BYTE, g_bCopAnnouncementPending, 0x6cf24);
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

static NetworkInputSample *History(int slot)
{
    return ARRAY(NetworkInputSample, g_NetworkTables.abInputHistory[slot], 0x98198 + slot * 0xa8);
}

static void TestHistory(void)
{
    static const DWORD stages[] = {0, 1, 2, 3, 4, 0xffffffffUL};
    static const int gaps[] = {(-2147483647 - 1), -21, -1, 0, 1, 2, 3, 4, 7, 8, 15, 16, 19, 20, 21, 0x7fffffff};
    static const DWORD values[] = {0, 1, 0xffffffffUL, 0x7fffffff, 0x80000000, 0x12345678};
    NetworkInputSample *history, *sample;
    DWORD frame;
    int slot, stage, gap, flag, value, i, previous;
    g_label = "three-sample history";
    for (slot = 0; slot < 16; ++slot) for (stage = 0; stage < COUNT(stages); ++stage) {
        for (gap = 0; gap < COUNT(gaps); ++gap) for (flag = 0; flag < 4; ++flag) {
            for (value = 0; value < COUNT(values); ++value) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = slot * 997 + stage * 71 + value;
                g_stage = stages[stage]; g_gap = gaps[gap]; g_alias = 0;
                Reset();
                history = History(slot);
                GLOBAL(DWORD, g_dwNetworkSampleStage, 0x6dddc) = stages[stage];
                for (i = 0; i < 3; ++i) {
                    history[i].bFlags = (BYTE)flag;
                    history[i].dwFrame = 0xfffffff8;
                    history[i].anValues[0] = values[value];
                    history[i].anValues[3] = values[(value + 1) % COUNT(values)];
                    history[i].anValues[1] = values[(value + 2) % COUNT(values)];
                }
                g_work.sample.dwFrame = 0xfffffff8UL + gaps[gap];
                g_work.sample.anValues[0] = values[(value + 3) % COUNT(values)];
                g_work.sample.anValues[3] = values[(value + 4) % COUNT(values)];
                g_work.sample.anValues[1] = values[(value + 5) % COUNT(values)];
                FN(0x3fe90, ProcessNetworkInput, SampleFn)((signed char)slot, &g_work.sample);
                Compare();
            }
        }
    }
    g_label = "aliased sample histories";
    for (slot = 0; slot < 16; ++slot) for (stage = 0; stage < COUNT(stages); ++stage) {
        for (gap = 0; gap < COUNT(gaps); ++gap) for (g_alias = 1; g_alias <= 6; ++g_alias) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = stage * 717 + slot * 17 + g_alias;
                g_stage = stages[stage]; g_gap = gaps[gap];
                Reset();
                history = History(slot);
                GLOBAL(DWORD, g_dwNetworkSampleStage, 0x6dddc) = stages[stage];
                previous = stages[stage] == 1 ? 0 : stages[stage] == 2 ? 1 : 2;
                frame = history[previous].dwFrame;
                sample = g_alias <= 3 ? history + g_alias - 1 :
                    (NetworkInputSample *)((BYTE *)history + (g_alias == 4 ? 1 : g_alias == 5 ? 4 : 60));
                sample->dwFrame = frame + gaps[gap];
                FN(0x3fe90, ProcessNetworkInput, SampleFn)((signed char)slot, sample);
                Compare();
            }
        }
    }
    g_alias = 0;
}

static void TestHistorySequence(void)
{
    static const int steps[] = {1, 2, 20, 21, 0, -1, 3, 7, 16, 1};
    BYTE saved[40][sizeof(g_NetworkTables)];
    DWORD stages[40];
    int seed, step, slot;
    g_label = "interleaved racers share fill stage";
    for (seed = 0; seed < 50; ++seed) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = seed;
        Reset();
        for (step = 0; step < 40; ++step) {
            slot = (seed + step * 3) & 15;
            Fill(&g_work.sample, sizeof(g_work.sample));
            g_work.sample.dwFrame = (DWORD)(step * 13 + steps[(seed + step) % COUNT(steps)]);
            FN(0x3fe90, ProcessNetworkInput, SampleFn)((signed char)slot, &g_work.sample);
            if (!g_side) {
                memcpy(saved[step], g_image + 0x98118, sizeof(saved[step]));
                stages[step] = GLOBAL(DWORD, g_dwNetworkSampleStage, 0x6dddc);
            } else {
                Equal(saved[step], &g_NetworkTables, sizeof(saved[step]), 0x498118);
                Check(stages[step] == g_dwNetworkSampleStage, "Shared fill stage differs");
                ++g_cases;
            }
        }
    }
}

static void TestReceiveHelpers(void)
{
    static const DWORD frames[] = {0, 1, 0xffffffffUL, 0x80000000, 0x12345678};
    int client, mode, frame, match, tag, slot, shape, bits, i, cop, count;
    BYTE *packet, *entity;
    g_label = "pace record sync and latency echo";
    for (client = 0; client < 8; ++client) for (mode = 0; mode < 2; ++mode) {
        for (frame = 0; frame < COUNT(frames); ++frame) for (match = 0; match < 2; ++match) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = client * 717 + frame;
                Reset();
                packet = ARRAY(BYTE, g_abNetPaceRecords, 0xc2f10) + client * 24;
                *(DWORD *)(packet + 6) = frames[frame] ^ match;
                GLOBAL(DWORD, g_dwLatencyProbeFrame, 0xc1880) = frames[frame];
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)mode;
                FN(0x40340, SyncPaceRecord, ClientFn)(client);
                Compare();
            }
        }
    }
    g_label = "tag-5 damage application";
    for (mode = 0; mode < 4; ++mode) for (tag = 0; tag < 256; ++tag) {
        for (slot = 0; slot < 16; ++slot) for (shape = 0; shape < 3; ++shape) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = tag * 11 + slot;
                Reset();
                packet = ARRAY(BYTE, g_abNetRecvDamagePackets, 0xc3690) + slot * 24;
                packet[0] = (BYTE)tag;
                *(WORD *)(packet + 5) = slot & 1 ? 0xffff : 0;
                *(WORD *)(packet + 7) = slot & 1 ? 0x8000 : 1;
                *(WORD *)(packet + 9) = slot & 1 ? 0x7fff : 0xff00;
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 1);
                GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 2);
                entity = shape == 1 ? g_work.riders[slot] : g_work.bikes[slot];
                if (shape == 2) *(BYTE **)(g_work.riders[slot] + 0x1e0) = packet - 0x38 + 5;
                g_result[0] = FN(0x3cbb0, ApplyRacerDamage, StatsFn)(entity);
                // Normalize the fixture pointer; packet-array addresses differ between images.
                if (shape == 2) *(BYTE **)(g_work.riders[slot] + 0x1e0) = g_work.stats[slot];
                Compare();
            }
        }
    }
    g_label = "record racer lookup";
    for (mode = 0; mode < 2; ++mode) for (tag = 0; tag < 256; ++tag) {
        for (bits = 0; bits < 4; ++bits) for (cop = 0; cop < 2; ++cop) for (count = 1; count <= 16; count += 3) {
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                for (i = 0; i < 16; ++i) if ((i + bits) % 4 == 0) ARRAY(BYTE *, &g_apRacers, 0xc7f70)[i] = 0;
                GLOBAL(BYTE, g_bRacerTableReady, 0x6ddd4) = (BYTE)mode;
                GLOBAL(int, g_nMaxRacerCount, 0x642d4) = count;
                if (!cop) GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = 0;
                g_work.overlap[0] = (BYTE)tag;
                g_result[0] = (DWORD)FN(0x3c7d0, HandleRacerIdByte, LookupFn)(g_work.overlap);
                Compare();
            }
        }
    }
    g_label = "cop-dependent locked transition clear";
    for (mode = 0; mode < 256; ++mode) for (cop = 0; cop < 2; ++cop) for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        GLOBAL(BYTE, g_bCopReleasePending, 0x6cf20) = (BYTE)mode;
        GLOBAL(BYTE, g_bCopAnnouncementPending, 0x6cf24) = (BYTE)mode;
        if (!cop) GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = 0;
        FN(0x321f0, HandleCopReleaseRecord, RecordFn)(g_work.overlap);
        Compare();
    }
}

static void TestAnimation(void)
{
    AnimChannel *channel;
    int seq, state, fn, fallback;
    g_label = "animation fallback and idle sentinel";
    for (seq = -1; seq < 50; ++seq) for (state = 0; state < 5; ++state) for (fn = 0; fn < 2; ++fn) {
        for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            channel = (AnimChannel *)(g_work.bikes[0] + 0x70);
            channel->ppSequences = g_work.sequences;
            if (seq >= 0) {
                fallback = g_anRiderAnimMap[seq];
                if (state == 1 || state == 3) g_work.sequences[seq] = 0;
                if (state == 2 || state == 4) g_work.frames[seq].pFlagList = 0;
                if (state == 3) g_work.sequences[fallback] = 0;
                if (state == 4) g_work.frames[fallback].pFlagList = 0;
            } else channel->ppSequences = 0;
            if (fn) g_result[0] = (BYTE)FN(0x0aca0, SetRacerNextAnimation, AnimFn)(channel, (signed char)seq);
            else g_result[0] = (BYTE)FN(0x0ac70, SetRacerAnimation, AnimFn)(channel, (signed char)seq);
            Compare();
        }
    }
}

static void TestBikeSync(void)
{
    BYTE *bike, *rider;
    int state, alias, seed;
    g_label = "bike/rider sync and overlapping spans";
    for (seed = 0; seed < 32; ++seed) for (state = 0; state < 4; ++state) for (alias = 0; alias < 6; ++alias) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = seed;
            Reset();
            bike = g_work.overlap + 32;
            rider = alias == 0 ? g_work.riders[0] : bike + (alias == 1 ? 0 : alias == 2 ? 4 : alias == 3 ? -4 : alias == 4 ? 1 : -1);
            *(BYTE **)(bike + 0x2fc) = rider;
            *(DWORD *)(bike + 0x2f4) = state ? (DWORD)(state - 2) : 0;
            if (state && state != 2) *(BYTE **)(bike + 0x2fc) = 0;
            FN(0x067d0, SyncRacerState, BikeFn)(bike);
            Compare();
        }
    }
}

static void TestBikeReset(void)
{
    BYTE *bike, *rider;
    int slot, anim, mode, path, flag;
    g_label = "complete bike reset dependency chain";
    for (slot = 0; slot < 16; ++slot) for (anim = 0; anim < 4; ++anim) for (mode = 0; mode < 4; ++mode) {
        for (path = 0; path < 3; ++path) for (flag = 0; flag < 3; ++flag) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = slot * 373 + anim * 37 + mode * 3 + path;
            Reset();
            bike = g_work.bikes[slot]; rider = g_work.riders[slot];
            ((AnimChannel *)(bike + 0x70))->ppSequences = g_work.sequences;
            ((AnimChannel *)(rider + 0x70))->ppSequences = g_work.sequences;
            if (anim & 1) g_work.sequences[0] = 0;
            if (anim & 2) g_work.frames[2].pFlagList = 0;
            *(DWORD *)(bike + 0x2f4) = flag;
            *(DWORD *)(bike + 0x324) = flag;
            GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 1);
            GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 2);
            *(DWORD *)(bike + 0x1c) = slot * 771 + 17;
            *(BYTE **)(bike + 0x2c) = path == 2 ? 0 : g_work.tile;
            *(BYTE **)(bike + 0x304) = g_work.node;
            *(DWORD *)(bike + 0x308) = 99;
            *(BYTE **)(g_work.tile + 0) = g_work.node;
            *(DWORD *)(g_work.tile + 4) = 100;
            *(BYTE **)(g_work.node + 0x10) = g_work.descriptor;
            *(DWORD *)(g_work.descriptor + 0x2c) = 1234;
            if (path) GLOBAL(int, g_nFinishLinePosition, 0xb6e58) = 0;
            FN(0x04480, ApplyReceivedRemount, BikeFn)(bike);
            Check(*(DWORD *)(bike + 0x2f4) == 0, "Bike state was not reset");
            Check(*(DWORD *)(g_work.stats[slot] + 0x3c) == *(DWORD *)(g_work.stats[slot] + 0x38), "Stats were not restored");
            Compare();
        }
    }
    for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        FN(0x04480, ApplyReceivedRemount, BikeFn)(0);
        Compare();
    }
}

static void SetupOwners(int active, int blocked, int rotation, int pattern)
{
    static const WORD masks[] = {0, 1, 0x5555, 0x8000, 0xffff};
    int i, id;
    for (i = 0; i < 8; ++i) {
        id = (i + rotation) & 7;
        g_work.bikes[i][0x328] = (BYTE)id;
        ARRAY(BYTE, g_abSessionRoster, 0x97300)[i * 32 + 7] = (BYTE)((active >> i) & 1);
        ARRAY(BYTE, g_abClientRaceFinished, 0x972d8)[i] = (BYTE)((blocked >> i) & 1);
        ARRAY(WORD, g_awClientInWorldMasks, 0xc4e20)[i] = masks[(i + pattern) % COUNT(masks)];
        *(int *)(g_work.bikes[i] + 0x324) = (i + pattern) % 3 - 1;
    }
}

static void TestOwnerPackets(void)
{
    int mode, source, racer, fn;
    g_label = "ownership packet fields";
    for (mode = 0; mode < 4; ++mode) for (source = 0; source < 16; ++source) {
        for (racer = 0; racer < 16; ++racer) for (fn = 0; fn < 3; ++fn) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = racer * 71 + source;
            Reset();
            g_work.bikes[0][0x328] = (BYTE)source;
            GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 1);
            GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 2);
            if (!mode) GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = 0;
            if (fn == 0) FN(0x31db0, BuildOwnerAssignPacket, OwnerPacketFn)(source ^ 7, racer);
            else if (fn == 1) FN(0x31ea0, BuildOwnerRequestPacket, OwnerPacketFn)(source ^ 7, racer);
            else FN(0x32a60, BuildRacerReleasePacket, ClientFn)(racer);
            Compare();
        }
    }
}

static void TestOwnerQueries(void)
{
    static const int masks[] = {0, 1, 0x55, 0x80, 0xff};
    int active, blocked, rotation, pattern, bit;
    g_label = "ownership selection and final cop release";
    for (active = 0; active < COUNT(masks); ++active) for (blocked = 0; blocked < COUNT(masks); ++blocked) {
        for (rotation = 0; rotation < 8; ++rotation) for (pattern = 0; pattern < 5; ++pattern) {
            for (bit = 0; bit < 256; ++bit) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = rotation * 127 + bit;
                Reset();
                SetupOwners(masks[active], masks[blocked], rotation, pattern);
                g_result[0] = FN(0x31ef0, FindClientWithRacerBit, FindOwnerFn)((BYTE)bit);
                g_result[5] = (BYTE)FN(0x32210, CheckAllRacersRaceReady, ReadyFn)();
                Compare();
            }
        }
    }
}

static void TestOwnerDirty(void)
{
    static const BYTE kinds[] = {0, 1, 6, 7, 8, 9, 128, 255};
    static const BYTE tags[] = {0, 10, 11, 14, 15, 16, 128, 255};
    static const int masks[] = {0, 1, 0x55, 0x80, 0xff};
    int client, racer, tag, kind, active, blocked, present, serial, i;
    g_label = "extended ownership dirty banks";
    for (client = 0; client < 8; ++client) for (racer = 0; racer < 16; ++racer) {
        for (tag = 0; tag < 256; ++tag) for (kind = 0; kind < COUNT(kinds); ++kind) for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            FN(0x3c5c0, MarkNetworkDirtyExtended, DirtyOwnerFn)(client, (BYTE)tag, kinds[kind], (BYTE)racer);
            Compare();
        }
    }
    g_label = "ownership broadcasts skip ineligible clients";
    for (active = 0; active < COUNT(masks); ++active) for (blocked = 0; blocked < COUNT(masks); ++blocked) {
        for (present = 0; present < COUNT(masks); ++present) for (serial = 0; serial < 2; ++serial) {
            for (tag = 0; tag < COUNT(tags); ++tag) for (kind = 0; kind < COUNT(kinds); ++kind) {
                for (g_side = 0; g_side < 2; ++g_side) {
                    Reset();
                    SetupOwners(masks[active], masks[blocked], 3, present);
                    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)serial;
                    for (i = 1; i < 8; ++i) if (!(masks[present] & (1 << i))) ARRAY(BYTE *, &g_apRacers, 0xc7f70)[i] = 0;
                    FN(0x3c6d0, MarkNetworkDirtyPerRider, BroadcastOwnerFn)(tags[tag], kinds[kind], 15);
                    Compare();
                }
            }
        }
    }
}

static void TestOwnerInput(void)
{
    static const int masks[] = {0, 1, 0x55, 0x80, 0xff};
    BYTE *packet;
    int mode, fn, racer, owner, pattern, active, alias, flag, i;
    g_label = "ownership receive and transfer chains";
    for (mode = 0; mode < 4; ++mode) for (fn = 0; fn < 5; ++fn) for (racer = 0; racer < 16; ++racer) {
        for (owner = -1; owner < 8; ++owner) for (pattern = 0; pattern < 5; ++pattern) {
            for (active = 0; active < COUNT(masks); ++active) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = mode * 171 + racer * 13 + owner;
                Reset();
                SetupOwners(masks[active], masks[(active + 1) % COUNT(masks)], 3, pattern);
                for (i = 0; i < 17; ++i) g_work.bikes[i][0x300] = (BYTE)((i + pattern) & 1);
                ARRAY(signed char, g_abNetworkRacerOwner, 0xc4fb0)[racer] = (signed char)owner;
                GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 1);
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 2);
                packet = g_work.overlap;
                packet[0] = (BYTE)(0xa0 | (pattern & 7));
                packet[5] = (BYTE)racer;
                packet[6] = (BYTE)racer;
                packet[7] = (BYTE)(pattern & 1);
                if (fn == 0) FN(0x31ae0, HandleOwnerRequest, ReceiveOwnerFn)(packet);
                else if (fn == 1) FN(0x31ba0, HandleOwnerAssign, ReceiveOwnerFn)(packet);
                else if (fn == 2) {
                    packet[6] = (BYTE)(pattern & 1);
                    FN(0x31c20, HandleRacerStatusRecord, ReceiveOwnerFn)(packet);
                } else if (fn == 3) FN(0x31e00, ReassignRacerOwner, ClientFn)(racer);
                else FN(0x32a30, SendRacerRelease, ClientFn)(racer);
                Compare();
            }
        }
    }
    g_label = "aliased ownership packets and all-ready path";
    for (fn = 0; fn < 3; ++fn) for (racer = 0; racer < 16; ++racer) for (alias = 0; alias < 4; ++alias) {
        for (flag = 0; flag < 4; ++flag) for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            SetupOwners(0xff, 0, 0, 0);
            GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = 1;
            for (i = 0; i < 8; ++i) ARRAY(WORD, g_awClientInWorldMasks, 0xc4e20)[i] = flag & 2 ? 0xffff : 0;
            ARRAY(signed char, g_abNetworkRacerOwner, 0xc4fb0)[racer] = flag & 1 ? 3 : -1;
            packet = alias == 0 ? g_work.overlap : alias == 1 ? (BYTE *)(ARRAY(RaceStatePacket, g_aNetSentOwnerAssign, 0xc5480) + racer) :
                     alias == 2 ? (BYTE *)(ARRAY(RaceStatePacket, g_aNetRacerStateOut, 0xc5220) + racer) :
                                  (BYTE *)(ARRAY(RaceStatePacket, g_aSendOwnerRequest, 0xc4e30) + racer);
            packet[0] = 0xb0; packet[5] = (BYTE)racer; packet[6] = fn == 2 ? 0 : (BYTE)racer; packet[7] = 1;
            if (fn == 0) FN(0x31ae0, HandleOwnerRequest, ReceiveOwnerFn)(packet);
            else if (fn == 1) FN(0x31ba0, HandleOwnerAssign, ReceiveOwnerFn)(packet);
            else FN(0x31c20, HandleRacerStatusRecord, ReceiveOwnerFn)(packet);
            Compare();
        }
    }
}

static void TestOwnershipSnapshots(void)
{
    BYTE *packet;
    int fn, mode, local, pattern, alias, i, active;
    static const int rosters[] = {0, 1, 0x55, 0x80, 0xff};
    g_label = "tag-15 ownership snapshots";
    for (fn = 0; fn < 3; ++fn) for (mode = 0; mode < 4; ++mode) for (local = 0; local < 8; ++local) {
        for (pattern = 0; pattern < 8; ++pattern) for (alias = 0; alias < 4; ++alias) {
            for (active = 0; active < COUNT(rosters); ++active) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = pattern * 731 + alias * 27 + fn;
                Reset();
                SetupOwners(rosters[active], rosters[(active + 1) % COUNT(rosters)], local, pattern);
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 1);
                GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 2);
                GLOBAL(BYTE, g_bRacerTableReady, 0x6ddd4) = mode ? 1 : 0;
                for (i = 0; i < 16; ++i) {
                    ARRAY(signed char, g_abNetworkRacerOwner, 0xc4fb0)[i] = (signed char)((i + pattern) % 9 - 1);
                    g_work.bikes[i][0x300] = (BYTE)((i + pattern) & 1);
                    if (fn == 2 && (i + pattern) % 3 == 0) ARRAY(BYTE *, &g_apRacers, 0xc7f70)[i] = 0;
                }
                packet = alias == 0 ? g_work.overlap :
                         alias == 1 ? (BYTE *)(ARRAY(RaceStatePacket, g_aNetRacerStateOut, 0xc5220) + pattern) :
                         alias == 2 ? (BYTE *)(ARRAY(RaceStatePacket, g_aNetSentOwnerAssign, 0xc5480) + pattern) :
                                      g_work.bikes[0] + 0x322;
                for (i = 0; i < 16; ++i) {
                    packet[6 + i] = pattern < 4 ? (BYTE)((i + pattern) % 9 - 1) : (BYTE)(pattern * 33 + i);
                }
                // An aliased snapshot may change the local id; keep it within the eight-client contract.
                g_work.bikes[0][0x328] = (BYTE)local;
                if (fn == 0) FN(0x32640, ApplyRacerOwnerSnapshot, ReceiveOwnerFn)(packet);
                else if (fn == 1) FN(0x32780, ApplyInWorldMaskSnapshot, ReceiveOwnerFn)(packet);
                else FN(0x32880, SetChallengeState, ReceiveOwnerFn)(packet);
                Compare();
            }
        }
    }
    g_label = "snapshot early-return gates";
    for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        GLOBAL(BYTE, g_bRacerTableReady, 0x6ddd4) = 0;
        GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = 0;
        FN(0x32640, ApplyRacerOwnerSnapshot, ReceiveOwnerFn)(0);
        FN(0x32780, ApplyInWorldMaskSnapshot, ReceiveOwnerFn)(0);
        FN(0x32880, SetChallengeState, ReceiveOwnerFn)(0);
        GLOBAL(BYTE, g_bRacerTableReady, 0x6ddd4) = 1;
        FN(0x32640, ApplyRacerOwnerSnapshot, ReceiveOwnerFn)(0);
        Compare();
    }
}

static BYTE *SetupImpact(int slot, int mode, int kind, int cop, int owner)
{
    int i;
    BYTE *bike = g_work.bikes[slot], *rider = g_work.riders[slot];
    GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 1);
    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 2);
    GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = cop == 0 ? 0 : cop == 1 ? bike : g_work.bikes[16];
    if (cop == 3) *(BYTE **)(g_work.bikes[16] + 0x2fc) = rider;
    for (i = 0; i < 8; ++i) {
        ARRAY(BYTE, g_abSessionRoster, 0x97300)[i * 32 + 7] = (BYTE)(i & 1);
        ARRAY(BYTE, g_abClientRaceFinished, 0x972d8)[i] = 0;
        *(int *)(g_work.bikes[i] + 0x324) = -1;
    }
    *(int *)(bike + 0x324) = kind;
    ARRAY(signed char, g_abNetworkRacerOwner, 0xc4fb0)[slot] = (signed char)owner;
    ((AnimChannel *)(bike + 0x70))->ppSequences = g_work.sequences;
    ((AnimChannel *)(rider + 0x70))->ppSequences = g_work.sequences;
    *(int *)(bike + 0x2f4) = 0;
    *(int *)(bike + 0x2f0) = 30000;
    *(int *)(bike + 0x2d8) = 73;
    *(int *)(bike + 0x29c) = 600;
    *(int *)(g_work.stats[slot] + 0x34) = 60000;
    *(int *)(g_work.stats[slot] + 0x38) = 50000;
    *(int *)(g_work.stats[slot] + 0x3c) = 40000;
    *(BYTE **)(bike + 0x2c) = g_work.tile;
    *(BYTE **)(bike + 0x304) = g_work.node;
    *(int *)(bike + 0x308) = 99;
    *(BYTE **)(g_work.tile + 0) = g_work.node;
    *(int *)(g_work.tile + 4) = 100;
    *(BYTE **)(g_work.node + 0x10) = g_work.descriptor;
    *(int *)(g_work.descriptor + 0x2c) = 1234;
    return bike;
}

static void TestDamagePackets(void)
{
    int mode, reason, vectors, alias, slot;
    BYTE *bike, *packet;
    const int *first, *second;
    g_label = "damage and ejection packets";
    for (mode = 0; mode < 4; ++mode) for (reason = 0; reason < 256; ++reason) {
        for (vectors = 0; vectors < 4; ++vectors) for (alias = 0; alias < 4; ++alias) {
            for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = mode * 10000 + reason * 31 + vectors * 7 + alias;
                Reset();
                slot = reason & 15;
                bike = SetupImpact(slot, mode, 0, 0, 0);
                packet = ARRAY(BYTE, g_abNetSendEjection, 0xc2610) + slot * 48;
                first = alias == 0 ? g_work.impulses[0] : alias == 1 ? (int *)(bike + 0xec) : (int *)(packet + 6 + alias - 2);
                second = alias == 0 ? g_work.impulses[1] : alias == 1 ? first : (int *)(packet + 2 + alias);
                if (!(vectors & 1)) first = 0;
                if (!(vectors & 2)) second = 0;
                FN(0x3cc80, SendRiderEjection, EjectFn)(bike, first, second, reason | (alias << 16));
                FN(0x3c9f0, SendRacerDamage, BikeFn)(reason & 1 ? g_work.riders[slot] : bike);
                Compare();
            }
        }
    }
}

static void TestDamage(void)
{
    static const int damages[] = {INT_MIN, INT_MAX, -65537, -1, 0, 1, 255, 256, 40000};
    static const int kinds[] = {-1, 0, 1, 2};
    static const int owners[] = {-128, -1, 0, 1, 15};
    int mode, kind, cop, owner, value, fn;
    BYTE *bike;
    g_label = "damage ownership and signed arithmetic";
    for (mode = 0; mode < 4; ++mode) for (kind = 0; kind < COUNT(kinds); ++kind) {
        for (cop = 0; cop < 4; ++cop) for (owner = 0; owner < COUNT(owners); ++owner) {
            for (value = 0; value < COUNT(damages); ++value) for (fn = 0; fn < 2; ++fn) {
                for (g_side = 0; g_side < 2; ++g_side) {
                    g_seed = mode * 10000 + kind * 1000 + cop * 100 + owner * 10 + value;
                    Reset();
                    bike = SetupImpact(3, mode, kinds[kind], cop, owners[owner]);
                    *(int *)(bike + 0x2f0) = damages[8 - value];
                    *(int *)(g_work.stats[3] + 0x34) = damages[(value + 2) % COUNT(damages)];
                    *(int *)(g_work.stats[3] + 0x38) = damages[(value + 4) % COUNT(damages)];
                    *(int *)(g_work.stats[3] + 0x3c) = damages[8 - value];
                    if (fn) g_result[0] = FN(0x051e0, ApplyBikeHealthDamage, DamageFn)(bike, damages[value]);
                    else g_result[0] = FN(0x050c0, ApplyRiderHealthDamage, DamageFn)(bike, damages[value]);
                    Compare();
                }
            }
        }
    }
}

static void TestEjectionAndImpact(void)
{
    static const int kinds[] = {-1, 0, 1, 2};
    static const int owners[] = {-1, 0, 3};
    static const int damages[] = {INT_MIN, INT_MAX, -513, -1, 0, 1, 511, 30000};
    int scenario, fn, repeat, step;
    BYTE *bike, *rider;
    const int *first, *second;
    g_label = "complete ejection and impact chains";
    for (scenario = 0; scenario < 16000; ++scenario) for (fn = 0; fn < 2; ++fn) {
        for (repeat = 1; repeat <= 2; ++repeat) for (g_side = 0; g_side < 2; ++g_side) {
            int reason = scenario % 9 - 1;
            int slot = scenario & 15;
            g_seed = scenario;
            Reset();
            bike = SetupImpact(slot, (scenario / 3) % 4, kinds[(scenario / 7) % 4],
                               (scenario / 11) % 4, owners[(scenario / 13) % 3]);
            rider = g_work.riders[slot];
            *(int *)(bike + 0x2f4) = scenario % 5 == 0 ? -1 : 0;
            *(int *)(bike + 0x2f0) = damages[(scenario / 2) % COUNT(damages)];
            *(int *)(g_work.stats[slot] + 0x3c) = damages[(scenario / 5) % COUNT(damages)];
            *(int *)(bike + 0x188) = damages[(scenario / 17) % COUNT(damages)];
            *(int *)(bike + 0x29c) = damages[(scenario / 19) % COUNT(damages)];
            if (scenario & 1) g_work.sequences[29] = 0;
            if (scenario & 2) g_work.frames[33].pFlagList = 0;
            if (scenario & 4) g_work.sequences[35] = 0;
            first = scenario & 8 ? g_work.impulses[0] : 0;
            second = scenario & 16 ? g_work.impulses[1] : 0;
            if (scenario & 32) first = (int *)(rider + 0xec);
            if (scenario & 64) second = (int *)(bike + 0xec);
            if (scenario & 128) second = first;
            for (step = 0; step < repeat; ++step) {
                if (fn) g_result[0] = (BYTE)FN(0x052c0, ApplyBikeImpact, ImpactFn)(bike,
                    damages[scenario % COUNT(damages)], damages[(scenario + 3) % COUNT(damages)], reason);
                else FN(0x03d60, ThrowRiderFromBike, EjectFn)(bike, first, second, reason);
            }
            if (g_side && *(int *)(bike + 0x2f4) == 1) ++g_ejectedPrefixes;
            Compare();
        }
    }
}

static void TestOutcomes(void)
{
    static const int states[] = {INT_MIN, -1, 0, 2, 4, 5, 0x7f, INT_MAX};
    static const int delays[] = {INT_MIN, -1, 0, 1, 180, INT_MAX};
    static const int lengths[] = {0, 1, 3, 4, 15, 255};
    int mode, state, delay, gate, place;
    g_label = "race outcome latching";
    for (mode = 0; mode < 4; ++mode) for (state = 0; state < COUNT(states); ++state) {
        for (delay = 0; delay < COUNT(delays); ++delay) for (gate = 0; gate < 4; ++gate) {
            for (place = 0; place < 8; ++place) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = mode * 1000 + state * 100 + delay * 10 + gate;
                Reset();
                GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 1);
                GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 2);
                GLOBAL(int, g_nRaceEndDelay, 0x753c4) = gate & 1 ? -1 : 0;
                GLOBAL(BYTE, g_bRaceOver, 0x753b4) = (BYTE)(gate & 2);
                GLOBAL(BYTE, g_bPlayerFinishOrder, 0xc5d78) = (BYTE)(place - 2);
                memset(g_work.message, 'A', sizeof(g_work.message));
                g_work.message[lengths[delay]] = 0;
                FN(0x16010, EndRaceWithOutcome, OutcomeFn)(states[state], delays[delay]);
                FN(0x16010, EndRaceWithOutcome, OutcomeFn)(states[7 - state], delays[5 - delay]);
                Compare();
            }
        }
    }
}

static void TestVerticalAcceleration(void)
{
    static const int steps[] = {0, 1, 2, 16, -1, INT_MIN, INT_MAX};
    static const int values[] = {INT_MIN, INT_MAX, -32769, -8193, -1, 0, 1, 8193, 32769};
    static const int kinds[] = {4, 8, 0x10, 0x20};
    int scenario;
    BYTE *bike, *entity;
    g_label = "vertical contact bounce and impact";
    for (scenario = 0; scenario < 30000; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        int kind = kinds[scenario % 4];
        g_seed = scenario;
        Reset();
        bike = SetupImpact(scenario & 15, (scenario / 3) % 4, (scenario / 7) % 3,
                           (scenario / 11) % 4, scenario & 1 ? 0 : -1);
        entity = kind == 8 ? g_work.riders[scenario & 15] : bike;
        *(int *)(entity + 0xc4) = kind;
        *(BYTE **)(entity + 0x140) = g_work.tile;
        *(BYTE **)(entity + 0x13c) = g_work.previousTile;
        *(BYTE **)(entity + 0x2c) = g_work.tile;
        *(int *)(entity + 0x18) = steps[(scenario / 5) % COUNT(steps)];
        *(int *)(entity + 0x28) = ((scenario % 5) - 2) * 220 * 256;
        *(int *)(g_work.tile + 0xe0) = -100;
        *(int *)(g_work.tile + 0xe4) = 100;
        *(int *)(g_work.tile + 0xe8) = -200;
        *(int *)(g_work.tile + 0xec) = 200;
        *(int *)(g_work.tile + 0xf0) = -300;
        *(int *)(g_work.tile + 0xf8) = 300;
        *(int *)(g_work.tile + 0x100) = -400;
        *(int *)(g_work.tile + 0x108) = 400;
        *(int *)(g_work.tile + 0x110) = -500;
        *(int *)(g_work.tile + 0x118) = 500;
        *(int *)(g_work.tile + 0x140) = -64;
        *(int *)(g_work.tile + 0x144) = 64;
        *(int *)(g_work.tile + 0xf4) = -96;
        *(int *)(g_work.tile + 0xfc) = 96;
        *(int *)(g_work.tile + 0x104) = -128;
        *(int *)(g_work.tile + 0x10c) = 128;
        *(int *)(g_work.tile + 0x114) = -256;
        *(int *)(g_work.tile + 0x11c) = 256;
        *(int *)(g_work.tile + 0x14c) = -150;
        *(int *)(g_work.tile + 0x150) = -250;
        *(int *)(g_work.tile + 0x154) = -25;
        *(int *)(g_work.tile + 0x158) = 150;
        *(int *)(g_work.tile + 0x15c) = 250;
        *(int *)(g_work.tile + 0x160) = 25;
        *(BYTE **)(g_work.tile + 0xc) = g_work.tile;
        g_work.tile[0x3c] = (BYTE)((scenario / 17) % 5);
        *(int *)(entity + 0x38) = values[(scenario / 19) % COUNT(values)];
        *(int *)(entity + 0x12c) = values[(scenario / 23) % COUNT(values)];
        *(int *)(entity + 0x20) = values[(scenario / 29) % COUNT(values)];
        *(int *)(entity + 0x34) = values[(scenario / 31) % COUNT(values)];
        *(int *)(entity + 0xf4) = values[(scenario / 37) % COUNT(values)];
        *(int *)(entity + 0x11c) = values[(scenario / 41) % COUNT(values)];
        *(int *)(entity + 0x16c) = values[(scenario / 43) % COUNT(values)];
        *(int *)(entity + 0x168) = values[(scenario / 47) % COUNT(values)];
        if (scenario % 8 <= 1) {
            *(int *)(entity + 0x28) = 0;
            *(int *)(entity + 0x18) = 1;
            *(int *)(entity + 0x38) = 0;
            *(int *)(entity + 0x12c) = 0;
            *(int *)(entity + 0x20) = 0x4600 + (scenario % 3) - 1;
            *(int *)(entity + 0x34) = 0;
            *(int *)(entity + 0x16c) = 100;
            *(int *)(entity + 0xf4) = 0;
        }
        __try {
            FN(0x3a190, UpdateRacerVerticalMotion, BikeFn)(entity);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_result[6] = GetExceptionCode();
            Check(g_result[6] == EXCEPTION_INT_DIVIDE_BY_ZERO || g_result[6] == EXCEPTION_INT_OVERFLOW,
                  "Unexpected vertical-acceleration fault");
        }
        if (g_side) {
            if (g_result[6]) ++g_verticalFaults;
            if (*(int *)(bike + 0x2f4) == 1) ++g_verticalEjections;
            if (GLOBAL(int, g_nRaceEndDelay, 0x753c4)) ++g_verticalOutcomes;
        }
        Compare();
    }
}

static BYTE *SetupBounds(int scenario, int kind)
{
    int i;
    BYTE *bike = SetupImpact(scenario & 15, (scenario / 3) % 4, (scenario / 7) % 3,
                            (scenario / 11) % 3, scenario & 1 ? 0 : -1);
    BYTE *entity = kind == 8 ? g_work.riders[scenario & 15] : bike;
    BYTE *tiles[10];
    tiles[0] = g_work.tile;
    tiles[1] = g_work.previousTile;
    for (i = 0; i < 8; ++i) tiles[i + 2] = g_work.links[i];
    for (i = 0; i < 10; ++i) {
        BYTE *tile = tiles[i];
        memset(tile, 0, 0x164);
        *(BYTE **)(tile + 0) = g_work.node;
        *(int *)(tile + 4) = 100 + i;
        *(BYTE **)(tile + 8) = tiles[(i + 1) % 10];
        *(BYTE **)(tile + 12) = tiles[(i + (scenario & 1 ? 2 : 1)) % 10];
        *(BYTE **)(tile + 0x18) = tiles[(i + 9) % 10];
        *(BYTE **)(tile + 0x1c) = tiles[(i + 9) % 10];
        *(int *)(tile + 0xe0) = -100;
        *(int *)(tile + 0xe4) = 100;
        *(int *)(tile + 0xe8) = -200 + i * 3;
        *(int *)(tile + 0xec) = 200 - i * 3;
        *(int *)(tile + 0xf0) = -300;
        *(int *)(tile + 0xf8) = 300;
        *(int *)(tile + 0x100) = -400;
        *(int *)(tile + 0x108) = 400;
        *(int *)(tile + 0x110) = -500;
        *(int *)(tile + 0x118) = 500;
        *(int *)(tile + 0x140) = -64;
        *(int *)(tile + 0x144) = 64;
        *(int *)(tile + 0xf4) = -96;
        *(int *)(tile + 0xfc) = 96;
        *(int *)(tile + 0x104) = -128;
        *(int *)(tile + 0x10c) = 128;
        *(int *)(tile + 0x114) = -256;
        *(int *)(tile + 0x11c) = 256;
        *(int *)(tile + 0x14c) = -150;
        *(int *)(tile + 0x150) = -250;
        *(int *)(tile + 0x154) = scenario & 2 ? 25 : -25;
        *(int *)(tile + 0x158) = 150;
        *(int *)(tile + 0x15c) = 250;
        *(int *)(tile + 0x160) = scenario & 4 ? 25 : -25;
        *(int *)(tile + 0xb4) = (scenario % 7 - 3) * 256;
        *(int *)(tile + 0xb8) = scenario % 17 - 8;
        *(int *)(tile + 0xbc) = scenario % 11 - 5;
        tile[0x3c] = (BYTE)(scenario % 6);
        tile[0x38] = (BYTE)(scenario & 8 ? 5 : 0);
        tile[0x3a] = (BYTE)(scenario / 17);
        tile[0x3b] = (BYTE)(scenario / 7);
    }
    g_work.tile[0x37] = (BYTE)(scenario % 23 == 0 ? 0x38 : 0);
    g_work.previousTile[0x37] = (BYTE)(scenario / 13);
    g_work.tile[0x148] = (BYTE)(scenario & 16 ? 0xff : 0);
    g_work.tile[0x149] = (BYTE)(scenario & 32 ? 0xff : 0);
    g_work.previousTile[0x148] = (BYTE)(scenario & 64 ? 0xff : 0);
    g_work.previousTile[0x149] = (BYTE)(scenario & 128 ? 0xff : 0);
    for (i = 0; i < 2; ++i) {
        BYTE *actor = i ? g_work.riders[scenario & 15] : bike;
        memset(actor + 0x1c, 0, 0x50);
        memset(actor + 0xec, 0, 0x58);
        *(BYTE **)(actor + 0x2c) = g_work.tile;
        *(BYTE **)(actor + 0x140) = g_work.tile;
        *(BYTE **)(actor + 0x40) = g_work.previousTile;
        *(BYTE **)(actor + 0x13c) = g_work.previousTile;
        *(int *)(actor + 0xc4) = i ? 8 : 4;
    }
    *(int *)(entity + 0xc4) = kind;
    *(BYTE **)(entity + 0x2c) = g_work.tile;
    *(BYTE **)(entity + 0x140) = g_work.tile;
    *(BYTE **)(entity + 0x40) = g_work.previousTile;
    *(BYTE **)(entity + 0x13c) = g_work.previousTile;
    *(int *)(entity + 0x1c) = 512 + (scenario & 255);
    *(int *)(entity + 0x30) = *(int *)(entity + 0x1c) + scenario % 1025 - 512;
    *(int *)(entity + 0x28) = ((scenario % 601) - 300) * 256 + scenario % 3 - 1;
    *(int *)(entity + 0x3c) = -*(int *)(entity + 0x28);
    *(int *)(entity + 0x174) = (scenario % 97 + 1) * 256 + scenario % 3 - 1;
    *(int *)(entity + 0x17c) = scenario % 5000;
    *(int *)(entity + 0x20) = scenario % 2000;
    *(int *)(entity + 0x160) = scenario % 3;
    *(int *)(entity + 0xec) = scenario % 10001 - 5000;
    *(int *)(entity + 0xf0) = (scenario * 43) % 18001 - 9000;
    *(int *)(entity + 0x288) = scenario % 3 - 1;
    *(int *)(bike + 0x2f4) = scenario % 4 == 0;
    return entity;
}

static void TestBounds(void)
{
    static const int kinds[] = {4, 8, 0x10, 0x20};
    static const int values[] = {INT_MIN, INT_MAX, -2501, -2500, -2499, -1, 0, 1, 2499, 2500, 2501};
    int scenario, step, repeat;
    BYTE *entity, *bike;
    g_label = "track boundary and rail contact";
    for (scenario = 0; scenario < 48000; ++scenario) for (repeat = 1; repeat <= 2; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            int lane, position;
            g_seed = scenario;
            Reset();
            entity = SetupBounds(scenario, kinds[(scenario / 5) % 4]);
            bike = g_work.bikes[scenario & 15];
            *(int *)(entity + 0xec) = values[(scenario / 19) % COUNT(values)];
            *(int *)(entity + 0xf0) = values[(scenario / 23) % COUNT(values)];
            if (scenario % 31 == 0) *(int *)(entity + 0x174) = values[(scenario / 31) % COUNT(values)];
            if (scenario % 37 == 0) *(int *)(entity + 0x28) = values[(scenario / 37) % COUNT(values)];
            lane = *(int *)(entity + 0x28);
            position = *(int *)(entity + 0x1c);
            for (step = 0; step < repeat; ++step) FN(0x3a610, ClampRacerToTrackBounds, BikeFn)(entity);
            if (g_side) {
                if (lane != *(int *)(entity + 0x28)) ++g_boundaryHits[scenario % 6];
                if (position != *(int *)(entity + 0x1c)) ++g_boundaryRewinds;
                if (*(int *)(bike + 0x2f4) == 1 && scenario % 4 != 0) ++g_boundaryEjections;
            }
            Compare();
        }
    }
}

static int PhysicsException(EXCEPTION_POINTERS *info)
{
    DWORD code = info->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_INT_OVERFLOW) {
        fprintf(stderr, "Physics exception %08lx at %p (retail RVA %08lx), accessed %08lx\n",
                code, info->ExceptionRecord->ExceptionAddress,
                (DWORD)info->ExceptionRecord->ExceptionAddress - (DWORD)g_image,
                info->ExceptionRecord->ExceptionInformation[1]);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

static void TestPhysicsSim(void)
{
    static const int kinds[] = {4, 8, 0x10, 0x20};
    static const int steps[] = {1, 2, 16, 0, -1};
    int scenario, repeat, step, fn;
    BYTE *entity, *remote;
    g_label = "full speed movement boundary acceleration prefixes";
    for (scenario = 0; scenario < 12000; ++scenario) for (repeat = 1; repeat <= 3; ++repeat) {
        for (fn = 0; fn < 2; ++fn) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            entity = SetupBounds(scenario, kinds[(scenario / 5) % 4]);
            *(int *)(entity + 0x1c8) = *(int *)(entity + 0x1c) + scenario % 2049 - 1024;
            remote = g_work.overlap;
            *(BYTE **)(entity + 0x1d8) = remote;
            *(int *)(remote + 0x1dc) = *(int *)(entity + 0x1c) + scenario % 513 - 256;
            *(int *)(remote + 0x1d8) = *(int *)(entity + 0x28);
            *(int *)(remote + 0x1ec) = *(int *)(entity + 0x20);
            *(int *)(entity + 0x18) = steps[(scenario / 11) % COUNT(steps)];
            *(int *)(entity + 0x118) = scenario % 65 - 32;
            *(int *)(entity + 0x114) = scenario % 201 - 100;
            *(int *)(entity + 0x150) = scenario % 17;
            *(int *)(entity + 0x154) = scenario % 33;
            entity[0x19c] = (BYTE)(scenario & 1);
            *(int *)(entity + 0x184) = scenario % 513 - 256;
            *(int *)(entity + 0x188) = scenario % 257 - 128;
            *(int *)(entity + 0x18c) = scenario % 129 - 64;
            *(int *)(entity + 0x128) = (scenario % 9 - 4) * 0x10000;
            *(int *)(entity + 0xf4) = scenario % 201 - 100;
            *(int *)(entity + 0x11c) = scenario % 101 - 50;
            *(int *)(entity + 0x16c) = scenario % 129;
            *(int *)(entity + 0x168) = -(scenario % 257);
            *(int *)(entity + 0x170) = scenario % 300;
            *(int *)(entity + 0x1b4) = 74;
            *(int *)(entity + 0x1b8) = 32;
            for (step = 0; step < repeat; ++step) {
                __try {
                    if (fn) FN(0x40990, MoveHazardActor, BikeFn)(entity);
                    else FN(0x3adc0, UpdatePassiveEntityMotion, BikeFn)(entity);
                } __except (PhysicsException(GetExceptionInformation())) {
                    g_result[6] = GetExceptionCode();
                    Check(g_result[6] == EXCEPTION_INT_DIVIDE_BY_ZERO || g_result[6] == EXCEPTION_INT_OVERFLOW,
                          "Unexpected full-physics fault");
                    break;
                }
            }
            if (g_side && !g_result[6]) ++g_simKinds[(scenario / 5) % 4];
            Compare();
        }
    }
}

static void TestKnockback(void)
{
    typedef void (__fastcall *KnockbackFn)(BYTE *, BYTE *);
    static const int values[] = {INT_MIN, INT_MIN + 1, -65537, -513, -256, -1, 0, 1, 255, 256,
                                511, 1024, 16000, 32767, 60000, INT_MAX};
    static const int kinds[] = {-1, 0, 1, 2};
    int scenario, repeat, step, attackerSlot, faults = 0, ejections = 0, logged = 0;
    BYTE *attacker, *victim, *stats;
    int before;

    g_label = "weapon-scaled knockback through real damage, ejection, events and packet chains";
    Equal(g_image + 0x65a00, g_anAttackDamageScale, sizeof(g_anAttackDamageScale), 0x00465a00);
    for (scenario = 0; scenario < 4096; ++scenario) for (repeat = 1; repeat <= 2; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            victim = SetupImpact(3, (scenario / 5) % 4, kinds[(scenario / 7) % 4],
                                 (scenario / 11) % 4, (scenario / 13) % 4 - 1);
            attackerSlot = scenario & 0x20 ? 3 : 0;
            attacker = g_work.bikes[attackerSlot];
            stats = g_work.stats[attackerSlot];
            *(int *)(g_work.riders[attackerSlot] + 0x1d4) = scenario % 4;
            *(int *)(stats + 0x30) = values[(scenario / 3) % COUNT(values)];
            *(int *)(stats + 0x34) = values[(scenario / 17) % COUNT(values)];
            *(int *)(stats + 0x38) = values[(scenario / 19) % COUNT(values)];
            *(int *)(victim + 0x2f0) = values[(scenario / 23) % COUNT(values)];
            *(int *)(g_work.stats[3] + 0x3c) = values[(scenario / 29) % COUNT(values)];
            *(int *)(victim + 0x188) = scenario % 7 - 3;
            GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = scenario % 3 == 0 ? attacker :
                scenario % 3 == 1 ? victim : g_work.bikes[2];
            GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = 0xfffffff0UL + scenario % 16;
            before = GLOBAL(int, g_dwAudioQueueCount, 0x6d984);
            for (step = 0; step < repeat; ++step) {
                __try {
                    FN(0x9ad0, ApplyAttackHitDamage, KnockbackFn)(attacker, victim);
                } __except (EXCEPTION_EXECUTE_HANDLER) {
                    g_result[0] = GetExceptionCode();
                    break;
                }
            }
            Check(!g_result[0] || g_result[0] == EXCEPTION_INT_DIVIDE_BY_ZERO || g_result[0] == EXCEPTION_INT_OVERFLOW,
                  "Knockback fixture produced a non-arithmetic fault");
            if (g_side) {
                if (g_result[0]) ++faults;
                if (*(int *)(victim + 0x2f4) == 1) ++ejections;
                if (GLOBAL(int, g_dwAudioQueueCount, 0x6d984) != before) ++logged;
            }
            Compare();
        }
    }
    printf("Knockback: %d matched arithmetic faults, %d ejected prefixes, %d event-producing prefixes\n",
           faults, ejections, logged);
    Check(faults && ejections && logged, "Knockback coverage missed a required outcome");
}

static void __fastcall RecordCombatHazard(BYTE *pHazard)
{
    Check(pHazard == g_work.riders[5], "Wrong hazard callback argument");
    Check(*(BYTE **)(pHazard + 0x1a0) == g_work.bikes[2], "Collider not published before callback");
    ++g_result[5];
    *(DWORD *)(pHazard + 0x1e8) = 2;
}

static void TestCombatInteraction(void)
{
    typedef void (__fastcall *CombatFn)(BYTE *);
    static const int deltas[] = {0, 1, 63, 64, -1, -63, -64, 480};
    static const int gaps[] = {1, -1, 0x4fff, 0x5000, 0x6fff, 0x7000, 0x7fff, 0x8000};
    static const DWORD ages[] = {0, 1, 2, 0xffffffff};
    int scenario, repeat, step, mode, type, attackWeapon, victimWeapon, i, j, count;
    int stolen = 0, hazards = 0, ejected = 0, events = 0, unchanged = 0;
    BYTE *bike, *victim, *rider, *other, *node;
    AnimChannel *channel, *victimChannel;
    DWORD beforeWeapon, beforeRoll;

    g_label = "complete combat selection, theft, hit cooldown, shove and hazard callback";
    for (scenario = 0; scenario < 8192; ++scenario) for (repeat = 1; repeat <= 3; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            mode = (scenario / 13) % 4;
            bike = SetupImpact(2, mode, 0, 0, 0);
            victim = SetupImpact(3, mode, 0, 0, 0);
            rider = g_work.riders[2];
            other = g_work.riders[3];
            type = scenario % 4;
            attackWeapon = (scenario / 4) % 4;
            victimWeapon = (scenario / 16) % 4;
            GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = scenario % 3 == 0 ? bike : scenario % 3 == 1 ? victim : g_work.bikes[0];
            GLOBAL(DWORD, g_dwGameMode, 0x753b0) = scenario & 0x400 ? 1 : 3;
            GLOBAL(int, g_dwFixedRandomSeed, 0x9bce8) = (scenario / 7) % 8;
            GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = scenario & 0x200 ? 0xfffffff8 : 500;
            ARRAY(BYTE, g_abLocalPlayer, 0xb8a10)[2] = (BYTE)((scenario / 19) % 5);
            srand(scenario + 37);
            for (i = 0; i < 3; ++i) {
                for (j = 0; j < 0x210; j += 4) *(int *)(g_work.combatSpecs[i] + j) = (scenario * 17 + i * 13 + j) % 511;
                g_work.combatSpecs[i][0x165] = (BYTE)i;
            }
            *(BYTE **)(rider + 0x1d8) = g_work.combatSpecs[0];
            *(BYTE **)(other + 0x1d8) = g_work.combatSpecs[1];
            *(BYTE **)(g_work.combatSpecs[0] + 0x168) = 0;
            *(int *)(rider + 0x1c8) = *(int *)(rider + 0x1d4) = attackWeapon;
            *(int *)(other + 0x1c8) = *(int *)(other + 0x1d4) = victimWeapon;
            *(DWORD *)(other + 0x1cc) = GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) - ages[(scenario / 3) % 4];
            *(DWORD *)(other + 0x1d0) = GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) - ages[(scenario / 5) % 4];
            *(int *)(bike + 0x28) = *(int *)(rider + 0x28) = 0;
            *(int *)(bike + 0x1c) = *(int *)(rider + 0x1c) = 0x4000;
            *(int *)(bike + 0x20) = 0;
            *(int *)(other + 0x20) = scenario & 0x100 ? 0x3000 : 0;
            *(int *)(other + 0x28) = gaps[(scenario / 23) % COUNT(gaps)];
            *(int *)(other + 0x1c) = 0x4000 + deltas[(scenario / 29) % COUNT(deltas)];
            *(int *)(victim + 0x288) = scenario % 7 * 500 - 1500;
            *(int *)(bike + 0x288) = scenario % 9 * 400 - 1800;
            *(int *)(bike + 0x29c) = *(int *)(victim + 0x29c) = 9000;
            *(int *)(g_work.stats[2] + 0x30) = 400;
            *(int *)(g_work.stats[2] + 0x34) = 60000;
            *(int *)(g_work.stats[2] + 0x38) = 40000;
            *(int *)(victim + 0x2f0) = scenario & 0x800 ? 1 : 30000;
            *(int *)(g_work.stats[3] + 0x3c) = scenario & 0x800 ? 1 : 40000;
            g_work.tile[0x36] = 3;
            for (i = 4; i <= 6; ++i) {
                node = g_work.riders[i];
                *(BYTE **)node = i == 6 ? 0 : i == 4 ? rider : g_work.riders[6];
                *(BYTE **)(node + 4) = i == 4 ? 0 : rider;
                *(BYTE **)(node + 0x2c) = g_work.tile;
                *(int *)(node + 0x1c) = i == 4 ? 0x3e00 : 0x4001;
                *(int *)(node + 0x28) = 1;
                *(int *)(node + 0x20) = 0;
                *(DWORD *)(node + 0xc4) = i == 5 && type == 1 ? 0x20 : 0;
            }
            *(BYTE **)rider = type == 0 ? other : g_work.riders[5];
            *(BYTE **)(rider + 4) = g_work.riders[4];
            *(BYTE **)(rider + 0x2c) = g_work.tile;
            *(BYTE **)other = g_work.riders[6];
            *(BYTE **)(other + 4) = rider;
            *(BYTE **)(other + 0x2c) = g_work.tile;
            *(DWORD *)(other + 0xc4) = 8;
            *(void **)(g_work.riders[5] + 0x1a4) = scenario & 0x80 ? (void *)RecordCombatHazard : 0;
            g_work.combatCel[1] = type == 3 ? 0 : 0x600000;
            for (i = 0; i < 50; ++i) g_work.frames[i].pFlagList = g_work.combatCel;
            channel = (AnimChannel *)(rider + 0x70);
            victimChannel = (AnimChannel *)(other + 0x70);
            channel->pFrame = &g_work.frames[0];
            channel->bSeq = (BYTE)g_anRiderAnimMap[(scenario & 0x40 ? ATTACK_LEFT_PRIMARY : ATTACK_RIGHT_PRIMARY) + attackWeapon];
            if (scenario & 0x800) channel->bSeq = (BYTE)g_anRiderAnimMap[ATTACK_RIGHT_BACKHAND + attackWeapon];
            channel->bFrame = (signed char)(scenario % 3);
            victimChannel->bSeq = (BYTE)g_anRiderAnimMap[(scenario & 0x20 ? ATTACK_LEFT_PRIMARY : ATTACK_RIGHT_PRIMARY) + victimWeapon];
            victimChannel->bFrame = (signed char)((scenario / 31) % 4 - 1);
            if (scenario % 53 == 0) victimChannel->bSeq = 9;
            if (scenario % 47 == 0) g_work.sequences[2] = 0;
            count = GLOBAL(int, g_dwAudioQueueCount, 0x6d984);
            beforeWeapon = *(DWORD *)(rider + 0x1d4);
            beforeRoll = *(DWORD *)(victim + 0x288);
            for (step = 0; step < repeat; ++step) {
                FN(0x96f0, ProcessCombatInteraction, CombatFn)(bike);
                GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) += 3;
            }
            g_result[6] = rand();
            if (g_side) {
                if (*(DWORD *)(rider + 0x1d4) != beforeWeapon) ++stolen;
                if (g_result[5]) ++hazards;
                if (*(int *)(victim + 0x2f4) == 1) ++ejected;
                if (GLOBAL(int, g_dwAudioQueueCount, 0x6d984) != count) ++events;
                if (*(DWORD *)(victim + 0x288) == beforeRoll) ++unchanged;
            }
            Compare();
        }
    }
    printf("Combat interaction: %d thefts, %d hazard callbacks, %d ejections, %d event prefixes, %d unchanged rolls\n",
           stolen, hazards, ejected, events, unchanged);
    Check(stolen && hazards && ejected && events && unchanged, "Combat interaction coverage missed a branch");
}

static void TestNetworkPrediction(void)
{
    typedef int *(__fastcall *PredictFn)(signed char, int);
    int scenario, i, slot, *result, missing = 0, predicted = 0;
    NetworkInputSample *history;
    BYTE *bike;

    g_label = "sample selection and fixed-point network prediction";
    for (scenario = 0; scenario < 16384; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        slot = scenario & 15;
        bike = g_work.bikes[slot];
        history = ARRAY(NetworkInputSample, g_NetworkTables.abInputHistory[slot], 0x98198 + slot * 0xa8);
        for (i = 0; i < 3; ++i) history[i].bFlags = (BYTE)((scenario >> (i * 3 + 4)) & 7);
        if (scenario & 1) {
            *(int *)(bike + 0x260) = 0x30000;
            *(int *)(bike + 0x27c) = -0x40000;
            *(int *)(bike + 0x29c) = 0x000c5555;
            for (i = 0; i < 12; ++i) history[2].anValues[i] = (int)(Next() % 40001) - 20000;
        }
        result = FN(0x3e610, PredictRemoteRacerState, PredictFn)((signed char)slot,
            scenario & 2 ? (int)(history[2].dwFrame + scenario % 51 - 25) : (int)Next());
        g_result[0] = result ? (BYTE *)result - ARRAY(BYTE, g_anPredictedRacerState, 0x98db8) : 0xffffffff;
        if (g_side) { if (result) ++predicted; else ++missing; }
        Compare();
    }
    Check(missing && predicted, "Prediction coverage missed sample selection");
    printf("Network prediction: %d samples, %d empty histories\n", predicted, missing);
}

static void TestBikeLean(void)
{
    typedef int (__fastcall *PitchFn)(DWORD);
    typedef void (__fastcall *LeanFn)(BYTE *, int, int);
    static const int values[] = {INT_MIN, INT_MAX, -0x200001, -0x200000, -4097, -257, -1, 0,
                                 1, 255, 256, 4097, 0x1fffff, 0x200000, 0x200001};
    int angle, scenario, input, faults = 0, moving = 0, stopped = 0;
    BYTE *bike;

    g_label = "scalar sine quadrants and ignored high angle bits";
    Equal(g_image + 0x75768, g_anQuarterSine, sizeof(g_anQuarterSine), 0x00475768);
    for (angle = 0; angle < 16384; ++angle) {
        DWORD wide = (DWORD)angle | ((DWORD)(angle & 3) << 30);
        Check(((PitchFn)(g_image + 0x4f4a0))(wide) == GetSineForAngle(wide), "Scalar sine differs");
        ++g_cases;
    }
    g_label = "signed lean limits, input amplification, stopped speed and divide faults";
    for (scenario = 0; scenario < 8192; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        bike = g_work.bikes[3];
        input = scenario % 5 - 2;
        *(int *)(bike + 0xec) = values[(scenario / 3) % COUNT(values)];
        *(int *)(bike + 0x288) = values[(scenario / 5) % COUNT(values)];
        *(int *)(bike + 0x18) = values[(scenario / 7) % COUNT(values)];
        *(int *)(bike + 0x2b0) = values[(scenario / 11) % COUNT(values)];
        if (scenario & 1) {
            *(int *)(bike + 0x29c) = 30000;
            *(int *)(bike + 0x2a8) = 100;
            *(int *)(bike + 0x2ac) = 50;
            *(int *)(bike + 0x2d0) = 128;
            *(int *)(bike + 0x2d4) = 192;
        }
        __try {
            FN(0x0af50, IntegrateBikeLeanAngle, LeanFn)(bike, values[scenario % COUNT(values)], input);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_result[0] = GetExceptionCode();
        }
        Check(!g_result[0] || g_result[0] == EXCEPTION_INT_DIVIDE_BY_ZERO || g_result[0] == EXCEPTION_INT_OVERFLOW,
              "Lean fixture produced a non-arithmetic fault");
        if (g_side) {
            if (g_result[0]) ++faults;
            else if (*(int *)(bike + 0xec) > 0) ++moving;
            else ++stopped;
        }
        Compare();
    }
    Check(faults && moving && stopped, "Lean coverage missed a required path");
    printf("Lean: %d moving, %d stopped, %d matched arithmetic faults\n", moving, stopped, faults);
}

static void TestNetworkPositions(void)
{
    typedef int (__fastcall *PositionFn)(BYTE *, BYTE *);
    typedef void (__fastcall *StartFn)(BYTE *, BYTE *);
    typedef void (__fastcall *PairFn)(int, signed char, int);
    int scenario, slot, kind, mode, i, matched = 0, rejected = 0, consumed = 0;
    BYTE *entity, *state, *packet;

    g_label = "position packets, signed angles, aliased states and real weapon publication";
    for (scenario = 0; scenario < 16384; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        slot = scenario & 15;
        mode = (scenario / 16) % 4;
        kind = scenario & 64 ? NETWORK_ACTOR_BIKE : 8;
        entity = kind == NETWORK_ACTOR_BIKE ? g_work.bikes[slot] : g_work.riders[slot];
        *(int *)(entity + 0xc4) = kind;
        state = scenario & 128 ? entity : g_work.overlap;
        GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 1);
        GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 2);
        for (i = 0; i < 16; ++i) {
            if (i != slot && i != 0 && (i + scenario) % 3 == 0)
                ARRAY(BYTE *, &g_apRacers, 0xc7f70)[i] = 0;
        }
        packet = (kind == NETWORK_ACTOR_BIKE ? ARRAY(BYTE, g_abNetRecvBikePos, 0xc2190) :
                  ARRAY(BYTE, g_abNetRecvRiderPos, 0xc1400)) + slot * 24;
        packet[0] = (BYTE)(slot | (((scenario / 256) % 4) << 4));
        packet[5] = (BYTE)(scenario >> 4);
        packet[6] = (BYTE)(scenario >> 6);
        packet[7] = (BYTE)scenario;
        g_result[0] = FN(0x3caa0, LoadRacerPositionData, PositionFn)(entity, state);
        if (g_side) {
            if (!g_result[0]) ++matched; else ++rejected;
            if ((scenario & 1) && !(packet[7] & 1)) ++consumed;
        }
        Compare();
    }
    g_label = "queued ejection coordinates and signed weapon transfers";
    for (scenario = 0; scenario < 4096; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        slot = scenario & 15;
        mode = (scenario / 16) % 4;
        GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 1);
        GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 2);
        FN(0x3cc40, SetRacerStartPosition, StartFn)(g_work.bikes[slot], scenario & 64 ? g_work.bikes[slot] : g_work.overlap);
        if (scenario & 128) ARRAY(BYTE *, &g_apRacers, 0xc7f70)[slot] = 0;
        FN(0x328d0, SetChallengePair, PairFn)(slot, (signed char)(scenario >> 4), (scenario / 256) & 15);
        FN(0x327d0, SendRaceChallenge, NullFn)();
        Compare();
    }
    Check(matched && rejected && consumed, "Position packet coverage missed a branch");
    printf("Position packets: %d accepted, %d rejected, %d weapon commands consumed\n", matched, rejected, consumed);
}

static void TestEjectionReplay(void)
{
    int scenario, repeat, step, slot, ejected = 0, fallen = 0, gated = 0;
    BYTE *bike, *packet;

    g_label = "received ejection replay with real animations, events and road-position chain";
    for (scenario = 0; scenario < 4096; ++scenario) for (repeat = 1; repeat <= 2; ++repeat) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            slot = scenario & 15;
            bike = SetupImpact(slot, (scenario / 3) % 4, 2, (scenario / 5) % 4, 0);
            packet = ARRAY(BYTE, g_abNetRecvEjection, 0xc1580) + slot * 48;
            packet[5] = (BYTE)(scenario >> 4);
            *(int *)(bike + 0x2f4) = scenario & 8 ? 1 : 0;
            if (scenario & 512) g_work.sequences[33] = 0;
            if (scenario & 1024) g_work.frames[35].pFlagList = 0;
            for (step = 0; step < repeat; ++step) FN(0x040d0, ApplyReceivedRiderEjection, BikeFn)(bike);
            if (g_side) {
                if (scenario & 8) ++gated;
                else if (*(int *)(bike + 0x2f4) == 1) ++ejected;
                else if (*(int *)(bike + 0x2f4) == 2) ++fallen;
            }
            Compare();
        }
    }
    for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        FN(0x040d0, ApplyReceivedRiderEjection, BikeFn)(0);
        Compare();
    }
    Check(ejected && fallen && gated, "Ejection replay coverage missed a path");
    printf("Ejection replay: %d ejections, %d impulse-free falls, %d state-gated prefixes\n", ejected, fallen, gated);
}

static void TestBikeControl(void)
{
    typedef char (__fastcall *TargetFn)(BYTE *, int *, int *);
    static const int deltas[] = {INT_MIN, -0x20001, -513, -1, 0, 1, 513, 0x20001, INT_MAX};
    int scenario, fn, slot, mode, kind, i, step, ready = 0, blocked = 0, ejected = 0, faults = 0;
    BYTE *bike, *rider, *state, *packet, *entity;
    int *forward, *lateral;
    NetworkInputSample *history;

    g_label = "complete network bike target and lean integration chain";
    for (scenario = 0; scenario < 8192; ++scenario) for (fn = 0; fn < 2; ++fn) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            slot = scenario & 15;
            mode = (scenario / 16) % 4;
            kind = scenario & 64 ? NETWORK_ACTOR_BIKE : 8;
            bike = SetupImpact(slot, mode, 2, (scenario / 128) % 4, 0);
            rider = g_work.riders[slot];
            entity = kind == NETWORK_ACTOR_BIKE ? bike : rider;
            *(int *)(entity + 0xc4) = kind;
            state = g_work.overlap;
            *(BYTE **)(rider + 0x1d8) = state;
            *(int *)(bike + 0x2f4) = (scenario / 512) % 4;
            bike[0x164] = (BYTE)(scenario / 16);
            *(int *)(bike + 0x18) = scenario % 21 - 10;
            *(int *)(bike + 0x288) = deltas[(scenario / 7) % COUNT(deltas)];
            *(int *)(bike + 0x2b0) = 32;
            *(int *)(bike + 0x29c) = 30000;
            *(int *)(bike + 0x2a8) = 100;
            *(int *)(bike + 0x2ac) = 50;
            *(int *)(bike + 0x60) = scenario % 31 - 15;
            *(int *)(bike + 0x160) = scenario & 1;
            ARRAY(BYTE, g_abNetRecvRemount, 0xc1a10)[slot * 24 + 5] = (BYTE)(scenario & 2);
            packet = ARRAY(BYTE, g_abNetRecvEjection, 0xc1580) + slot * 48;
            packet[5] = (BYTE)((scenario & 4 ? 2 : 0) | (scenario & 1) | ((scenario % 8) << 2));
            *(int *)(packet + 0x22) = *(int *)(bike + 0x1c) + deltas[(scenario / 3) % COUNT(deltas)];
            *(int *)(packet + 0x1e) = *(int *)(bike + 0x28) + deltas[(scenario / 5) % COUNT(deltas)];
            packet = ARRAY(BYTE, g_abNetRecvBikePos, 0xc2190) + slot * 24;
            packet[0] = (BYTE)((scenario & 8 ? 0x10 : 0x30) | slot);
            packet[7] &= 0xfe;
            packet = ARRAY(BYTE, g_abNetRecvRiderPos, 0xc1400) + slot * 24;
            packet[0] = (BYTE)(0x20 | slot);
            packet[7] &= 0xfe;
            history = ARRAY(NetworkInputSample, g_NetworkTables.abInputHistory[slot], 0x98198 + slot * 0xa8);
            for (i = 0; i < 3; ++i) {
                history[i].bFlags = (BYTE)((scenario / (i + 1)) & 3);
                history[i].anValues[1] = *(int *)(bike + 0x1c) + deltas[(scenario / 3) % COUNT(deltas)];
                history[i].anValues[0] = *(int *)(bike + 0x28) + deltas[(scenario / 5) % COUNT(deltas)];
                history[i].anValues[5] = scenario % 3 == 0 ? 0 : 100;
            }
            *(int *)(state + 0x1e0) = scenario % 3 == 0 ? 0 : 10000;
            forward = scenario % 3 == 0 ? 0 : scenario % 3 == 1 ? g_work.impulses[0] : (int *)(state + 0x1e4);
            lateral = scenario % 5 == 0 ? 0 : scenario % 5 == 1 ? forward : g_work.impulses[1];
            for (step = 0; step < 2; ++step) {
                __try {
                    if (fn) FN(0x0a410, (BikeFn)SteerRemoteRacer, BikeFn)(entity);
                    else g_result[0] = (BYTE)FN(0x0a100, (TargetFn)ApplyRemoteRacerPrediction, TargetFn)(entity, forward, lateral);
                } __except (EXCEPTION_EXECUTE_HANDLER) {
                    g_result[6] = GetExceptionCode();
                    break;
                }
            }
            Check(!g_result[6] || g_result[6] == EXCEPTION_INT_DIVIDE_BY_ZERO || g_result[6] == EXCEPTION_INT_OVERFLOW,
                  "Bike control fixture produced a non-arithmetic fault");
            if (g_side) {
                if (!fn) { if (g_result[0]) ++ready; else ++blocked; }
                if (*(int *)(bike + 0x2f4) == 1 && !(ARRAY(BYTE, g_abNetRecvEjection, 0xc1580)[slot * 48 + 5] & 2)) ++ejected;
                if (g_result[6]) ++faults;
            }
            Compare();
        }
    }
    Check(ready && blocked && ejected, "Bike control coverage missed a path");
    printf("Bike control: %d ready, %d blocked, %d ejected prefixes, %d matched arithmetic faults\n", ready, blocked, ejected, faults);
}

static void TestRemountReset(void)
{
    static const int kinds[] = {-1, 0, 1, 2};
    int scenario, fn, repeat, slot, published = 0, offline = 0;
    BYTE *bike, before[24];

    g_label = "remount reset with real ownership, tag-4 publication, animations and motion synchronization";
    for (scenario = 0; scenario < 4096; ++scenario) for (fn = 0; fn < 2; ++fn) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            slot = scenario & 15;
            bike = SetupImpact(slot, (scenario / 16) % 4, kinds[(scenario / 64) % 4],
                               (scenario / 256) % 4, (scenario / 1024) % 4 - 1);
            *(int *)(bike + 0x2f4) = scenario % 5 - 1;
            if (scenario & 1) g_work.sequences[0] = 0;
            if (scenario & 2) g_work.frames[0].pFlagList = 0;
            memcpy(before, ARRAY(BYTE, g_abNetSendRemount, 0xc39a0) + slot * 24, 24);
            for (repeat = 0; repeat < 2; ++repeat) {
                if (fn) FN(0x04560, ResetRiderState, BikeFn)(bike);
                else FN(0x3cd50, SendRacerUpdate, BikeFn)(bike);
            }
            if (g_side) {
                if (memcmp(before, g_abNetSendRemount + slot, 24)) ++published;
                if (!g_bHasJoinedNetwork && !g_bIsNetworkHost) ++offline;
            }
            Compare();
        }
    }
    Check(published && offline, "Reset probe missed publication or offline paths");
    printf("Remount reset: %d published, %d offline prefixes\n", published, offline);
}

static void TestCopOwnershipRelease(void)
{
    static const int ids[] = {-1, 0, 1, 9, 10, 20};
    int scenario, slot, i, transferred = 0, untouched = 0;
    BYTE *playerSpec, *copSpec, before;

    g_label = "cop relation reset followed by real ownership transfer and dirty-bank publication";
    for (scenario = 0; scenario < 4096; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        slot = scenario % 16;
        SetupImpact(slot, (scenario / 16) % 4, 1, 1, 0);
        playerSpec = g_work.combatSpecs[0];
        copSpec = scenario & 128 ? playerSpec : g_work.combatSpecs[1];
        *(BYTE **)(g_work.riders[0] + 0x1d8) = playerSpec;
        *(BYTE **)(g_work.riders[slot] + 0x1d8) = copSpec;
        (*(BYTE **)(g_work.riders[0] + 0x1d8))[0x165] = (BYTE)ids[(scenario / 64) % COUNT(ids)];
        GLOBAL(int, g_nGameRaceState, 0xc5d7c) = (scenario / 256) % 6;
        for (i = 0; i < 8; ++i) {
            ARRAY(WORD, g_awClientInWorldMasks, 0xc4e20)[i] = i == scenario % 9 ? (WORD)(1 << slot) : 0;
            ARRAY(BYTE, g_abSessionRoster, 0x97300)[i * 32 + 7] = 1;
        }
        if (!(scenario % 11)) GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = 0;
        if (!(scenario % 13)) GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = 0;
        before = (BYTE)ARRAY(signed char, g_abNetworkRacerOwner, 0xc4fb0)[slot];
        FN(0x32510, ResetCopAfterBust, NullFn)();
        if (g_side) {
            if (before != (BYTE)g_abNetworkRacerOwner[slot]) ++transferred;
            else ++untouched;
        }
        Compare();
    }
    Check(transferred && untouched, "Cop ownership probe missed a path");
    printf("Cop ownership: %d changed, %d unchanged assignments\n", transferred, untouched);
}

static void TestFallenRiderControl(void)
{
    typedef int (__fastcall *ThresholdFn)(BYTE *);
    static const int distances[] = {INT_MIN, -4000, -80, -10, -9, -1, 0, 1, 9, 10, 79, 80, 4000, INT_MAX};
    static const int lateral[] = {-6001, -6000, -1, 0, 1, 6000, 6001};
    static const int timers[] = {-1, 0, 1199, 1200, 1201, INT_MAX};
    static const int animations[] = {37, 38, 38, 41, 36, -1};
    static const int frames[] = {-128, -1, 0, 1, 2, 127};
    static const int kinds[] = {-1, 0, 1, 2};
    int scenario, fn, repeat, slot, nForward, nLateral, walks = 0, remounts = 0, resets = 0, wrecks = 0;
    int halfTurns = 0, consumed = 0;
    BYTE *bike, *rider, *state, *packet, pending;

    g_label = "local and remote fallen-rider recovery through real animation, command, reset and outcome paths";
    for (scenario = 0; scenario < 8192; ++scenario) for (fn = 0; fn < 2; ++fn) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            slot = (scenario / 7) & 15;
            bike = SetupImpact(slot, (scenario / 11) % 4, kinds[(scenario / 13) % 4], (scenario / 17) % 4, 0);
            rider = g_work.riders[slot];
            state = g_work.combatSpecs[0];
            *(BYTE **)(rider + 0x1d8) = state;
            *(int *)(state + 0x160) = RACER_STATE_REMOUNT;
            *(int *)(state + 0x158) = timers[(scenario / 3) % COUNT(timers)];
            *(int *)(bike + 0x2f4) = scenario % 5 ? BIKE_FALLEN : (scenario / 5) % 4;
            *(int *)(bike + 0x2f0) = scenario & 1 ? 100 : 0;
            *(int *)(bike + 0x2ec) = scenario & 2 ? -17 : 50000;
            rider[0x80] = (BYTE)animations[(scenario / 5) % COUNT(animations)];
            rider[0x88] = (BYTE)frames[(scenario / 19) % COUNT(frames)];
            rider[0xc0] = scenario & 64 ? RACER_FLAG_10 : 0;
            if (scenario & 128) g_work.sequences[RIDER_ANIM_REMOUNT] = 0;
            if (scenario & 256) g_work.frames[RIDER_ANIM_WAIT].pFlagList = 0;
            nForward = distances[(scenario / 2) % COUNT(distances)];
            nLateral = lateral[(scenario / 3) % COUNT(lateral)];
            *(int *)(rider + 0x1c) = 10000;
            *(int *)(bike + 0x1c) = 10000 + nForward;
            *(int *)(rider + 0x28) = scenario & 4 ? 200 * 256 : 0;
            *(int *)(bike + 0x28) = *(int *)(rider + 0x28) + 6000 + nLateral;
            *(int *)(rider + 0x128) = -77;
            *(int *)(rider + 0x5c) = -99;
            *(BYTE **)(bike + 0x140) = g_work.tile;
            *(BYTE **)(rider + 0x140) = g_work.previousTile;
            g_work.tile[0x3c] = (BYTE)(scenario & 8 ? 1 : 0);
            *(int *)(g_work.tile + 0x14c) = -1000;
            *(int *)(g_work.tile + 0x158) = scenario & 16 ? 100 : 1000;
            *(int *)(g_work.previousTile + 0x14c) = -1000;
            *(int *)(g_work.previousTile + 0x158) = scenario & 32 ? 100 : 1000;
            GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = scenario % 3 ? bike : g_work.bikes[(slot + 1) & 15];
            GLOBAL(int, g_nGameRaceState, 0xc5d7c) = (scenario / 23) % 3;
            GLOBAL(BYTE, g_bDemoMode, 0x753c8) = (BYTE)((scenario / 29) & 1);
            GLOBAL(DWORD, g_dwInputMask, 0xb7ed0) = (scenario & 15) << 11;
            packet = ARRAY(BYTE, g_abNetRecvInput, 0xc3810) + slot * 24;
            *(DWORD *)(packet + 5) = (scenario & 15) << 11;
            pending = packet[9] = (BYTE)(scenario % 3);
            Check(FN(0xa9d0, (ThresholdFn)GetRiderWalkSpeed, ThresholdFn)(bike) == 1200, "Wrong walking threshold");
            for (repeat = 0; repeat < 2; ++repeat) {
                if (fn) FN(0xa600, UpdateFallenRiderRemount, BikeFn)(bike);
                else FN(0xa9e0, UpdateRemoteFallenRiderWalk, BikeFn)(bike);
            }
            if (g_side) {
                if (*(int *)(rider + 0xec) == 1200) ++walks;
                if (*(int *)(bike + 0x2f4) == BIKE_REMOUNTING) ++remounts;
                if (*(int *)(bike + 0x2f4) == BIKE_MOUNTED) ++resets;
                if (g_nGameRaceState == 5) ++wrecks;
                if (*(int *)(rider + 0x128) == 0x800000) ++halfTurns;
                if (pending && !packet[9]) ++consumed;
            }
            Compare();
        }
    }
    Check(walks && remounts && resets && wrecks && halfTurns && consumed, "Fallen-rider probe missed an outcome");
    printf("Fallen riders: %d walking, %d remounting, %d mounted, %d wrecked, %d positive half-turns, %d commands consumed\n",
           walks, remounts, resets, wrecks, halfTurns, consumed);
}

static void CompareNitro(void)
{
    static int saved[7];
    int state[7];

    memcpy(state, ARRAY(int, g_anNitroParams, 0x65a28), sizeof(g_anNitroParams));
    state[6] = GLOBAL(int, g_nNitroCharge, 0xc5f10);
    if (!g_side) memcpy(saved, state, sizeof(state));
    else Equal(saved, state, sizeof(state), 0x00465a28);
    Compare();
}

static void TestNitro(void)
{
    static const int values[] = {INT_MIN, INT_MIN + 255, -65537, -257, -256, -255, -1,
                                0, 1, 255, 256, 257, 3839, 3840, 3841, 30719, 30720, INT_MAX};
    int scenario, fn, step, before, activations = 0, deactivations = 0, overshoots = 0;
    BYTE *bike, flags;
    int *params;

    g_label = "nitro activation, exhaustion, recharge, signed thresholds and wrapped products";
    for (scenario = 0; scenario < 8192; ++scenario) for (fn = 0; fn < 4; ++fn) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            bike = g_work.bikes[scenario & 15];
            params = ARRAY(int, g_anNitroParams, 0x65a28);
            params[0] = scenario & 128 ? values[(scenario / 3) % COUNT(values)] : 17;
            params[1] = 0x180;
            params[2] = scenario & 256 ? values[(scenario / 5) % COUNT(values)] : 120;
            params[3] = (scenario / 7) % 5 - 1;
            params[4] = scenario & 512 ? values[(scenario / 11) % COUNT(values)] : 15;
            params[5] = 15;
            GLOBAL(int, g_nNitroCharge, 0xc5f10) = values[scenario % COUNT(values)];
            *(int *)(bike + 0x18) = scenario & 1024 ? values[(scenario / 13) % COUNT(values)] : scenario % 21 - 10;
            bike[0xc0] = flags = (BYTE)scenario;
            before = params[3];
            for (step = 0; step < 3; ++step) {
                if (!fn) FN(0x0b110, ActivateNitroBoost, BikeFn)(bike);
                else if (fn == 1) FN(0x0b170, DeactivateNitroBoost, BikeFn)(bike);
                else {
                    if (fn == 3) FN(0x0b110, ActivateNitroBoost, BikeFn)(bike);
                    FN(0x0b1a0, UpdateNitroBoost, BikeFn)(bike);
                }
            }
            if (g_side) {
                if (params[3] != before) ++activations;
                if ((flags & RACER_NITRO_ACTIVE) && !(bike[0xc0] & RACER_NITRO_ACTIVE)) ++deactivations;
                if (GLOBAL(int, g_nNitroCharge, 0xc5f10) < 0) ++overshoots;
            }
            CompareNitro();
        }
    }
    Check(activations && deactivations && overshoots, "Nitro coverage missed a path");
    printf("Nitro: %d activations, %d deactivations, %d negative-charge results\n", activations, deactivations, overshoots);
}

static int MountException(EXCEPTION_POINTERS *pInfo)
{
    fprintf(stderr, "Mount fault at %s 0x%08lx, accessed 0x%08lx\n",
            g_side ? "C address" : "retail RVA",
            (DWORD)pInfo->ExceptionRecord->ExceptionAddress - (g_side ? 0 : (DWORD)g_image),
            pInfo->ExceptionRecord->ExceptionInformation[1]);
    return EXCEPTION_EXECUTE_HANDLER;
}

static void TestMountState(void)
{
    static const int kinds[] = {-1, 0, 1, 2};
    static const int speeds[] = {-1, 0, 1, 300, 5000};
    static const int elapsed[] = {-1, 0, 3, 4, 7, 8, 11, 12, INT_MIN, INT_MAX};
    static const int sequences[] = {-128, -1, 0, 2, 43, 44, 45, 46, 47, 48, 49, 127};
    int scenario, step, i, slot, overlays = 0, falling = 0, replayed = 0;
    BYTE *bike, *rider, *state, *packet;
    AnimChannel *channel;

    g_label = "bike mount callback with real nitro, replay, animation and ownership gates";
    for (scenario = 0; scenario < 8192; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        slot = scenario % 16;
        bike = SetupImpact(slot, (scenario / 16) % 4, kinds[(scenario / 64) % 4],
                           (scenario / 256) % 4, (scenario / 1024) % 3 - 1);
        rider = g_work.riders[slot];
        state = g_work.overlap;
        *(BYTE **)(rider + 0x1d8) = state;
        *(int *)(bike + 0x2f4) = scenario % 5 - 1;
        *(int *)(bike + 0xec) = speeds[(scenario / 5) % COUNT(speeds)];
        *(int *)(bike + 0x18) = scenario % 4 + 1;
        *(int *)(bike + 0x10) = 0xfffffff8;
        *(int *)(bike + 0x1c) = 0x12345678;
        *(int *)(rider + 0x1ec) = (0x12345678 >> 8) + (scenario & 1);
        *(DWORD *)(rider + 0x1f0) = *(DWORD *)(bike + 0x10) - elapsed[(scenario / 7) % COUNT(elapsed)];
        rider[0x1e9] = (BYTE)(scenario % 3);
        for (i = 0; i < 50; ++i) {
            g_work.frames[i].bTicks = 3;
            g_work.frames[i].bTransition = 1;
        }
        channel = (AnimChannel *)(bike + 0x70);
        channel->bSeq = (BYTE)sequences[(scenario / 11) % COUNT(sequences)];
        channel->bFrame = 0;
        channel->pFrame = g_work.frames;
        channel->bNextSeq = 0xff;
        channel->dwDeadline = 0xfffffff8;
        channel->bLoops = 0;
        if ((signed char)channel->bSeq >= -1 && (signed char)channel->bSeq < 50) {
            if (scenario & 2) g_work.frames[46].pFlagList = 0;
            if (scenario & 4) g_work.sequences[48] = 0;
        }
        bike[0xc0] = (BYTE)(scenario & RACER_NITRO_ACTIVE);
        ARRAY(int, g_anNitroParams, 0x65a28)[0] = 17;
        ARRAY(int, g_anNitroParams, 0x65a28)[2] = 120;
        GLOBAL(int, g_nNitroCharge, 0xc5f10) = (scenario % 6 - 2) * 256;
        packet = ARRAY(BYTE, g_abNetRecvEjection, 0xc1580) + slot * 48;
        packet[5] = 0;
        packet[4] = 2;
        *(int *)(packet + 0x22) = 0x12345678;
        *(int *)(packet + 0x1e) = *(int *)(bike + 0x28);
        packet = ARRAY(BYTE, g_abNetRecvRemount, 0xc1a10) + slot * 24;
        packet[5] = 0;
        for (i = 0; i < 3; ++i) {
            NetworkInputSample *history = History(slot) + i;
            history->bFlags = 0;
        }
        srand(scenario + 17);
        GLOBAL(int, g_dwFixedRandomSeed, 0x9bce8) = -1;
        GLOBAL(DWORD, g_dwGameMode, 0x753b0) = 3;
        for (step = 0; step < 3; ++step) {
            __try {
                FN(0x07a90, UpdateBikeAnimation, BikeFn)(bike);
            } __except (MountException(GetExceptionInformation())) {
                fprintf(stderr, "Mount exception 0x%08lx\n", GetExceptionCode());
                Check(0, "Mount fixture faulted");
            }
            GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) += 1;
            *(DWORD *)(bike + 0x10) += 1;
        }
        g_result[5] = rand();
        if (g_side) {
            if (!channel->pFrame) ++overlays;
            if (*(int *)(bike + 0x2f4) == 1 || *(int *)(bike + 0x2f4) == 2) ++falling;
            if (*(int *)(bike + 0x2f4) == 2 && channel->bSeq == 48) ++replayed;
        }
        CompareNitro();
    }
    Check(overlays && falling && replayed, "Mount coverage missed a path");
    printf("Mount callback: %d overlay results, %d fallen states, %d stopped animations\n", overlays, falling, replayed);
}

static void TestRacePosition(void)
{
    typedef int (__fastcall *PositionFn)(BYTE *);
    static const int values[] = {INT_MIN, -65537, -1, 0, 1, 65537, INT_MAX};
    int scenario, fn, step, i, slot, refreshed = 0, cached = 0;
    BYTE *rider, *rival, *tile;
    DWORD deadline;

    g_label = "race position, fork membership, distance ties and signed refresh deadlines";
    for (scenario = 0; scenario < 4096; ++scenario) for (fn = 0; fn < 2; ++fn) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            slot = scenario % 16;
            rider = g_work.riders[slot];
            GLOBAL(int, g_nMaxRacerCount, 0x642d4) = scenario % 17 + 1;
            for (i = 0; i < 16; ++i) {
                rival = g_work.riders[i];
                tile = g_work.links[i % 8];
                tile[0x36] = (BYTE)((scenario / 7 + i) & 7);
                *(BYTE **)(rival + 0x2c) = (scenario + i) % 3 ? tile : 0;
                *(int *)(rival + 0x1c) = values[(scenario + i) % COUNT(values)];
                *(int *)(rival + 0x1f8) = values[(scenario / 3 + i) % COUNT(values)];
                ARRAY(BYTE *, &g_apRacers, 0xc7f70)[16 + i] = (scenario + i) % 5 ? rival : 0;
            }
            *(BYTE **)(rider + 0x2c) = g_work.tile;
            g_work.tile[0x36] = (BYTE)(scenario & 7);
            *(int *)(rider + 0x10) = values[scenario % COUNT(values)];
            *(int *)(rider + 0x1f4) = values[(scenario / 7) % COUNT(values)];
            *(int *)(rider + 0x1fc) = -123;
            deadline = *(DWORD *)(rider + 0x1f4);
            for (step = 0; step < 2; ++step) {
                if (fn) g_result[0] = FN(0x075f0, UpdateRacePosition, PositionFn)(rider);
                else g_result[0] = FN(0x07550, CalculateRacerPosition, PositionFn)(rider);
            }
            if (g_side) {
                if (*(DWORD *)(rider + 0x1f4) == deadline) ++cached;
                else ++refreshed;
            }
            Compare();
        }
    }
    Check(refreshed && cached, "Position coverage missed cached or recalculated results");
    printf("Race position: %d refreshed and %d cached deadlines\n", refreshed, cached);
}

static void TestReadyState(void)
{
    typedef void (__fastcall *ReadyStateFn)(BYTE *, char);
    static const int kinds[] = {-1, 0, 1, 2};
    static const char flags[] = {0, 1, 2, -1};
    int scenario, fn, step, slot, local, owner, published = 0, assigned = 0, released = 0;
    BYTE *bike, before[24];
    signed char oldOwner;

    g_label = "presence publication with real ownership transfers, dirty banks and serial cop readiness";
    for (scenario = 0; scenario < 8192; ++scenario) for (fn = 0; fn < 3; ++fn) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            slot = scenario & 15;
            local = (scenario / 16) % 8;
            owner = scenario % 3 ? local : -1;
            SetupOwners((WORD)(scenario * 17), (WORD)(scenario * 47), local, scenario % 7);
            bike = SetupImpact(slot, (scenario / 128) % 4, kinds[(scenario / 512) % 4],
                               (scenario / 2048) % 4, owner);
            g_work.bikes[0][0x328] = (BYTE)local;
            bike[0x328] = (BYTE)slot;
            oldOwner = ARRAY(signed char, g_abNetworkRacerOwner, 0xc4fb0)[slot];
            bike[0x300] = flags[(scenario / 8) % COUNT(flags)];
            memcpy(before, ARRAY(RaceStatePacket, g_aNetRacerStateOut, 0xc5220) + slot, sizeof(before));
            for (step = 0; step < 2; ++step) {
                if (!fn) FN(0x31960, UpdateRacerReadyState, ReadyStateFn)(bike, flags[(scenario / 4) % COUNT(flags)]);
                else if (fn == 1) FN(0x31ce0, SendRacerStatus, BikeFn)(bike);
                else FN(0x31d10, BuildRacerStatusPacket, BikeFn)(bike);
            }
            if (g_side) {
                if (memcmp(before, g_aNetRacerStateOut + slot, sizeof(before))) ++published;
                if (oldOwner == -1 && g_abNetworkRacerOwner[slot] != -1) ++assigned;
                if (oldOwner != -1 && g_abNetworkRacerOwner[slot] == -1) ++released;
            }
            Compare();
        }
    }
    Check(published && assigned && released, "Ready-state coverage missed a path");
    printf("Ready state: %d status records, %d assignments, %d releases\n", published, assigned, released);
}

static void TestBikeLeaveWorld(void)
{
    typedef void (__fastcall *LeaveFn)(BYTE *, char);
    static const int values[] = {INT_MIN, -0xc8001, -0xc8000, -10000, -1, 0, 1,
                                10000, 0xc8000, 0xc8001, INT_MAX};
    static const int kinds[] = {-1, 0, 1, 2};
    static BYTE *savedRoster[32];
    int scenario, step, slot, hidden = 0, retired = 0, clamped = 0, faults = 0;
    BYTE *bike, *rider;
    int before;

    g_label = "bike leave-world dematerialization, cop retirement and rejoin-speed arithmetic";
    for (scenario = 0; scenario < 8192; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        slot = (scenario / 7) % 16;
        bike = SetupImpact(slot, (scenario / 16) % 4, kinds[(scenario / 64) % 4],
                           (scenario / 256) % 4, (scenario / 1024) % 3 - 1);
        rider = g_work.riders[slot];
        bike[0x300] = (BYTE)(scenario % 3);
        *(int *)(bike + 0x2f4) = (scenario / 3) % 4;
        *(int *)(bike + 0x310) = values[(scenario / 11) % COUNT(values)];
        *(int *)(bike + 0x30c) = scenario % 13 - 6;
        *(int *)(bike + 0x28) = before = values[scenario % COUNT(values)];
        *(int *)(bike + 0x1c) = values[(scenario / 5) % COUNT(values)];
        *(int *)(rider + 0x1c) = values[(scenario / 9) % COUNT(values)];
        *(int *)(rider + 0xec) = values[(scenario / 17) % COUNT(values)];
        *(BYTE **)(rider + 0x1d8) = g_work.overlap;
        GLOBAL(BYTE, g_bEntityReleasePending, 0x977b8) = 0;
        for (step = 0; step < 2; ++step) {
            __try {
                FN(0x06940, HandleRacerBikeLeaveWorld, LeaveFn)(bike, (char)(scenario % 4));
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                g_result[6] = GetExceptionCode();
                break;
            }
        }
        Check(!g_result[6] || g_result[6] == EXCEPTION_INT_DIVIDE_BY_ZERO || g_result[6] == EXCEPTION_INT_OVERFLOW,
              "Leave-world fixture produced a non-arithmetic fault");
        g_result[5] = (DWORD)GLOBAL(BYTE *, g_pCopRacer, 0x642dc);
        g_result[7] = GLOBAL(BYTE, g_bEntityReleasePending, 0x977b8);
        if (!g_side) memcpy(savedRoster, ARRAY(BYTE *, &g_apRacers, 0xc7f70), sizeof(savedRoster));
        else {
            Equal(savedRoster, &g_apRacers, sizeof(savedRoster), 0x004c7f70);
            if (!*(DWORD *)(bike + 0xdc) && !*(DWORD *)(rider + 0xe0)) ++hidden;
            if (g_result[7]) ++retired;
            if (*(int *)(bike + 0x28) != before) ++clamped;
            if (g_result[6]) ++faults;
        }
        Compare();
    }
    Check(hidden && retired && clamped && faults, "Leave-world coverage missed a path");
    printf("Leave world: %d hidden pairs, %d retirements, %d clamps, %d matched arithmetic faults\n",
           hidden, retired, clamped, faults);
}

static void TestDriveRamps(void)
{
    typedef void (__fastcall *DriveFn)(BYTE *, int);
    typedef void (__fastcall *NitroFn)(DWORD *);
    static const int values[] = {INT_MIN, INT_MIN + 1, -65537, -513, -256, -1, 0, 1, 255, 256, 511, 65536, INT_MAX};
    int scenario, fn, step, target;
    BYTE *bike;

    g_label = "throttle and brake ramps, wrapped products, signed shifts and shared nitro parameters";
    for (scenario = 0; scenario < 8192; ++scenario) for (fn = 0; fn < 3; ++fn) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            bike = g_work.bikes[3];
            *(int *)(bike + 0x23c) = scenario % 6;
            *(int *)(bike + 0x240) = values[scenario % COUNT(values)];
            *(int *)(bike + 0x260) = values[(scenario / 3) % COUNT(values)];
            *(int *)(bike + 0x27c) = values[(scenario / 5) % COUNT(values)];
            *(int *)(bike + 0xec) = values[(scenario / 7) % COUNT(values)];
            *(int *)(bike + 0x18) = scenario % 21 - 10;
            if (scenario & 1) {
                *(int *)(bike + 0x264) = values[(scenario / 11) % COUNT(values)];
                *(int *)(bike + 0x268) = values[(scenario / 13) % COUNT(values)];
                *(int *)(bike + 0x280) = values[(scenario / 17) % COUNT(values)];
                *(int *)(bike + 0x284) = values[(scenario / 19) % COUNT(values)];
            }
            bike[0xc0] = (BYTE)((scenario & 3) << 4);
            bike[0x244] = (BYTE)((scenario / 4) & 1);
            GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = scenario & 8 ? bike : g_work.bikes[0];
            GLOBAL(int, g_nRaceEndDelay, 0x753c4) = scenario % 3 - 1;
            g_work.impulses[0][1] = values[(scenario / 23) % COUNT(values)];
            FN(0xb0e0, PublishNitroParamsToGlobals, NitroFn)((DWORD *)g_work.impulses);
            target = values[(scenario / 2) % COUNT(values)];
            for (step = 0; step < 3; ++step) {
                if (!fn) FN(0xadb0, RampRacerThrottleToTarget, DriveFn)(bike, target);
                else if (fn == 1) FN(0xaea0, RampRacerBrakeToTarget, DriveFn)(bike, target);
                else FN(0xacd0, ApplyRacerDriveInput, DriveFn)(bike, scenario % 5 - 1);
            }
            Compare();
        }
    }
}

static BYTE *SetupAISteering(void)
{
    static const int curves[] = {0, 0x2ffff, 0x30000, 0x30001, 0x60000, 0x60001, -0x30000, -0x60000};
    static const int speeds[] = {-10000, -1, 0, 1, 300, 4000, 4001, 6000, 12000, 25000};
    static const int deltas[] = {0, 1, 14, 15, 16, 127, 128, 799, 800, 801, 959, 960, 2399, 2400, 8000};
    int i, j, curve = curves[(g_seed / 11) % COUNT(curves)];
    BYTE *bike, *rider, *tile, *state;
    AnimChannel *channel;

    srand(g_seed + 97);
    GLOBAL(int, g_dwFixedRandomSeed, 0x9bce8) = -1;
    GLOBAL(DWORD, g_dwGameMode, 0x753b0) = 3;
    ARRAY(BYTE, g_abLocalPlayer, 0xb8a10)[2] = (BYTE)(g_seed % 5);
    GLOBAL(int, g_nTrackScrollBase, 0x9f240) = 0;
    GLOBAL(int, g_nRenderFarClip, 0xb6e50) = 0x20000;
    *(int *)(g_work.descriptor + 8) = 0x4000;
    ARRAY(int, g_anNitroParams, 0x65a28)[1] = g_seed & 1 ? 0x180 : 0x100;
    for (i = 0; i < 8; ++i) {
        tile = g_work.links[i];
        *(BYTE **)(tile + 0x10) = g_work.links[(i + 1) % 8];
        *(BYTE **)(tile + 0x20) = g_work.links[(i + 7) % 8];
        *(BYTE **)(tile + 0x28) = g_work.descriptor;
        *(int *)(tile + 0xb4) = curve & 0xffffff;
        *(int *)(tile + 0xcc) = -250;
        *(int *)(tile + 0x2c) = 512;
        *(int *)(tile + 0x30) = 256;
        *(int *)(tile + 0xe0) = -500;
        *(int *)(tile + 0xe4) = 1000;
        tile[0x36] = 3;
    }
    for (i = 0; i < 3; ++i) {
        state = g_work.combatSpecs[i];
        for (j = 0; j < 0x210; j += 4) *(int *)(state + j) = (g_seed * 17 + j) % 511;
        state[0x165] = (BYTE)i;
        state[0x18c] = (BYTE)(g_seed % 4);
        state[0x1d0] = (BYTE)(g_seed % 7 - 3);
        state[0x1d1] = (BYTE)((g_seed / 7) % 7 - 3);
        *(int *)(state + 0x194) = g_seed % 3 ? 0x12345 : -64000;
        *(int *)(state + 0x198) = g_seed % 7 ? 0x4000 : 0x4000 + (0x3c0 << 8);
        *(int *)(state + 0x19c) = g_seed % 3 ? 100 : -100;
        *(int *)(state + 0x1a4) = 150;
        *(int *)(state + 0x1a0) = 0;
        *(BYTE **)(state + 0x168) = g_work.bikes[9];
    }
    g_work.combatCel[1] = 0;
    for (i = 0; i < 50; ++i) {
        g_work.frames[i].pFlagList = g_work.combatCel;
        g_work.frames[i].bTicks = 5;
        g_work.frames[i].bTransition = 2;
    }
    for (i = 0; i < 17; ++i) {
        bike = g_work.bikes[i];
        rider = g_work.riders[i];
        *(BYTE **)bike = i == 16 ? 0 : g_work.bikes[i + 1];
        *(BYTE **)(bike + 4) = i ? g_work.bikes[i - 1] : 0;
        *(BYTE **)rider = i == 16 ? 0 : g_work.riders[i + 1];
        *(BYTE **)(rider + 4) = i ? g_work.riders[i - 1] : 0;
        *(BYTE **)(bike + 0x2c) = *(BYTE **)(rider + 0x2c) = g_work.links[i % 8];
        *(int *)(bike + 0x1c) = *(int *)(rider + 0x1c) = 0x4000 + (i - 8) * deltas[(g_seed / 3) % COUNT(deltas)];
        *(int *)(bike + 0x28) = *(int *)(rider + 0x28) = (i - 8) * ((g_seed / 5) % 5) * 8192;
        *(int *)(bike + 0xec) = *(int *)(rider + 0xec) = speeds[(g_seed / 7 + i) % COUNT(speeds)];
        *(int *)(bike + 0x108) = *(int *)(rider + 0x108) = speeds[(g_seed / 13 + i) % COUNT(speeds)];
        *(int *)(bike + 0xc4) = 4;
        *(int *)(rider + 0xc4) = 8;
        *(int *)(bike + 0x18) = g_seed % 17 - 8;
        *(int *)(bike + 0x23c) = 0;
        *(int *)(bike + 0x1d0) = 65536;
        *(int *)(bike + 0x240) = g_seed % 257 - 128;
        *(int *)(bike + 0x260) = 32768;
        *(int *)(bike + 0x264) = 500;
        *(int *)(bike + 0x268) = 600;
        *(int *)(bike + 0x27c) = -20000;
        *(int *)(bike + 0x280) = -500;
        *(int *)(bike + 0x284) = 1000;
        *(int *)(bike + 0x288) = g_seed % 101 - 50;
        *(int *)(bike + 0x2b0) = 32;
        *(int *)(bike + 0x29c) = 30000;
        *(int *)(bike + 0x2a8) = 100;
        *(int *)(bike + 0x2ac) = 50;
        *(int *)(bike + 0x60) = g_seed % 31 - 15;
        *(int *)(bike + 0x160) = g_seed & 1;
        bike[0x164] = (BYTE)(g_seed / 17);
        bike[0xc0] = (BYTE)((g_seed / 19) & 0x30);
        bike[0x244] = (BYTE)((g_seed / 23) & 1);
        *(int *)(bike + 0x324) = (g_seed / 29) % 4 - 1;
        *(int *)(bike + 0x2f4) = (g_seed / 31) % 4;
        *(int *)(bike + 0x178) = g_seed % 2 ? 640 : 0;
        *(int *)(bike + 0x2f0) = 30000;
        *(int *)(bike + 0x188) = 1;
        *(int *)(g_work.stats[i] + 0x30) = 400;
        *(int *)(g_work.stats[i] + 0x34) = 60000;
        *(int *)(g_work.stats[i] + 0x38) = 50000;
        *(int *)(g_work.stats[i] + 0x3c) = 40000;
        *(BYTE **)(rider + 0x1d8) = g_work.combatSpecs[i % 3];
        *(int *)(rider + 0x1c8) = *(int *)(rider + 0x1d4) = (g_seed / 37) % 4;
        *(DWORD *)(rider + 0x1cc) = *(DWORD *)(rider + 0x1d0) = 0xffffffff;
        channel = (AnimChannel *)(rider + 0x70);
        channel->ppSequences = g_work.sequences;
        channel->bSeq = (BYTE)(g_seed % 3 ? 2 : 10);
        channel->bFrame = (signed char)(g_seed % 4);
        channel->pFrame = g_work.frames + channel->bSeq;
        ((AnimChannel *)(bike + 0x70))->ppSequences = g_work.sequences;
    }
    GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = g_seed % 3 ? 0 : g_work.bikes[8];
    GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = g_seed % 5 ? g_work.bikes[0] : g_work.bikes[8];
    ARRAY(signed char, g_abNetworkRacerOwner, 0xc4fb0)[8] = (signed char)(g_seed % 3 - 1);
    return g_work.bikes[8];
}

static void TestAvoidanceHelpers(void)
{
    typedef BYTE *(__fastcall *FindFn)(struct Entity *, struct Entity *, DWORD, DWORD, int, int, int, int *);
    typedef int (__fastcall *WidthFn)(BYTE *);
    typedef int (__fastcall *AngleFn)(const int *, const int *);
    static const int widths[] = {INT_MIN, -1, 0, 1, 0x1000, 0xc000, INT_MAX};
    static const int limits[] = {-1, 0, 1, 36, 37, 74, 75, 150, INT_MAX};
    static const int tags[] = {0, 1, 2, 3, 4, 8, 16, 32, 63, -1};
    int scenario, time, found = 0, unchanged = 0;
    BYTE *bike, *target;

    g_label = "real obstacle search, strict lateral overlap, zero relative speed and signed heading";
    for (scenario = 0; scenario < 16384; ++scenario) for (g_side = 0; g_side < 2; ++g_side) {
        g_seed = scenario;
        Reset();
        bike = SetupAISteering();
        *(int *)(bike + 0xc4) = tags[scenario % COUNT(tags)];
        g_result[0] = FN(0x4a110, GetEntityAvoidanceWidth, WidthFn)(bike);
        target = g_work.bikes[(scenario / 3) % 17];
        g_result[5] = FN(0x49fe0, CalculateBearingToward, AngleFn)((int *)(bike + 0x1c), (int *)(target + 0x1c));
        time = 0x12345678;
        __try {
            g_result[7] = (DWORD)FN(0x49e90, FindSoonestEntityInPath, FindFn)((struct Entity *)bike,
                (struct Entity *)(scenario & 1 ? g_work.bikes[9] : g_work.riders[8]), 0x3f, (scenario / 5) % 4,
                limits[(scenario / 7) % COUNT(limits)], scenario & 2 ? 2400 : -1,
                widths[(scenario / 11) % COUNT(widths)], &time);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_result[6] = GetExceptionCode();
        }
        Check(!g_result[6] || g_result[6] == EXCEPTION_INT_OVERFLOW || g_result[6] == EXCEPTION_INT_DIVIDE_BY_ZERO,
              "Invalid obstacle-search fixture");
        g_work.impulses[0][0] = time;
        if (g_side) { if (g_result[7]) ++found; if (time == 0x12345678) ++unchanged; }
        Compare();
    }
    Check(found && unchanged, "Obstacle search missed found or unchanged-output path");
    printf("Obstacle search: %d candidates, %d untouched time outputs\n", found, unchanged);
}

static void TestAISteering(void)
{
    typedef char (__fastcall *AvoidFn)(BYTE *);
    static const DWORD addresses[] = {0x8e40, 0x90a0, 0x9f70, 0x9000, 0x92d0, 0x9ca0, 0xa4f0, 0xa560, 0xa5b0, 0x9460, 0x8e30, 0xac60};
    static const BikeFn functions[] = {0, SetCorneringTargets, DriveRacerToTargets, HandleRacerStateCruise,
        HandleRacerStateAhead, HandleRacerStateCombatFollow, HandleRacerStateBlock, HandleRacerStateChaseMaxSpeed,
        HandleRacerStateChaseKeepSpeed, UpdateRacerAttackLaunch, HandleRacerStateIdleNop, HandleRacerStateThrownNop};
    int scenario, fn, step, avoided = 0, clear = 0, faults = 0, attack = 0;
    BYTE *bike, *state;

    g_label = "AI handlers with real search, curve, lean, drive, pursuit, random and combat chains";
    for (scenario = 0; scenario < 4096; ++scenario) for (fn = 0; fn < COUNT(addresses); ++fn) {
        for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            g_stage = fn;
            Reset();
            bike = SetupAISteering();
            state = *(BYTE **)(g_work.riders[8] + 0x1d8);
            if ((fn == 5 || fn == 9) && scenario % 4 == 0) *(BYTE **)(state + 0x168) = 0;
            for (step = 0; step < 2; ++step) {
                __try {
                    if (!fn) g_result[0] = (BYTE)FN(0x8e40, SetObstacleAvoidanceTargets, AvoidFn)(bike);
                    else FN(addresses[fn], functions[fn], BikeFn)(bike);
                } __except (EXCEPTION_EXECUTE_HANDLER) {
                    g_result[6] = GetExceptionCode();
                    break;
                }
            }
            Check(!g_result[6] || g_result[6] == EXCEPTION_INT_DIVIDE_BY_ZERO || g_result[6] == EXCEPTION_INT_OVERFLOW,
                  "Invalid steering fixture");
            g_result[7] = rand();
            if (g_side) {
                if (!fn) { if (g_result[0]) ++avoided; else ++clear; }
                if (g_result[6]) ++faults;
                if (fn == 9 && g_work.riders[8][0x80] != (BYTE)(g_seed % 3 ? 2 : 10)) ++attack;
            }
            Compare();
        }
    }
    Check(avoided && clear && faults && attack, "AI steering missed avoidance, clear, fault or attack path");
    printf("AI steering: %d avoidance, %d clear, %d matched arithmetic faults, %d attack animations\n", avoided, clear, faults, attack);
}

static void TestContactCallbacks(void)
{
    static const int types[] = {1, 2, 4, 8, 16, 32, 0x40};
    static const int speeds[] = {INT_MIN, -30001, -2001, -1001, -1, 0, 9, 10, 299, 300,
                                 499, 500, 1000, 1001, 1699, 1700, 1701, 2000, 2001, 6000, 6001, 30001, INT_MAX};
    static const int heights[] = {-1, 0, 1, 8191, 8192, 10239, 10240, 20480, 20481};
    static const int impulses[] = {INT_MIN, -65537, -6001, -1001, -256, -1, 0, 1, 256, 1001, 6001, 65537, INT_MAX};
    int scenario, rider, repeat, step, slot, events = 0, throws = 0, faults = 0, roads = 0;
    BYTE *entity, *bike, *other;
    int before;
    g_label = "complete bike/rider collision callbacks with real impact, animation, movement and event callees";
    for (scenario = 0; scenario < 16384; ++scenario) for (rider = 0; rider < 2; ++rider) {
        for (repeat = 1; repeat <= 2; ++repeat) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = scenario;
            Reset();
            slot = scenario & 15;
            entity = SetupBounds(scenario, rider ? 8 : 4);
            bike = g_work.bikes[slot];
            other = scenario % 5 == 0 ? (rider ? bike : g_work.riders[slot]) : g_work.bikes[(slot + 1) & 15];
            *(BYTE **)(entity + 0x1a0) = other;
            *(int *)(other + 0xc4) = types[(scenario / 3) % COUNT(types)];
            *(int *)(other + 0xec) = speeds[(scenario / 5) % COUNT(speeds)];
            *(int *)(other + 0x108) = speeds[(scenario / 7) % COUNT(speeds)];
            *(int *)(other + 0x20) = scenario % 2;
            *(int *)(other + 0x28) = scenario % 3 == 0 ? *(int *)(entity + 0x28) :
                *(int *)(entity + 0x28) + (scenario & 16 ? -1000 : 1000);
            *(int *)(other + 0x174) = (scenario % 257) * 256 - 1;
            *(int *)(other + 0x17c) = heights[(scenario / 11) % COUNT(heights)];
            *(int *)(other + 0x1e8) = (scenario / 13) % 4;
            *(BYTE **)(other + 0x124) = g_work.overlap;
            g_work.overlap[0] = (BYTE)((scenario / 17) % 50);
            g_work.overlap[2] = (BYTE)((scenario / 19) % 14);
            *(int *)(bike + 0x2f4) = (scenario / 23) % 4 - 1;
            *(int *)(bike + 0x18) = scenario % 7 - 2;
            *(int *)(entity + 0x18) = scenario % 7 - 2;
            *(int *)(entity + 0xec) = speeds[(scenario / 29) % COUNT(speeds)];
            *(int *)(entity + 0xf0) = impulses[(scenario / 31) % COUNT(impulses)];
            *(int *)(entity + 0xf4) = speeds[(scenario / 37) % COUNT(speeds)];
            *(int *)(entity + 0x180) = (scenario / 41) % 513 - 256;
            *(int *)(entity + 0x184) = impulses[(scenario / 43) % COUNT(impulses)];
            *(int *)(entity + 0x188) = impulses[(scenario / 47) % COUNT(impulses)];
            *(int *)(entity + 0x18c) = impulses[(scenario / 53) % COUNT(impulses)];
            entity[0x19c] = (BYTE)((scenario / 59) % 4 * 32);
            *(int *)(entity + 0x288) = impulses[(scenario / 61) % COUNT(impulses)];
            g_work.riders[slot][0x80] = (BYTE)((scenario / 67) % 50);
            *(int *)(g_work.riders[slot] + 0x1ec) = scenario & 128 ? *(int *)(bike + 0x1c) >> 8 : -1;
            GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = scenario & 256 ? bike : g_work.bikes[(slot + 2) & 15];
            GLOBAL(DWORD, g_dwGameMode, 0x753b0) = scenario & 512 ? 3 : 1;
            GLOBAL(int, g_dwFixedRandomSeed, 0x9bce8) = impulses[(scenario / 71) % COUNT(impulses)];
            srand(scenario + 71);
            before = GLOBAL(int, g_dwAudioQueueCount, 0x6d984);
            for (step = 0; step < repeat; ++step) {
                __try {
                    if (rider) FN(0x046b0, HandleRiderCollisionResponse, BikeFn)(entity);
                    else FN(0x049c0, HandleBikeCollisionResponse, BikeFn)(entity);
                } __except (PhysicsException(GetExceptionInformation())) { g_result[0] = GetExceptionCode(); break; }
            }
            g_result[5] = rand();
            Check(!g_result[0] || g_result[0] == EXCEPTION_INT_DIVIDE_BY_ZERO || g_result[0] == EXCEPTION_INT_OVERFLOW,
                  "Unexpected contact callback fault");
            if (g_side) {
                if (g_result[0]) ++faults;
                if (*(int *)(bike + 0x2f4) == 1 && (scenario / 23) % 4 - 1 != 1) ++throws;
                if (GLOBAL(int, g_dwAudioQueueCount, 0x6d984) != before) ++events;
                if (g_work.riders[slot][0x1e9] == 1) ++roads;
            }
            Compare();
        }
    }
    Check(events && throws && roads, "Contact fixtures missed an event, ejection or road-animation path");
    printf("Contact callbacks: %d event prefixes, %d ejections, %d road-animation prefixes, %d matched arithmetic faults\n",
           events, throws, roads, faults);
}

static void TestRiderWorldEdge(void)
{
    typedef void (__fastcall *EdgeFn)(BYTE *, char);
    static const int positions[] = {INT_MIN, -0xc8001, -0xc8000, -0xc7fff, -1, 0, 1, 0xc7fff, 0xc8000, 0xc8001, INT_MAX};
    int ready, reason, position;
    g_label = "rider leave-world reason and ready-byte edge clamps";
    for (ready = 0; ready < 3; ++ready) for (reason = 0; reason < 256; ++reason) {
        for (position = 0; position < COUNT(positions); ++position) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = ready * 256 + reason;
            Reset();
            g_work.bikes[1][0x300] = ready == 2 ? 0xff : (BYTE)ready;
            *(int *)(g_work.riders[1] + 0x28) = positions[position];
            FN(0x06b40, ClampRiderToWorldEdge, EdgeFn)(g_work.riders[1], (char)reason);
            Compare();
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: STATEINPROBE retail.exe");
    setvbuf(stdout, 0, _IONBF, 0);
    g_image = MapRetail(argv[1]);
    Check(!memcmp(g_image + 0x64430, g_anRiderAnimMap, sizeof(g_anRiderAnimMap)), "Fallback image values differ");
    Check(!memcmp(g_image + 0x76af8, g_abFloorLog2, sizeof(g_abFloorLog2)), "Shift image table differs");
    Check(*(int *)(g_image + 0x643e0) == g_BikeCollisionShape.nHalfWidth && *(int *)(g_image + 0x643e4) == g_BikeCollisionShape.nHalfLength &&
          *(int *)(g_image + 0x643e8) == g_BikeCollisionShape.nHalfHeight, "Reset image constants differ");
    *(void **)(g_image + 0xca698) = EnterCriticalSection;
    *(void **)(g_image + 0xca69c) = LeaveCriticalSection;
    InitializeCriticalSection(&g_RaceSyncLock);
    InitializeCriticalSection((CRITICAL_SECTION *)(g_image + 0xb88c0));
    g_image[0x55eb0] = 0xe9;
    *(DWORD *)(g_image + 0x55eb1) = (DWORD)rand - (DWORD)(g_image + 0x55eb5);
    FlushInstructionCache(GetCurrentProcess(), g_image + 0x55eb0, 5);
    Equal(g_image + 0x65a28, g_anNitroParams, sizeof(g_anNitroParams), 0x00465a28);
    TestRacePosition();
    TestReadyState();
    TestBikeLeaveWorld();
    TestNitro();
    TestMountState();
    TestDriveRamps();
    TestAvoidanceHelpers();
    TestAISteering();
    TestRemountReset();
    TestCopOwnershipRelease();
    TestFallenRiderControl();
    TestNetworkPrediction();
    TestBikeLean();
    TestNetworkPositions();
    TestEjectionReplay();
    TestBikeControl();
    TestCombatInteraction();
    TestKnockback();
    TestHistory();
    TestHistorySequence();
    TestReceiveHelpers();
    TestAnimation();
    TestBikeSync();
    TestBikeReset();
    TestOwnerPackets();
    TestOwnerQueries();
    TestOwnerDirty();
    TestOwnerInput();
    TestOwnershipSnapshots();
    Check(*(int *)(g_image + 0x643f8) == g_ThrownBikeCollisionShape.nHalfWidth && *(int *)(g_image + 0x643fc) == g_ThrownBikeCollisionShape.nHalfLength &&
          *(int *)(g_image + 0x64400) == g_ThrownBikeCollisionShape.nHalfHeight && *(int *)(g_image + 0x6dcd8) == DAT_0046dcd8,
          "Ejection/contact image constants differ");
    TestDamagePackets();
    TestDamage();
    TestEjectionAndImpact();
    TestOutcomes();
    TestVerticalAcceleration();
    Check(!memcmp(g_image + 0x75768, g_anQuarterSine, sizeof(g_anQuarterSine)) &&
          !memcmp(g_image + 0x6dce4, g_abSurfaceZoneDrag, sizeof(g_abSurfaceZoneDrag)), "Physics image tables differ");
    g_image[0x30530] = 0xe9;
    *(DWORD *)(g_image + 0x30531) = (DWORD)RouteNetworkMessage - (DWORD)(g_image + 0x30535);
    FlushInstructionCache(GetCurrentProcess(), g_image + 0x30530, 5);
    TestBounds();
    TestPhysicsSim();
    TestContactCallbacks();
    TestRiderWorldEdge();
    Check(g_boundaryHits[0] && g_boundaryHits[1] && g_boundaryHits[3] && g_boundaryHits[5] &&
          g_boundaryEjections && g_boundaryRewinds, "Missing boundary path coverage");
    Check(g_simKinds[0] && g_simKinds[1] && g_simKinds[2] && g_simKinds[3], "Missing physics entity kind");
    printf("Boundary coverage: hits %d/%d/%d/%d/%d/%d, ejections %d, rewinds %d; physics kinds %d/%d/%d/%d\n",
           g_boundaryHits[0], g_boundaryHits[1], g_boundaryHits[2], g_boundaryHits[3], g_boundaryHits[4], g_boundaryHits[5],
           g_boundaryEjections, g_boundaryRewinds, g_simKinds[0], g_simKinds[1], g_simKinds[2], g_simKinds[3]);
    DeleteCriticalSection((CRITICAL_SECTION *)(g_image + 0xb88c0));
    DeleteCriticalSection(&g_RaceSyncLock);
    VirtualFree(g_image, 0, MEM_RELEASE);
    Check(g_ejectedPrefixes && g_verticalFaults && g_verticalEjections && g_verticalOutcomes, "Missing impact-chain path coverage");
    printf("Impact coverage: %d ejected prefixes; acceleration %d matched arithmetic faults, %d ejections, %d race outcomes\n",
           g_ejectedPrefixes, g_verticalFaults, g_verticalEjections, g_verticalOutcomes);
    printf("PASS: %d paired receive-state cases; real animation, damage, ejection, acceleration, road-distance and lock chains\n", g_cases);
    return 0;
}
