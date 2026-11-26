#include "RETAIL.H"
#include "../src/RACEWIRE.H"
#include "../src/OBJPOOL.H"

struct Racer *g_pPlayerRacer, *g_pCopRacer;
struct RacerTable g_apRacers;
BYTE *g_pSegmentTable[128];
#include "../src/CAMERAFRAME.H"
int g_anCameraFrame[10], g_nRaceEndDelay;
DWORD g_dwCameraLift, g_dwCameraPullback;
struct Rider *g_pNearestRider;
extern int g_nNearestRiderGap;
void UpdateCameraTarget(void);
void FindNearestRacers(void);
// OBJSCHED.C's outside references, which these cases never reach.
int g_anRenderCameraSnapshot[10];
BYTE g_bDemoMode;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
BYTE g_bPlayerFinishOrder, g_bPlayerFinishPlace;
DWORD g_dwFrameCounter;
int g_nMaxRacerCount;
int g_nGameRaceState;
int g_nTrackPosition, g_nRenderFarClip, g_nTrackScrollBase;
char **g_pLocaleStrings;
int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer) { Fail("Unexpected finish distance update"); return 0; }
BYTE __fastcall DetectCollisions(ObjNode **ppHead) { Fail("Unexpected collision scan"); return 0; }
void __fastcall DispatchTileSpriteList(struct TileView *pView, int nMinPos, int nMaxPos) { Fail("Unexpected tile sprites"); }
void __fastcall EmitTileHazards(struct TileView *pView, DWORD dwKinds, int nMinPos, int nMaxPos) { Fail("Unexpected tile hazards"); }
void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal) { Fail("Unexpected race result"); }
void AdjustRacerPacingByPlace(void) { Fail("Unexpected pacing adjustment"); }
ObjNode *__fastcall AcquirePoolNode(ObjList *pPool) { Fail("Unexpected pool node"); return 0; }
void __fastcall ReturnNodeToPool(ObjNode *pNode) { Fail("Unexpected entity release"); }
void __fastcall UnlinkListNode(ObjNode *pNode) { Fail("Unexpected entity unlink"); }
void __fastcall FreeListIfEmpty(ObjList *pList) { Fail("Unexpected list release"); }
int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *pTile, int nLane, int nZ) { Fail("Unexpected surface height"); return 0; }
ObjList *__fastcall InitializeList(ObjList *pList) { Fail("Unexpected list setup"); return 0; }
void __fastcall InsertSortedListNode(ObjList *pList, ObjNode *pNode, int nKeyOffset, char bAscending) { Fail("Unexpected sorted insert"); }

static BYTE *g_retail;
static BYTE g_bikes[16][0x32c], g_riders[16][0x32c], g_tracks[2][0x200];
static int g_segments[128][12];
static int g_state[2][8];
static BYTE *g_racerState[2][32];
static DWORD g_random;

static int RandomValue(void)
{
    g_random = g_random * 1664525UL + 1013904223UL;
    return (int)g_random;
}

static void Seed(int test)
{
    static int edges[] = {0, 1, -1, 15, -15, 16, -16, 255, -255, 256, -256,
                          299, 300, 899, 900, 0x7fffffff, (int)0x80000000};
    int i, j, boundary;

    g_random = test * 7919UL + 17;
    memset(g_bikes, 0, sizeof(g_bikes));
    memset(g_riders, 0, sizeof(g_riders));
    for (i = 0; i < 2; ++i) {
        for (j = 0; j < 128; ++j) ((int *)g_tracks[i])[j] = RandomValue();
    }
    for (i = 0; i < 128; ++i) {
        memset(g_segments[i], 0, sizeof(g_segments[i]));
        g_segments[i][3] = (int)g_tracks[1];
        g_segments[i][5] = test % 35 - 17;
        g_pSegmentTable[i] = (BYTE *)g_segments[i];
        *(BYTE **)(g_retail + 0x9e820 + i * 4) = (BYTE *)g_segments[i];
    }
    for (i = 0; i < 16; ++i) {
        *(BYTE **)(g_bikes[i] + 0x2fc) = g_riders[i];
        *(int *)(g_riders[i] + 0x1f8) = test & 1 ? RandomValue() : (i - (test % 16)) * 256;
        ((BYTE **)&g_apRacers)[i] = i == 0 || ((test >> (i % 16)) & 1) ? g_bikes[i] : 0;
    }
    g_pPlayerRacer = g_bikes[0];
    g_pCopRacer = test & 4 ? g_bikes[15] : 0;
    *(BYTE **)(g_retail + 0x642d8) = (BYTE *)g_pPlayerRacer;
    *(BYTE **)(g_retail + 0x642dc) = (BYTE *)g_pCopRacer;
    memcpy(g_retail + 0xc7f70, &g_apRacers, sizeof(g_apRacers));
    g_bikes[0][0xc0] = (BYTE)(test & 0x10);
    *(BYTE **)(g_riders[0] + 0x2c) = g_tracks[0];
    *(int *)(g_riders[0] + 0x24) = test & 2 ? RandomValue() : test % 401 - 200;
    *(int *)(g_riders[0] + 0x28) = test & 2 ? RandomValue() : test * 713 - 1000000;
    *(int *)(g_riders[0] + 0x138) = RandomValue();
    *(BYTE **)g_tracks[0] = (BYTE *)g_segments[0];
    *(BYTE **)(g_tracks[0] + 0x28) = (BYTE *)g_segments[0];
    g_segments[0][7] = test % 3;
    g_segments[0][11] = (test / 3) % 8;
    g_segments[0][2] = RandomValue();
    boundary = test % 35 - 17;
    *(int *)(g_tracks[0] + 4) = boundary * 256;
    g_nCameraZ = *(int *)(g_retail + 0xb7ef4) = edges[test % 17];
    g_nCameraSpeed = *(int *)(g_retail + 0xb7ee4) = RandomValue();
    g_nCameraX = *(int *)(g_retail + 0xb7ee8) = RandomValue();
    g_nCameraY = *(int *)(g_retail + 0xb7eec) = RandomValue();
    g_dwCameraLift = *(DWORD *)(g_retail + 0xc3e00) = edges[(test / 17) % 17];
    g_dwCameraPullback = *(DWORD *)(g_retail + 0xc3e04) = edges[(test / 289) % 17];
    g_nRaceEndDelay = *(int *)(g_retail + 0x753c4) = test % 3 - 1;
    g_pNearestRider = (struct Rider *)(*(DWORD *)(g_retail + 0xb8a30) = 0x12345678);
    g_nNearestRiderGap = *(int *)(g_retail + 0xb8a34) = 0x23456789;
}

static void Capture(int side)
{
    g_state[side][0] = side ? g_nCameraSpeed : *(int *)(g_retail + 0xb7ee4);
    g_state[side][1] = side ? g_nCameraX : *(int *)(g_retail + 0xb7ee8);
    g_state[side][2] = side ? g_nCameraY : *(int *)(g_retail + 0xb7eec);
    g_state[side][3] = side ? g_nCameraZ : *(int *)(g_retail + 0xb7ef4);
    g_state[side][4] = side ? g_dwCameraLift : *(int *)(g_retail + 0xc3e00);
    g_state[side][5] = side ? g_dwCameraPullback : *(int *)(g_retail + 0xc3e04);
    g_state[side][6] = side ? (int)g_pNearestRider : *(int *)(g_retail + 0xb8a30);
    g_state[side][7] = side ? g_nNearestRiderGap : *(int *)(g_retail + 0xb8a34);
}

int main(int argc, char **argv)
{
    int test, side, i;

    if (argc != 2) Fail("Usage: FRAMEPROBE retail.exe");
    g_retail = MapRetail(argv[1]);
    for (test = 0; test < 131072; ++test) {
        for (side = 0; side < 2; ++side) {
            Seed(test);
            if (side) {
                UpdateCameraTarget();
                FindNearestRacers();
            } else {
                ((void (*)(void))(g_retail + 0x37c30))();
                ((void (*)(void))(g_retail + 0x38550))();
            }
            Capture(side);
            memcpy(g_racerState[side], side ? (void *)&g_apRacers : (void *)(g_retail + 0xc7f70), sizeof(g_apRacers));
        }
        if (memcmp(g_state[0], g_state[1], sizeof(g_state[0])) ||
            memcmp(g_racerState[0], g_racerState[1], sizeof(g_racerState[0]))) {
            printf("Camera/nearest case %d differs\n", test);
            for (i = 0; i < 8; ++i) printf("%d: %08lx / %08lx\n", i, g_state[0][i], g_state[1][i]);
            Fail("Camera/nearest mismatch");
        }
    }
    printf("Frame camera and nearest racers: %d paired retail/C cases passed\n", test);
    return 0;
}
