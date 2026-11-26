#include "RETAIL.H"
#include "../src/RACESYNC.H"
#include "../src/TRAFFICCONTROL.H"
#include "../src/LIGHTBUILD.H"
#include "../src/SPRITEQUAD.H"
#include "../src/ANIMCHAN.H"

void __fastcall UpdateTrafficVehicle(BYTE *pEntity);
void __fastcall CalculateRacerSpeed(BYTE *pEntity);
int __fastcall ClassifyRoadSurfaceZone(BYTE *pTile, int nPosition);
struct RoadTile *__fastcall StepTileByDistance(struct RoadTile *, int);
int __fastcall AverageCurveAngle(struct RoadTile *, char);
char __fastcall CheckHazardActorCrossedRoad(BYTE *pActor);
char __fastcall CanHazardActorEnterLane(BYTE *pActor, int nFootprint, int nLaneDelta);
extern signed char g_abSurfaceZoneDrag[4];
extern int g_nRacerAcceleration;
extern signed char g_aTrafficTypeSpeedSign[4];
extern int g_nTrackPosition;
signed char g_bTrafficSpeed;
#include "../src/CAMERAFRAME.H"
int g_anCameraFrame[10];

struct Racer *g_pPlayerRacer, *g_pCopRacer;
BYTE g_bHasJoinedNetwork, g_bIsNetworkHost, g_bCopAnnouncementPending, g_bEntityReleasePending;
DWORD g_dwFrameCounter;
int g_nGameRaceState;
int g_nNetworkTrafficEnabled;
DWORD g_adwTrafficEntityTemplate[26], g_aTrafficTypeTemplateRows[4][6];
void LoadCourseTrafficArt(void) { Fail("Unexpected traffic setup"); }
void ClearTrafficArtSlots(void) { Fail("Unexpected traffic setup"); }
void __fastcall InitializeTrafficVehicleAnim(AnimChannel *pChannel, signed char bType) { Fail("Unexpected traffic spawn"); }
DWORD __fastcall GetTrafficVehicleFlags(char bType) { Fail("Unexpected traffic spawn"); return 0; }
int __fastcall SendTrafficSnapshot(struct TrafficVehicle *pEntity, struct Racer *pRacer) { Fail("Unexpected nearby replication"); return 0; }
void __fastcall SendTrafficLightSnapshot(struct TrafficLight *pEntity, short nFirstId, char bFirstPhase, struct Racer *pRacer) { Fail("Unexpected nearby replication"); }
void __fastcall SendHazardSnapshot(struct HazardActor *pEntity, struct Racer *pRacer) { Fail("Unexpected nearby replication"); }
CRITICAL_SECTION g_RaceSyncLock;
extern RaceSyncPacket g_aRaceSyncStateOutBuf[8], g_aRaceSyncOutList[8];
extern char g_bCopNameIndex;
extern int g_nTrackScrollBase, g_nRenderFarClip;
void __fastcall SendCopAnnouncement(DWORD);
void __fastcall BuildCopAnnouncementPacket(DWORD);
void __fastcall SendRaceStateChange(DWORD, BYTE);

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define FN(rva, fn, type) (g_side ? (type)fn : (type)(g_image + (rva)))
#define GLOBAL(type, name, rva) (*(type *)(g_side ? (BYTE *)&name : g_image + (rva)))
#define ARRAY(type, name, rva) ((type *)(g_side ? (BYTE *)name : g_image + (rva)))
// Production definitions whose header prototypes now live in build-time records.
struct Entity *__fastcall FindEntityOfKindBeside(struct Entity *pEntity, DWORD dwMask, char bPositive);
struct Entity *__fastcall FindEntityOfKindInLane(struct Entity *pEntity, char bLane, DWORD dwDirection, DWORD dwMask, int nRange);
struct Entity *__fastcall FindEntityOfKindToward(struct Entity *pEntity, DWORD dwMask, DWORD dwDirection, int nRange);

typedef void (__fastcall *PacketFn)(DWORD);
typedef void (__fastcall *StateFn)(DWORD, BYTE);
typedef void (__fastcall *EntityFn)(BYTE *);
typedef void (__cdecl *NullFn)(void);
typedef int (__fastcall *PhaseFn)(BYTE *);
typedef char (__fastcall *LaneFn)(BYTE *, DWORD);
typedef struct RoadTile *(__fastcall *FindFn)(int, struct RoadTile *);
typedef struct RoadTile *(__fastcall *StepFn)(struct RoadTile *, int);
typedef int (__fastcall *CurveFn)(struct RoadTile *, char);
typedef int (__fastcall *ZoneFn)(BYTE *, int);
typedef void (__fastcall *HeadingFn)(BYTE *, int, int, int);
typedef void (__fastcall *OffsetFn)(BYTE *, const int *, int, int);
typedef int (__fastcall *GainFn)(const int *, int, int, int, const int *, int, int, int, int, DWORD);
typedef int (__fastcall *DeltaFn)(const int *, const int *, DWORD);
typedef BYTE *(__fastcall *PriorityFn)(BYTE *, DWORD, char);
typedef BYTE *(__fastcall *SearchFn)(BYTE *, DWORD, DWORD, int);
typedef BYTE *(__fastcall *TypeFn)(BYTE *, char, DWORD, DWORD, int);

typedef struct Fixture {
    BYTE player[0x32c], entities[9][0x114], tiles[9][0x164];
    int owners[9][3];
    BYTE motion[0x12c];
    int positions[8];
    BYTE vehicle[0x200], light[0x114], lightOwner[0x110];
    BYTE laneNodes[2][0x34], laneDescriptors[2][0x30], roadDescriptors[9][0x30];
    AnimFrame frames[3][3];
    AnimFrame *sequences[3];
} Fixture;
static Fixture g_work, g_saved;
static BYTE *g_image;
static const char *g_label;
static int g_side, g_case, g_seed, g_sends, g_aliasSend;
static int g_updateActive, g_updateFaults;
static DWORD g_trace[16], g_savedTrace[16], g_result[16], g_savedResult[16];
static BYTE g_packet[24], g_savedPacket[24], g_network[384], g_savedNetwork[384];

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Traffic control %s case=%d seed=%d side=%d\n", g_label, g_case, g_seed, g_side);
        Fail(message);
    }
}

static void Equal(const void *expected, const void *actual, unsigned size, const char *message)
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

void __fastcall RouteNetworkMessage(int nClient, DWORD dwTag, const void *pData, DWORD dwSize)
{
    const BYTE *pBase = ARRAY(BYTE, g_aRaceSyncStateOutBuf, 0xc56c0);
    DWORD kind;
    if ((DWORD)pData - (DWORD)pBase < sizeof(g_aRaceSyncStateOutBuf)) kind = 4;
    else {
        pBase = ARRAY(BYTE, g_aRaceSyncOutList, 0xc4d60);
        Check((DWORD)pData - (DWORD)pBase < sizeof(g_aRaceSyncOutList), "Unexpected outgoing packet pointer");
        kind = 5;
    }
    Check(dwSize == 24, "Wrong announcement length");
    ++g_sends;
    g_trace[0] = nClient;
    g_trace[1] = dwTag;
    g_trace[2] = dwSize;
    g_trace[3] = kind;
    g_trace[4] = ((DWORD)pData - (DWORD)pBase) / 24;
    g_trace[5] = (BYTE)GLOBAL(char, g_bCopNameIndex, 0x642e0);
    memcpy(g_packet, pData, 24);
    if (g_aliasSend) ((BYTE *)pData)[23] ^= 0x17;
}

BYTE IsCopAnnouncementPending(void) { Fail("Unexpected pending-transition query"); return 0; }
ObjList *g_pTrafficLightPool, *g_pTrafficLightSetPool, *g_pEntityList;
WORD g_wNextTrafficLightNumber;
ObjList *__fastcall CreateObjectPool(int nNodeSize, int nCount, ObjList *pList) { Fail("Unexpected light pool"); return 0; }
void __fastcall DestroyObjectPool(ObjList *pPool) { Fail("Unexpected light pool"); }
// OBJSCHED.C's outside references, which these cases never reach.
int g_anRenderCameraSnapshot[10];
struct RacerTable g_apRacers;
BYTE g_bDemoMode;
BYTE g_bPlayerFinishOrder, g_bPlayerFinishPlace;
int g_nMaxRacerCount;
int g_nRaceEndDelay;
char **g_pLocaleStrings;
struct Rider *g_pNearestRider;
BYTE *g_pSegmentTable[128];
ObjNode *__fastcall AcquirePoolNode(ObjList *pPool) { Fail("Unexpected pool node"); return 0; }
void __fastcall ReturnNodeToPool(ObjNode *pNode) { Fail("Unexpected entity release"); }
void __fastcall UnlinkListNode(ObjNode *pNode) { Fail("Unexpected entity unlink"); }
void __fastcall FreeListIfEmpty(ObjList *pList) { Fail("Unexpected list release"); }
ObjList *__fastcall InitializeList(ObjList *pList) { Fail("Unexpected list setup"); return 0; }
void __fastcall InsertSortedListNode(ObjList *pList, ObjNode *pNode, int nKeyOffset, char bAscending) { Fail("Unexpected sorted insert"); }
int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer) { Fail("Unexpected finish distance update"); return 0; }
BYTE __fastcall DetectCollisions(ObjNode **ppHead) { Fail("Unexpected collision scan"); return 0; }
void __fastcall DispatchTileSpriteList(struct TileView *pView, int nMinPos, int nMaxPos) { Fail("Unexpected tile sprites"); }
void __fastcall EmitTileHazards(struct TileView *pView, DWORD dwKinds, int nMinPos, int nMaxPos) { Fail("Unexpected tile hazards"); }
void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal) { Fail("Unexpected race result"); }
void AdjustRacerPacingByPlace(void) { Fail("Unexpected pacing adjustment"); }
int GetRandomInt(void) { Fail("Unexpected light crossing"); return 0; }
char __fastcall BuildAnimTableFromIdList(AnimChunkPair *pChunks, const int *pIds, AnimFrame *pFrames, int nCount) { Fail("Unexpected hazard animation table"); return 0; }
void __fastcall UpdateRacerVerticalMotion(struct Entity *pRacer) { Fail("Unexpected vertical motion"); }
void *__fastcall GetMafLeaf(DWORD dwEntry, DWORD dwTable, DWORD dwLeaf) { Fail("Unexpected hazard art"); return 0; }
char __fastcall IsAttackAnimPlaying(BYTE *pBike) { Fail("Unexpected hazard impact"); return 0; }
void __fastcall LatchForkBranch(int nBranch) { Fail("Unexpected fork latch"); }
void __fastcall QueueAudioEvent(DWORD dwType, const DWORD *pPosition, const DWORD *pVelocity) { Fail("Unexpected hazard voice"); }
void __fastcall SelectRacerAnimFrame(struct Entity *pEntity, struct TileView *pView) { Fail("Unexpected hazard frame"); }
void __fastcall SendForkChoice(struct Racer *pRacer, int nBranch, int nPosition) { Fail("Unexpected fork choice"); }
void __fastcall SpawnCopRacer(BYTE *pTrack, DWORD dwAnnouncement) { Fail("Unexpected cop spawn"); }
void __fastcall ThrowRiderFromBike(struct Racer *pBike, const int *pRiderImpulse, const int *pBikeImpulse, int nReason) { Fail("Unexpected rider ejection"); }
void __fastcall UpdateHazardActor(BYTE *pActor) { Fail("Unexpected hazard update"); }
void __fastcall UpdateRacerSteering(struct Racer *pBike) { Fail("Unexpected racer steering"); }
signed char g_abNetPaceCorrections[16];
signed char g_abNetworkRacerOwner[16];
void *g_pTrafficLightPoleShape, *g_apTrafficLightLampShape[3];
void __fastcall EmitTrackSpriteQuad(struct TileView *pView, struct SpriteState *pSprite, int nScale, int nX, int nY, DWORD dwPosition, char bClip) { Fail("Unexpected light draw"); }

static void Reset(void)
{
    memset(&g_work, 0xa5, sizeof(g_work));
    memset(g_trace, 0, sizeof(g_trace));
    memset(g_result, 0, sizeof(g_result));
    memset(g_packet, 0, sizeof(g_packet));
    memset(ARRAY(BYTE, g_aRaceSyncStateOutBuf, 0xc56c0), 0xa5, sizeof(g_aRaceSyncStateOutBuf));
    memset(ARRAY(BYTE, g_aRaceSyncOutList, 0xc4d60), 0x5a, sizeof(g_aRaceSyncOutList));
    GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = g_work.player;
    GLOBAL(BYTE *, g_pCopRacer, 0x642dc) = 0;
    GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = 0;
    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = 0;
    GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = 12345678;
    GLOBAL(char, g_bCopNameIndex, 0x642e0) = 0;
    GLOBAL(BYTE, g_bEntityReleasePending, 0x977b8) = 0x55;
    GLOBAL(int, g_nTrackScrollBase, 0x9f240) = 0;
    GLOBAL(int, g_nRenderFarClip, 0xb6e50) = 9 * 256;
    g_sends = 0;
}

static void Compare(void)
{
    g_result[8] = g_sends;
    g_result[9] = (BYTE)GLOBAL(char, g_bCopNameIndex, 0x642e0);
    g_result[10] = GLOBAL(BYTE, g_bEntityReleasePending, 0x977b8);
    memcpy(g_network, ARRAY(BYTE, g_aRaceSyncStateOutBuf, 0xc56c0), 192);
    memcpy(g_network + 192, ARRAY(BYTE, g_aRaceSyncOutList, 0xc4d60), 192);
    if (!g_side) {
        memcpy(&g_saved, &g_work, sizeof(g_work));
        memcpy(g_savedTrace, g_trace, sizeof(g_trace));
        memcpy(g_savedResult, g_result, sizeof(g_result));
        memcpy(g_savedPacket, g_packet, sizeof(g_packet));
        memcpy(g_savedNetwork, g_network, sizeof(g_network));
    } else {
        Equal(&g_saved, &g_work, sizeof(g_work), "Traffic fixture differs");
        Equal(g_savedTrace, g_trace, sizeof(g_trace), "Traffic call arguments differ");
        Equal(g_savedResult, g_result, sizeof(g_result), "Traffic result/global differs");
        Equal(g_savedPacket, g_packet, sizeof(g_packet), "Traffic packet snapshot differs");
        Equal(g_savedNetwork, g_network, sizeof(g_network), "Traffic packet storage differs");
        ++g_case;
    }
}

static void TestPackets(void)
{
    static const DWORD values[] = {0, 1, 0x12345678, 0xffffffff};
    int mode, slot, name, value, fn;
    g_label = "cop announcement packets";
    for (mode = 0; mode < 4; ++mode) for (slot = 0; slot < 8; ++slot) {
        for (name = 0; name < 8; ++name) for (value = 0; value < COUNT(values); ++value) {
            for (fn = 0; fn < 3; ++fn) for (g_aliasSend = 0; g_aliasSend < 2; ++g_aliasSend) {
                for (g_side = 0; g_side < 2; ++g_side) {
                    g_seed = mode * 10000 + slot * 1000 + name * 100 + value * 10 + fn;
                    Reset();
                    g_work.player[0x328] = (BYTE)slot;
                    GLOBAL(BYTE, g_bHasJoinedNetwork, 0xc5b00) = (BYTE)(mode & 1);
                    GLOBAL(BYTE, g_bIsNetworkHost, 0xc5af9) = (BYTE)(mode & 2);
                    GLOBAL(char, g_bCopNameIndex, 0x642e0) = (char)name;
                    GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = values[3 - value];
                    if (!mode) GLOBAL(BYTE *, g_pPlayerRacer, 0x642d8) = 0;
                    if (fn == 0) FN(0x31fb0, BuildCopAnnouncementPacket, PacketFn)(values[value]);
                    else if (fn == 1) FN(0x31f70, SendCopAnnouncement, PacketFn)(values[value]);
                    else FN(0x32010, SendRaceStateChange, StateFn)(values[value], (BYTE)(name * 33));
                    Check(g_sends == ((mode && fn) ? 1 : 0), "Unexpected packet send count");
                    Compare();
                }
            }
        }
    }
}

static void TestRetirement(void)
{
    static const DWORD frames[] = {0, 1, 0xfffffff0, 0xffffffff};
    int flags, frame, mode, mask, i;
    g_label = "entity and light retirement";
    for (flags = 0; flags < 256; ++flags) for (frame = 0; frame < COUNT(frames); ++frame) {
        for (mode = 0; mode < 3; ++mode) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = flags;
            Reset();
            GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = frames[frame];
            g_work.entities[0][0xc0] = (BYTE)flags;
            if (mode == 0) FN(0x37be0, ScheduleEntityRetirement, EntityFn)(g_work.entities[0]);
            else if (mode == 1) FN(0x37c10, ScheduleEntityPoolReturn, EntityFn)(g_work.entities[0]);
            else FN(0x1f1e0, HandleTrafficLightDespawnNull, NullFn)();
            Compare();
        }
    }
    for (mask = 0; mask < 16; ++mask) for (mode = 0; mode < 3; ++mode) {
        for (frame = 0; frame < COUNT(frames); ++frame) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = mask * 10 + mode;
            Reset();
            GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) = frames[frame];
            for (i = 0; i < 4; ++i) {
                ((BYTE **)(g_work.entities[0] + 0xec))[i] = mask & (1 << i) ?
                    g_work.entities[mode == 1 ? 0 : mode == 2 ? 1 : i + 1] : 0;
            }
            FN(0x1f1f0, RetireTrafficLightSet, EntityFn)(g_work.entities[0]);
            Compare();
        }
    }
}

static void TestLanes(void)
{
    static const int offsets[] = {-128001, -128000, -64001, -64000, -63999, -257, -256,
                                  -255, -1, 0, 1, 255, 256, 63999, 64000, 64001, 128000, 0x7fffffff, (int)0x80000000};
    static const DWORD flags[] = {0, 1, 2, 3, 4, 5, 7, 0xffffffff, 0x80000000, 0x80000001};
    int offset, flag, center;
    g_label = "signed lane lookup";
    for (offset = 0; offset < COUNT(offsets); ++offset) for (flag = 0; flag < COUNT(flags); ++flag) {
        for (center = -2; center <= 2; ++center) for (g_side = 0; g_side < 2; ++g_side) {
            g_seed = offset * 10 + flag;
            Reset();
            *(BYTE **)(g_work.entities[0] + 0x2c) = g_work.tiles[0];
            *(int *)(g_work.tiles[0] + 0xcc) = center * 250;
            *(DWORD *)(g_work.entities[0] + 0x28) = (DWORD)offsets[offset] + center * 250 * 256;
            g_result[0] = FN(0x4a020, GetEntityLaneIndex, LaneFn)(flags[flag] & 1 ? 0 : g_work.entities[0], flags[flag]);
            Compare();
        }
    }
}

static void TestNavigation(void)
{
    static const int fractions[] = {-255, -1, 0, 1, 127, 255};
    static const int curves[] = {0, 1, -1, 0x7fffff, 0x800000, 0xffffff,
                                0x7fffffff, (int)0x80000000};
    static const char counts[] = {0, 1, 2, 3, 4, 8, 16, -1, -128};
    int base, start, target, fraction, mode, i;
    int nCases = 0, nFaults = 0;
    g_label = "world-Z navigation, distance stepping and signed curvature";
    for (base = -2; base <= 2; ++base) for (start = 0; start < 9; ++start) {
        for (target = -2; target <= 10; ++target) for (fraction = 0; fraction < COUNT(fractions); ++fraction) {
            for (mode = 0; mode < 3; ++mode) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = start * 100 + target * 10 + fraction;
                Reset();
                GLOBAL(int, g_nTrackScrollBase, 0x9f240) = base * 256 + (mode == 1 ? 127 : 0);
                GLOBAL(int, g_nRenderFarClip, 0xb6e50) = (base + 9) * 256 + (mode == 1 ? 127 : 0);
                for (i = 0; i < 9; ++i) {
                    struct RoadTile *pTile = (struct RoadTile *)g_work.tiles[i];
                    pTile->apNext[2] = (struct RoadTile *)g_work.tiles[i == 8 || (mode == 2 && i == 3) ? i : i + 1];
                    pTile->apPrev[2] = (struct RoadTile *)g_work.tiles[i == 0 || (mode == 2 && i == 3) ? i : i - 1];
                    pTile->pSegment = (struct RingSegment *)g_work.owners[i];
                    pTile->nCurveAngle = curves[(i + fraction) % COUNT(curves)];
                    g_work.owners[i][2] = (i + base) * 256 + (mode == 1 ? 127 : 0);
                }
                g_result[0] = (DWORD)FN(0x49990, FindTileAtWorldZ, FindFn)(
                    (target + base) * 256 + fractions[fraction], (struct RoadTile *)g_work.tiles[start]);
                g_result[1] = (DWORD)FN(0x49910, StepTileByDistance, StepFn)(
                    (struct RoadTile *)g_work.tiles[start], (target - start) * 256 + fractions[fraction]);
                // The original IDIV traps for a wrapped INT_MIN sum and count -1.
                __try {
                    g_result[2] = FN(0x49b40, AverageCurveAngle, CurveFn)(
                        mode == 2 && start == 0 ? 0 : (struct RoadTile *)g_work.tiles[start],
                        counts[(target + 2 + fraction) % COUNT(counts)]);
                } __except (GetExceptionCode() == EXCEPTION_INT_OVERFLOW ?
                            EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
                    g_result[3] = GetExceptionCode();
                }
                Compare();
                if (g_side) {
                    ++nCases;
                    if (g_result[3]) ++nFaults;
                }
            }
        }
    }
    printf("Road navigation: %d paired cases, %d matching curvature overflow faults\n", nCases, nFaults);
}

static void TestNearestLight(void)
{
    static const int deltas[] = {-2049, -2048, -481, -480, -479, -1, 0, 1, 479, 480, 481, 2048, 2049};
    int side, ahead, behind, flags, presence, i;
    BYTE *actor;
    g_label = "nearest traffic light";
    for (side = 0; side < 2; ++side) for (ahead = 0; ahead < COUNT(deltas); ++ahead) {
        for (behind = 0; behind < COUNT(deltas); ++behind) for (flags = 0; flags < 8; ++flags) {
            for (presence = 0; presence < 4; ++presence) for (g_side = 0; g_side < 2; ++g_side) {
                g_seed = ahead * 100 + behind * 10 + flags;
                Reset();
                actor = g_work.entities[2];
                for (i = 0; i < 5; ++i) {
                    *(BYTE **)(g_work.entities[i]) = i == 4 ? 0 : g_work.entities[i + 1];
                    *(BYTE **)(g_work.entities[i] + 4) = i == 0 ? 0 : g_work.entities[i - 1];
                    *(BYTE **)(g_work.entities[i] + 0x2c) = g_work.tiles[i];
                    g_work.tiles[i][0x36] = flags & 4 ? (BYTE)(1 << (i & 1)) : 3;
                    *(DWORD *)(g_work.entities[i] + 0xc4) = g_aTrafficLightKindFlags[side ? 2 : 0];
                }
                *(int *)(actor + 0x28) = side ? -64000 : 64000;
                *(int *)(g_work.tiles[2] + 0xcc) = 0;
                g_work.tiles[2][0x37] = (BYTE)(flags << 3);
                *(int *)(actor + 0x1c) = 0x4000;
                *(int *)(g_work.entities[3] + 0x1c) = 0x4000 + deltas[ahead];
                *(int *)(g_work.entities[1] + 0x1c) = 0x4000 + deltas[behind];
                *(int *)(g_work.entities[3] + 0xf0) = 1;
                *(int *)(g_work.entities[1] + 0xf0) = 2;
                if (!(presence & 1)) *(DWORD *)(g_work.entities[3] + 0xc4) = 0;
                if (!(presence & 2)) *(DWORD *)(g_work.entities[1] + 0xc4) = 0;
                g_result[0] = FN(0x415b0, GetNearbyTrafficLightPhase, PhaseFn)(actor);
                Compare();
            }
        }
    }
}

static DWORD Next(DWORD *pSeed)
{
    *pSeed = *pSeed * 1664525UL + 1013904223UL;
    return *pSeed;
}

static int Pick(DWORD *pSeed)
{
    static const int edges[] = {0, 1, -1, 7, -7, 8, -8, 127, -128, 255, -256, 64000, -64000,
                               0x7fffff, 0x800000, 0x7fffffff, (int)0x80000000};
    DWORD value = Next(pSeed);
    return value & 1 ? edges[(value >> 8) % COUNT(edges)] : (int)Next(pSeed);
}

static void TestHeading(void)
{
    static const int aliases[] = {0, 0x14, 0x18, 0x58, 0x5c, 0xe8, 0xec, 0x124};
    DWORD random;
    int i, fn, heading, speed, acceleration;
    const int *offset;

    g_label = "heading and acceleration";
    for (fn = 0; fn < 2; ++fn) for (g_seed = 0; g_seed < 20000; ++g_seed) {
        for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            random = g_seed + 0x12345678;
            for (i = 0; i < sizeof(g_work.motion); i += 4) *(int *)(g_work.motion + i) = Pick(&random);
            for (i = 0; i < COUNT(g_work.positions); ++i) g_work.positions[i] = Pick(&random);
            heading = Pick(&random);
            speed = Pick(&random);
            acceleration = Pick(&random);
            offset = g_seed & 1 ? g_work.positions : (const int *)(g_work.motion + aliases[(g_seed >> 1) % COUNT(aliases)]);
            __try {
                if (fn) FN(0x49880, ApplyTrafficHeadingFromOffset, OffsetFn)(g_work.motion, offset, speed, acceleration);
                else FN(0x498c0, ApplyEntityHeadingAndSpeed, HeadingFn)(g_work.motion, heading, speed, acceleration);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                g_result[0] = GetExceptionCode();
            }
            Compare();
        }
    }
}

static void TestSpeedAdjustment(void)
{
    static const DWORD directions[] = {0, 1, 2, 3, 4, 5, 0xffffffff, 0x80000000};
    DWORD random, direction;
    int i, current, maximum, minimum, targetSpeed, step, range, offset;
    const int *target;

    g_label = "directional distance and speed adjustment";
    for (g_seed = 0; g_seed < 60000; ++g_seed) for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        random = g_seed + 0x87654321;
        for (i = 0; i < COUNT(g_work.positions); ++i) g_work.positions[i] = Pick(&random);
        current = Pick(&random); maximum = Pick(&random); minimum = Pick(&random);
        targetSpeed = Pick(&random); step = Pick(&random); range = Pick(&random); offset = Pick(&random);
        direction = directions[g_seed % COUNT(directions)];
        target = g_work.positions + ((g_seed >> 3) % 5);
        if (g_seed & 0x20) {
            range = (g_seed >> 4) & 255;
            offset = (g_seed & 0x40 ? range : -range) + g_seed % 3 - 1;
            target = g_work.positions;
            maximum = 300; minimum = 0; step = 30; targetSpeed = 100; current = 100;
        }
        g_result[0] = FN(0x49a80, CalculateFollowSpeed, GainFn)(g_work.positions, current, maximum, minimum,
            target, targetSpeed, step, range, offset, direction);
        g_result[1] = FN(0x49c30, GetDistanceToward, DeltaFn)(g_work.positions, target, direction);
        Compare();
    }
}

static void TestDirectionalSearch(void)
{
    static const int steps[] = {0, 1, 16, 63, 127, 128, 129, 255, 256, 257};
    static const int ranges[] = {-1, 0, 1, 127, 128, 129, 255, 256, 257, 2048};
    static const int lanes[] = {-128, -3, -2, -1, 0, 1, 2, 3, 127};
    static const int offsets[] = {-64001, -64000, -63999, -257, -256, -255, -1, 0, 1, 255, 256, 257, 63999, 64000, 64001};
    static const DWORD directions[] = {0, 1, 2, 3, 4, 5, 0x80000000, 0xffffffff};
    DWORD random, mask, direction;
    int i, start, range, step, base, center, lateral;
    char side, lane;
    BYTE *node;

    g_label = "priority, direction and lane searches";
    for (g_seed = 0; g_seed < 30000; ++g_seed) for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        random = g_seed + 0x9e3779b9;
        start = 1 + g_seed % 7;
        step = steps[(g_seed / 7) % COUNT(steps)];
        base = (g_seed & 0x200 ? -256 : 256) + g_seed % 3 - 1;
        range = ranges[(g_seed / 3) % COUNT(ranges)];
        direction = directions[(g_seed / 5) % COUNT(directions)];
        side = (char)(g_seed % 7 < 4 ? g_seed & 1 : g_seed);
        lane = (char)lanes[(g_seed / 11) % COUNT(lanes)];
        mask = g_seed & 0x10 ? (DWORD)(1 << (g_seed % 6)) : 0x3f;
        for (i = 0; i < 9; ++i) {
            node = g_work.entities[i];
            *(BYTE **)node = i == 8 ? 0 : g_work.entities[i + 1];
            *(BYTE **)(node + 4) = i == 0 ? 0 : g_work.entities[i - 1];
            *(BYTE **)(node + 0x2c) = Next(&random) & 0x300 ? g_work.tiles[i] : 0;
            g_work.tiles[i][0x36] = (BYTE)(Next(&random) >> 16);
            if (g_seed & 0x40) g_work.tiles[i][0x36] = 3;
            *(DWORD *)(node + 0xc4) = Next(&random) & 0x3f;
            *(int *)(node + 0x1c) = base + (i - start) * step;
            center = (int)(Next(&random) % 21) - 10;
            lateral = (int)(Next(&random) % 7) - 3;
            *(int *)(g_work.tiles[i] + 0xcc) = center;
            *(int *)(node + 0x28) = center * 256 + lateral * 64000 + offsets[(g_seed + i) % COUNT(offsets)];
            if ((g_seed & 0x180) == 0x180) {
                *(int *)(node + 0x28) = Pick(&random);
                *(int *)(g_work.tiles[i] + 0xcc) = Pick(&random);
            }
            if ((g_seed & 0x380) == 0x280) *(int *)(node + 0x28) = 0;
        }
        node = g_work.entities[start];
        g_result[0] = (DWORD)FN(0x49da0, FindEntityOfKindBeside, PriorityFn)(node, mask, side);
        g_result[1] = (DWORD)FN(0x49e60, FindEntityOfKindToward, SearchFn)(node, mask, direction, range);
        g_result[2] = (DWORD)FN(0x4a070, FindEntityOfKindInLane, TypeFn)(node, lane, direction, mask, range);
        Compare();
    }
}

static void TestLaneBoundaries(void)
{
    static const int offsets[] = {-64001, -64000, -63999, -257, -256, -255, -1, 0, 1, 255, 256, 257, 63999, 64000, 64001};
    static const int expected[] = {-2, -2, -1, -1, -1, -1, -1, 0, 0, 0, 0, 0, 0, 1, 1};
    int i, value, lane, direction, range, candidate;
    BYTE *result;

    g_label = "exact lane multiples and exclusive search range";
    for (value = 0; value < COUNT(offsets); ++value) for (lane = -3; lane <= 3; ++lane) {
        for (direction = 0; direction <= 2; direction += 2) for (range = 1; range <= 2; ++range) {
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                g_seed = value * 100 + lane * 10 + direction + range;
                candidate = direction ? 1 : 3;
                for (i = 0; i < 5; ++i) {
                    *(BYTE **)g_work.entities[i] = i == 4 ? 0 : g_work.entities[i + 1];
                    *(BYTE **)(g_work.entities[i] + 4) = i == 0 ? 0 : g_work.entities[i - 1];
                    *(BYTE **)(g_work.entities[i] + 0x2c) = g_work.tiles[i];
                    *(int *)(g_work.entities[i] + 0x1c) = i - 2;
                    *(DWORD *)(g_work.entities[i] + 0xc4) = i == candidate ? 1 : 0;
                    *(int *)(g_work.tiles[i] + 0xcc) = 0;
                    g_work.tiles[i][0x36] = 3;
                }
                *(int *)(g_work.entities[candidate] + 0x28) = offsets[value];
                result = FN(0x4a070, FindEntityOfKindInLane, TypeFn)(g_work.entities[2], (char)lane, direction, 1, range);
                Check(result == (range == 2 && lane == expected[value] ? g_work.entities[candidate] : 0),
                      "Lane rounding or exclusive search range changed");
                g_result[0] = (DWORD)result;
                Compare();
            }
        }
    }
}

static void TestPriorityTies(void)
{
    int side, presence, i;
    BYTE *result, *expected;

    g_label = "priority ties and raw side byte";
    for (side = 0; side < 256; ++side) for (presence = 0; presence < 4; ++presence) {
        for (g_side = 0; g_side < 2; ++g_side) {
            Reset();
            g_seed = side * 4 + presence;
            for (i = 0; i < 5; ++i) {
                *(BYTE **)g_work.entities[i] = i == 4 ? 0 : g_work.entities[i + 1];
                *(BYTE **)(g_work.entities[i] + 4) = i == 0 ? 0 : g_work.entities[i - 1];
                *(BYTE **)(g_work.entities[i] + 0x2c) = g_work.tiles[i];
                *(int *)(g_work.entities[i] + 0x1c) = i - 2;
                *(DWORD *)(g_work.entities[i] + 0xc4) = 0;
                *(int *)(g_work.entities[i] + 0x28) = i == 2 ? 0 : (side & 1 ? 100 : -100);
                g_work.tiles[i][0x36] = 3;
            }
            *(DWORD *)(g_work.entities[3] + 0xc4) = presence & 1;
            *(DWORD *)(g_work.entities[1] + 0xc4) = (presence >> 1) & 1;
            expected = 0;
            if (side < 2) {
                if (presence == 1 || (presence == 3 && side)) expected = g_work.entities[3];
                else if (presence & 2) expected = g_work.entities[1];
            }
            result = FN(0x49da0, FindEntityOfKindBeside, PriorityFn)(g_work.entities[2], 1, (char)side);
            Check(result == expected, "Priority tie or noncanonical side byte changed");
            g_result[0] = (DWORD)result;
            Compare();
        }
    }
}

static void TestTrafficUpdate(void)
{
    static const int laneCounts[] = {-256, -1, 0, 1, 255, 256, 257, 512, 768, 1024};
    static const int laneValues[] = {-128, -3, -2, -1, 0, 1, 2, 3, 127};
    static const int positions[] = {-2049, -2048, -1281, -1280, -1, 0, 1, 1280, 1281, 2048, 2049, 2560, 2561};
    static const int timers[] = {0, 1, 2, 60, 240, -1, (int)0x80000000, 0x7fffffff};
    DWORD random;
    BYTE *nodes[9], *vehicle;
    AnimChannel *channel;
    int i, j, direction, lane, lightIndex, targetIndex, z, step, frame, frames;

    g_label = "complete traffic update";
    for (g_seed = 0; g_seed < 40000; ++g_seed) for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        random = g_seed + 0x13579bdf;
        direction = g_seed % 4;
        lane = g_seed & 0x20 ? (direction < 2 ? 0 : -1) : laneValues[(g_seed / 4) % COUNT(laneValues)];
        lightIndex = direction == 2 ? 1 : 7;
        targetIndex = direction == 2 ? 2 : 6;
        z = positions[(g_seed / 3) % COUNT(positions)];
        step = (g_seed / 7) % 257;
        frames = 1 + ((g_seed >> 4) & 3);
        vehicle = g_work.vehicle;
        for (i = 0; i < 9; ++i) nodes[i] = i == 4 ? vehicle : (i == lightIndex ? g_work.light : g_work.entities[i]);
        for (i = 0; i < 9; ++i) {
            *(BYTE **)nodes[i] = i == 8 ? 0 : nodes[i + 1];
            *(BYTE **)(nodes[i] + 4) = i == 0 ? 0 : nodes[i - 1];
            *(BYTE **)(nodes[i] + 0x2c) = g_work.tiles[i];
            *(int *)(nodes[i] + 0x1c) = z + (i - 4) * step;
            *(int *)(nodes[i] + 0x28) = (lane * 250 + 125) * 256;
            if (direction & 1) *(int *)(nodes[i] + 0x28) += (i - 4) * 0x1000;
            *(DWORD *)(nodes[i] + 0xc4) = i == targetIndex && (g_seed & 0x10) ? (1 << ((g_seed / 31) % 6)) : 0;
            *(int *)(nodes[i] + 0x108) = (int)(Next(&random) % 15001);
            *(int *)(nodes[i] + 0x10c) = (int)(Next(&random) % 15001) - 7500;
            *(BYTE **)(g_work.tiles[i] + 0x28) = g_work.roadDescriptors[i];
            g_work.roadDescriptors[i][0x1c] = g_seed & 0x100 ? 2 : 0;
            *(int *)(g_work.roadDescriptors[i] + 0x24) = 2000;
            *(int *)(g_work.tiles[i] + 0xcc) = 0;
            *(int *)(g_work.tiles[i] + 0xe0) = -1000;
            *(int *)(g_work.tiles[i] + 0xe4) = 1000;
            *(int *)(g_work.tiles[i] + 0x2c) = laneCounts[(g_seed + i) % COUNT(laneCounts)];
            *(int *)(g_work.tiles[i] + 0x30) = laneCounts[(g_seed + i + 3) % COUNT(laneCounts)];
            g_work.tiles[i][0x36] = g_seed & 0x40 ? 3 : (BYTE)(1 << (i & 1));
            g_work.tiles[i][0x37] = (BYTE)(g_seed & 0x20);
        }
        for (i = 0; i < 2; ++i) {
            *(BYTE **)(g_work.laneNodes[i] + 8) = g_work.laneNodes[1 - i];
            *(BYTE **)(g_work.laneNodes[i] + 0x18) = g_work.laneNodes[1 - i];
            *(BYTE **)(g_work.laneNodes[i] + 0x28) = g_work.laneDescriptors[i];
            *(int *)(g_work.laneDescriptors[i] + 0x2c) = (g_seed / (i + 1)) % 4;
            *(int *)(g_work.laneNodes[i] + 0x2c) = laneCounts[(g_seed / 9 + i) % COUNT(laneCounts)];
            *(int *)(g_work.laneNodes[i] + 0x30) = laneCounts[(g_seed / 11 + i) % COUNT(laneCounts)];
            if (g_seed & 0x80) {
                *(int *)(g_work.laneNodes[i] + 0x2c) = 768;
                *(int *)(g_work.laneNodes[i] + 0x30) = 768;
            }
        }
        *(BYTE **)(vehicle + 0x140) = g_work.laneNodes[0];
        *(DWORD *)(vehicle + 0xc4) = 0x10;
        *(int *)(vehicle + 0x18) = g_seed & 0x200 ? timers[(g_seed / 13) % COUNT(timers)] : 1 + (g_seed / 17) % 4;
        *(int *)(vehicle + 0xec) = g_seed & 0x400 ? Pick(&random) : (g_seed / 19) % 20001;
        *(int *)(vehicle + 0x1c4) = g_seed & 0x800 ? Pick(&random) : 128 + (g_seed / 23) % 385;
        *(int *)(vehicle + 0x1cc) = direction;
        *(int *)(vehicle + 0x1d4) = g_seed & 0x80;
        vehicle[0x1d9] = (BYTE)((g_seed >> 8) & 1);
        vehicle[0x1e8] = (BYTE)lane;
        *(int *)(vehicle + 0x1dc) = (int)(Next(&random) % 2001) - 1000;
        *(int *)(vehicle + 0x174) = 0x4000;
        *(int *)(vehicle + 0x178) = 32;
        *(int *)(vehicle + 0x1f8) = timers[(g_seed / 29) % COUNT(timers)];
        *(BYTE **)(vehicle + 0x1ec) = g_seed & 4 ? g_work.light : 0;
        *(DWORD *)(g_work.light + 0xc4) = g_seed & 8 ? g_aTrafficLightKindFlags[direction] : 0;
        *(BYTE **)(g_work.light + 0xec) = g_work.lightOwner;
        *(int *)(g_work.light + 0xf0) = (g_seed / 37) % 4;
        *(int *)(g_work.lightOwner + 0x108) = z + (g_seed / 41) % 2049 - 1024;
        *(int *)(g_work.lightOwner + 0x10c) = z + (g_seed / 43) % 2049 - 1024;
        GLOBAL(int, g_nTrackPosition, 0xb6e5c) = (g_seed / 47) % 2049 - 1024;
        GLOBAL(int, g_nCameraZ, 0xb7ef4) = (g_seed / 53) % 2049 - 1024;
        GLOBAL(signed char, g_bTrafficSpeed, 0xb7e8c) = (signed char)(g_seed & 0x1000 ? g_seed >> 4 : 80);
        if (g_seed & 0x2000) {
            GLOBAL(int, g_nTrackScrollBase, 0x9f240) = 100000;
            GLOBAL(int, g_nRenderFarClip, 0xb6e50) = 101000;
        }
        channel = (AnimChannel *)(vehicle + 0x70);
        channel->ppSequences = g_work.sequences;
        channel->bSeq = (BYTE)(g_seed % 3);
        channel->bFrame = 0;
        channel->bNextSeq = (BYTE)(g_seed & 0x4000 ? 1 : 0xff);
        channel->dwDeadline = (g_seed & 0x8000) ? (DWORD)-1 : GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc);
        for (i = 0; i < 3; ++i) {
            g_work.sequences[i] = g_work.frames[i];
            for (j = 0; j < 3; ++j) {
                *(int *)&g_work.frames[i][j] = (g_seed >> (i + 1)) & 1 ? -1 : 0;
                g_work.frames[i][j].bTicks = (signed char)(g_seed % 7 - 2);
                g_work.frames[i][j].bTransition = (char)(g_seed & 0x40 ? 0x11 : 2);
                g_work.frames[i][j].pFlagList = g_seed & (1 << (i + 4)) ? 0 : (DWORD *)g_work.player;
            }
        }
        for (frame = 0; frame < frames; ++frame) {
            __try {
                FN(0x4e710, UpdateTrafficVehicle, EntityFn)(vehicle);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                g_result[0] = GetExceptionCode();
                break;
            }
            g_trace[frame * 4] = *(DWORD *)(vehicle + 0xec);
            g_trace[frame * 4 + 1] = *(DWORD *)(vehicle + 0x1dc);
            g_trace[frame * 4 + 2] = vehicle[0x1e8] | (vehicle[0xc0] << 8) | (channel->bSeq << 16);
            g_trace[frame * 4 + 3] = *(DWORD *)(vehicle + 0x1ec);
            GLOBAL(DWORD, g_dwFrameCounter, 0xb7ecc) += (g_seed & 3) + 1;
        }
        Check(!g_result[0] || g_result[0] == EXCEPTION_INT_DIVIDE_BY_ZERO || g_result[0] == EXCEPTION_INT_OVERFLOW,
              "Traffic fixture produced a non-arithmetic fault");
        if (g_side) {
            if (g_result[0]) ++g_updateFaults;
            if (*(DWORD *)(vehicle + 0x1f0) != 0xa5a5a5a5) ++g_updateActive;
        }
        Compare();
    }
    Check(g_updateActive > 0, "Traffic update never passed the retirement gate");
    printf("Traffic update: %d active sequences, %d matching arithmetic faults\n", g_updateActive, g_updateFaults);
}

static void TestSurfaceZones(void)
{
    static const int positions[] = {-201, -200, -199, -149, -148, -147, -101, -100, -99,
                                   99, 100, 101, 147, 148, 149, 199, 200, 201};
    int flags, shape, position, fraction;
    g_label = "surface zone boundaries";
    for (flags = 0; flags < 256; ++flags) for (shape = 0; shape < 8; ++shape) {
        for (position = 0; position < COUNT(positions); ++position) for (fraction = 0; fraction < 2; ++fraction) {
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                g_seed = flags * 1000 + shape * 100 + position * 2 + fraction;
                *(int *)(g_work.tiles[0] + 0xe0) = -100;
                *(int *)(g_work.tiles[0] + 0xe4) = 100;
                *(int *)(g_work.tiles[0] + 0xe8) = -200;
                *(int *)(g_work.tiles[0] + 0xec) = 200;
                g_work.tiles[0][0x37] = (BYTE)flags;
                g_work.tiles[0][0x3c] = (BYTE)shape;
                g_result[0] = FN(0x3a0c0, ClassifyRoadSurfaceZone, ZoneFn)(g_work.tiles[0], positions[position] * 256 + fraction * 255);
                Compare();
            }
        }
    }
}

static void TestRacerSpeed(void)
{
    DWORD random;
    int i;
    BYTE *vehicle;

    g_label = "racer speed, drag and acceleration publication";
    for (g_seed = 0; g_seed < 60000; ++g_seed) for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        random = g_seed + 0x31415926;
        vehicle = g_work.vehicle;
        for (i = 0; i < sizeof(g_work.vehicle); i += 4) *(int *)(vehicle + i) = Pick(&random);
        *(BYTE **)(vehicle + 0x2c) = g_seed & 1 ? g_work.tiles[0] : 0;
        *(int *)(vehicle + 0x160) = g_seed & 1;
        *(int *)(g_work.tiles[0] + 0xe0) = Pick(&random);
        *(int *)(g_work.tiles[0] + 0xe4) = Pick(&random);
        *(int *)(g_work.tiles[0] + 0xe8) = Pick(&random);
        *(int *)(g_work.tiles[0] + 0xec) = Pick(&random);
        g_work.tiles[0][0x37] = (BYTE)(Next(&random) >> 16);
        g_work.tiles[0][0x3c] = (BYTE)(g_seed % 8);
        GLOBAL(int, g_nRacerAcceleration, 0xc3cec) = 0x5a5a5a5a;
        FN(0x390c0, CalculateRacerSpeed, EntityFn)(vehicle);
        g_result[0] = GLOBAL(int, g_nRacerAcceleration, 0xc3cec);
        Compare();
    }
}

static void TestHazardCrossing(void)
{
    static const int edges[] = {0, 1, -1, 2, -2, 127, -128, 255, -256, 0x7fffff,
                               0x800000, 0x7fffffff, (int)0x80000000};
    static const int directions[] = {0, 1, 2, 3, 4, -1, 0x7fffffff, (int)0x80000000};
    typedef char (__fastcall *CrossFn)(BYTE *);
    int a, b, direction, delta, sum;
    BYTE *actor, *tile;

    g_label = "hazard crossing signed midpoint and strict boundary";
    for (a = 0; a < COUNT(edges); ++a) for (b = 0; b < COUNT(edges); ++b) {
        for (direction = 0; direction < COUNT(directions); ++direction) for (delta = -2; delta <= 2; ++delta) {
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset();
                g_seed = a * 1000 + b * 50 + direction * 5 + delta;
                actor = g_work.player;
                tile = g_work.tiles[0];
                *(BYTE **)(actor + 0x2c) = tile;
                *(int *)(actor + 0x1ec) = directions[direction];
                *(int *)(tile + 0xe0) = edges[a];
                *(int *)(tile + 0xe8) = edges[b];
                *(int *)(tile + 0xe4) = edges[(a + 3) % COUNT(edges)];
                *(int *)(tile + 0xec) = edges[(b + 5) % COUNT(edges)];
                sum = directions[direction] == 1 ?
                    (int)(*(DWORD *)(tile + 0xe4) + *(DWORD *)(tile + 0xec)) :
                    (int)(*(DWORD *)(tile + 0xe0) + *(DWORD *)(tile + 0xe8));
                *(DWORD *)(actor + 0x28) = (DWORD)(sum / 2) * 256 + delta;
                g_result[0] = FN(0x414a0, CheckHazardActorCrossedRoad, CrossFn)(actor);
                if (!delta) Check(!g_result[0], "Shoulder midpoint equality counts as crossed");
                Compare();
            }
        }
    }
}

static void TestHazardLaneClearance(void)
{
    static const int deltas[] = {-257, -129, -128, -3, -2, -1, 0, 1, 2, 3, 127, 128, 129, 256,
                                0x7fffffff, (int)0x80000000};
    static const int footprints[] = {0, 1, 0x10, 0x30, 0x4f, 0x80, 0xff, 0x100, -1,
                                    0x7fffffff, (int)0x80000000};
    static const DWORD kinds[] = {0, 4, 0x10, 0x14, 8, 0xffffffff};
    typedef char (__fastcall *ClearFn)(BYTE *, int, int);
    DWORD random;
    int i, lane, delta, footprint, nFound = 0, nEmpty = 0, nFaults = 0, nAllowed = 0, nBlocked = 0;
    char targetLane;
    BYTE *actor, *node, *blocker;

    g_label = "hazard lane clearance with real lane and tree searches";
    for (g_seed = 0; g_seed < 12000; ++g_seed) for (g_side = 0; g_side < 2; ++g_side) {
        Reset();
        random = g_seed + 0x243f6a88;
        actor = g_work.entities[4];
        delta = deltas[(g_seed / 3) % COUNT(deltas)];
        footprint = footprints[(g_seed / 7) % COUNT(footprints)];
        if (g_seed < 2) { delta = 0; footprint = 0x80; }
        lane = (int)((DWORD)(g_seed % 5 - 2) + (DWORD)delta);
        targetLane = (char)lane;
        GLOBAL(signed char, g_bTrafficSpeed, 0xb7e8c) = g_seed < 2 ? -1 : (signed char)g_seed;
        for (i = 0; i < 9; ++i) {
            node = g_work.entities[i];
            *(BYTE **)node = i == 8 ? 0 : g_work.entities[i + 1];
            *(BYTE **)(node + 4) = i == 0 ? 0 : g_work.entities[i - 1];
            *(BYTE **)(node + 0x2c) = g_work.tiles[i];
            *(int *)(g_work.tiles[i] + 0xcc) = 0;
            g_work.tiles[i][0x36] = g_seed & 0x20 ? (BYTE)(1 << (i & 1)) : 3;
            *(DWORD *)(node + 0xc4) = kinds[(g_seed + i) % COUNT(kinds)];
            *(int *)(node + 0x28) = (int)targetLane * 64000 + (targetLane < 0);
            if ((g_seed & 0x18) == 0x18 && i != 4) *(int *)(node + 0x28) = Pick(&random);
            *(int *)(node + 0x1c) = 0x4000 + (i - 4) * (g_seed % 4 ? 128 : 1);
            if (g_seed >= 2 && !(g_seed % 17)) *(int *)(node + 0x1c) = Pick(&random);
            *(int *)(node + 0x108) = Pick(&random);
        }
        *(int *)(actor + 0x28) = (g_seed % 5 - 2) * 64000 + (g_seed % 5 < 2);
        blocker = FN(0x4a070, FindEntityOfKindInLane, TypeFn)(actor, targetLane, ((lane < 0) - 1) & 2, 0x14, -1);
        g_result[2] = (DWORD)blocker;
        g_result[3] = (BYTE)GLOBAL(signed char, g_bTrafficSpeed, 0xb7e8c);
        __try {
            g_result[0] = FN(0x41500, CanHazardActorEnterLane, ClearFn)(actor, footprint, delta);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            g_result[1] = GetExceptionCode();
        }
        Check(!g_result[1] || g_result[1] == EXCEPTION_INT_DIVIDE_BY_ZERO || g_result[1] == EXCEPTION_INT_OVERFLOW,
              "Hazard clearance produced a non-arithmetic fault");
        if (!blocker) Check(g_result[0] == 1 && !g_result[1], "Empty lane was rejected or divided by speed");
        if (g_side) {
            if (blocker) ++nFound; else ++nEmpty;
            if (g_result[1]) ++nFaults;
            else if (g_result[0]) ++nAllowed; else ++nBlocked;
        }
        Compare();
    }
    printf("Hazard clearance: %d blockers, %d empty lanes, %d allowed, %d blocked, %d matched arithmetic faults\n",
           nFound, nEmpty, nAllowed, nBlocked, nFaults);
    Check(nFound && nEmpty && nFaults && nAllowed && nBlocked, "Hazard lane coverage missed a branch");
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: TRAFFICCTLPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Equal(g_image + 0x68f00, g_aTrafficLightKindFlags, sizeof(DWORD) * 4, "Traffic kind flags differ from image");
    Equal(g_image + 0x75694, g_aTrafficTypeSpeedSign, 4, "Traffic speed signs differ from image");
    Equal(g_image + 0x6dce4, g_abSurfaceZoneDrag, 4, "Surface drag coefficients differ from image");
    Redirect(0x30530, RouteNetworkMessage);
    TestPackets();
    TestRetirement();
    TestLanes();
    TestNavigation();
    TestNearestLight();
    TestHeading();
    TestSpeedAdjustment();
    TestDirectionalSearch();
    TestLaneBoundaries();
    TestPriorityTies();
    TestTrafficUpdate();
    TestSurfaceZones();
    TestRacerSpeed();
    TestHazardCrossing();
    TestHazardLaneClearance();
    printf("Cop/traffic control: %d paired retail/C cases passed\n", g_case);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
