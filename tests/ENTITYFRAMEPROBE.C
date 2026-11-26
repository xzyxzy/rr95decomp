#include "RETAIL.H"
#include "../src/RACEWIRE.H"
#include "../src/OBJPOOL.H"

struct Racer *g_pPlayerRacer;
struct RacerTable g_apRacers;
ObjList *g_pEntityList;
DWORD g_dwFrameCounter, g_pEntityMidBandCursor, g_pEntityRearBandCursor;
BYTE g_bEntityReleasePending;
int g_nNextPaceFrame, g_nTrackPosition, g_nRenderFarClip, g_nTrackScrollBase;
extern int g_anPaceDeltaAhead[3], g_anPaceDeltaBehind[3];
void ReleaseDeadEntities(void);
void __fastcall SortEntities(ObjNode **ppHead);
void __fastcall UpdateEntity(BYTE *pEntity, int nFrame, char bCull);
void AdjustRacerPacingByPlace(void);
void __fastcall ScheduleEntityPoolReturn(struct Entity *pEntity);
// OBJSCHED.C's outside references, which these cases never reach.
int g_anCameraFrame[10];
int g_anRenderCameraSnapshot[10];
BYTE g_bDemoMode;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
BYTE g_bPlayerFinishOrder, g_bPlayerFinishPlace;
int g_nMaxRacerCount;
int g_nRaceEndDelay;
int g_nGameRaceState;
struct Racer *g_pCopRacer;
char **g_pLocaleStrings;
struct Rider *g_pNearestRider;
BYTE *g_pSegmentTable[128];
int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer) { Fail("Unexpected finish distance update"); return 0; }
BYTE __fastcall DetectCollisions(ObjNode **ppHead) { Fail("Unexpected collision scan"); return 0; }
void __fastcall DispatchTileSpriteList(struct TileView *pView, int nMinPos, int nMaxPos) { Fail("Unexpected tile sprites"); }
void __fastcall EmitTileHazards(struct TileView *pView, DWORD dwKinds, int nMinPos, int nMaxPos) { Fail("Unexpected tile hazards"); }
void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal) { Fail("Unexpected race result"); }
ObjNode *__fastcall AcquirePoolNode(ObjList *pPool) { Fail("Unexpected pool node"); return 0; }
void __fastcall FreeListIfEmpty(ObjList *pList) { Fail("Unexpected list release"); }
int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *pTile, int nLane, int nZ) { Fail("Unexpected surface height"); return 0; }
ObjList *__fastcall InitializeList(ObjList *pList) { Fail("Unexpected list setup"); return 0; }
void __fastcall InsertSortedListNode(ObjList *pList, ObjNode *pNode, int nKeyOffset, char bAscending) { Fail("Unexpected sorted insert"); }

static BYTE *g_retail;
static BYTE g_nodes[34][0x32c], g_riders[16][0x32c], g_specs[16][0x40], g_groups[16][0x40];
static BYTE g_track[0x200], g_segment[0x40];
static BYTE g_nodeCopy[2][34][0x32c];
static DWORD g_state[2][4], g_trace[2][128][4];
static int g_traceCount[2], g_side, g_test;
static ObjList g_list;

static void Trace(int kind, BYTE *p, int reason)
{
    DWORD *out = g_trace[g_side][g_traceCount[g_side]++];
    out[0] = kind; out[1] = (DWORD)p; out[2] = reason; out[3] = *(DWORD *)(p + 12);
}
void __fastcall UnlinkListNode(ObjNode *p)
{
    Trace(0, (BYTE *)p, 0);
    p->pPrev->pNext = p->pNext; p->pNext->pPrev = p->pPrev;
    p->pNext = p->pPrev = 0;
}
void __fastcall ReturnNodeToPool(ObjNode *p)
{
    Trace(1, (BYTE *)p, 0);
    p->pPrev->pNext = p->pNext; p->pNext->pPrev = p->pPrev;
    p->pNext = p->pPrev = 0;
}
static void __fastcall TraceEntityPoolReturn(BYTE *p)
{
    Trace(2, p, 0); p[0xc0] &= ~4;
}
static void __fastcall PreTick(BYTE *p)
{
    Trace(3, p, *(int *)(p + 0x18));
    if (g_test & 0x8000) *(DWORD *)(p + 0xe4) = 0;
}
static void __fastcall Motion(BYTE *p)
{
    Trace(4, p, *(int *)(p + 0x10));
    if (g_test & 0x10000) *(int *)(p + 0x1c) += 257;
}
static void __fastcall Leave(BYTE *p, int reason)
{
    Trace(5, p, reason);
    *(int *)(p + 0x100) += reason + 1;
}
static void Patch(DWORD address, void *pfn)
{
    BYTE *p = g_retail + address - 0x400000;
    p[0] = 0xe9; *(DWORD *)(p + 1) = (DWORD)pfn - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
// UpdateEntity calls ScheduleEntityPoolReturn inside OBJSCHED.C, so the C side's entry is redirected too.
static void PatchOwn(void *pfnTarget, void *pfn)
{
    BYTE *p = (BYTE *)pfnTarget;
    DWORD dwProtection;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &dwProtection)) Fail("Cannot redirect a C function");
    p[0] = 0xe9; *(DWORD *)(p + 1) = (DWORD)pfn - (DWORD)(p + 5);
    VirtualProtect(p, 5, dwProtection, &dwProtection);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void Begin(int test)
{
    g_test = test;
    memset(g_trace[g_side], 0, sizeof(g_trace[g_side])); g_traceCount[g_side] = 0;
    memset(g_nodes, 0, sizeof(g_nodes)); memset(g_riders, 0, sizeof(g_riders));
    memset(g_track, 0, sizeof(g_track)); memset(g_segment, 0, sizeof(g_segment));
    memset(&g_apRacers, 0, sizeof(g_apRacers));
    g_pPlayerRacer = (struct Racer *)g_nodes[0]; *(BYTE **)(g_retail + 0x642d8) = (BYTE *)g_pPlayerRacer;
    *(BYTE **)((BYTE *)g_pPlayerRacer + 0x2fc) = g_riders[0];
}
static void Check(int test, const char *name)
{
    if (memcmp(g_nodeCopy[0], g_nodeCopy[1], sizeof(g_nodeCopy[0])) ||
        memcmp(g_state[0], g_state[1], sizeof(g_state[0])) ||
        g_traceCount[0] != g_traceCount[1] || memcmp(g_trace[0], g_trace[1], sizeof(g_trace[0]))) {
        int i;
        printf("%s case %d differs, trace %d/%d\n", name, test, g_traceCount[0], g_traceCount[1]);
        for (i = 0; i < sizeof(g_nodeCopy[0])/4; ++i) {
            DWORD a = ((DWORD *)g_nodeCopy[0])[i], b = ((DWORD *)g_nodeCopy[1])[i];
            if (a != b) printf("node %d offset %x: %08lx/%08lx\n", i*4/0x32c, i*4%0x32c, a, b);
        }
        for (i = 0; i < 4; ++i) printf("state %d: %08lx/%08lx\n", i, g_state[0][i], g_state[1][i]);
        Fail("Entity frame comparison failed");
    }
}
static void Lists(void)
{
    int test, i, count;
    for (test = 0; test < 32768; ++test) {
        count = test % 32 + 1;
        for (g_side = 0; g_side < 2; ++g_side) {
            Begin(test);
            for (i = 0; i < count + 2; ++i) {
                *(BYTE **)g_nodes[i] = i == count + 1 ? 0 : g_nodes[i + 1];
                *(BYTE **)(g_nodes[i] + 4) = i ? g_nodes[i - 1] : 0;
                *(int *)(g_nodes[i] + 0x1c) = (i * 1771 + test * 571) % 13 - 6;
                g_nodes[i][0xc0] = (BYTE)((test >> (i % 14)) & 15);
            }
            g_list.pHead = (ObjNode *)g_nodes[0]; g_list.pTail = (ObjNode *)g_nodes[count + 1];
            g_pEntityList = &g_list; *(ObjList **)(g_retail + 0x6dcc8) = &g_list;
            g_pEntityMidBandCursor = *(DWORD *)(g_retail + 0xc3cf0) = (DWORD)g_nodes[(test / 32) % (count + 2)];
            g_pEntityRearBandCursor = *(DWORD *)(g_retail + 0xc3d20) = (DWORD)g_nodes[(test / 1024) % (count + 2)];
            g_bEntityReleasePending = *(BYTE *)(g_retail + 0x977b8) = 1;
            if (g_side) {
                SortEntities(&g_list.pHead); ReleaseDeadEntities();
            } else {
                ((void (__fastcall *)(ObjNode **))(g_retail + 0x383e0))(&g_list.pHead);
                ((void (*)(void))(g_retail + 0x37df0))();
            }
            memcpy(g_nodeCopy[g_side], g_nodes, sizeof(g_nodes));
            g_state[g_side][0] = g_side ? g_pEntityMidBandCursor : *(DWORD *)(g_retail + 0xc3cf0);
            g_state[g_side][1] = g_side ? g_pEntityRearBandCursor : *(DWORD *)(g_retail + 0xc3d20);
            g_state[g_side][2] = g_side ? g_bEntityReleasePending : *(BYTE *)(g_retail + 0x977b8);
            g_state[g_side][3] = 0;
        }
        Check(test, "sort/release");
    }
    printf("Entity sorting/release: %d paired cases passed\n", test);
}
static void Tick(void)
{
    static int kinds[] = {0, 1, 4, 8, 12, 16, 20, 32, 64};
    static int heights[] = {-819201, -819200, 0, 819200, 819201};
    static int speeds[] = {-1, 0, 1999, 2000, 2047, 2048, 4095, 4096, 6143, 6144};
    int test, frame;
    BYTE *p;
    for (test = 0; test < 262144; ++test) {
        frame = test & 1 ? 299 : 300;
        for (g_side = 0; g_side < 2; ++g_side) {
            Begin(test); p = test % 3 == 0 ? (BYTE *)g_pPlayerRacer : test % 3 == 1 ? g_riders[0] : g_nodes[1];
            *(DWORD *)(p + 0x10) = test * 98171UL;
            *(int *)(p + 0x14) = test % 9;
            *(int *)(p + 0x1c) = (test % 101 - 50) * 256 + test % 255;
            *(int *)(p + 0x28) = heights[(test / 3) % 5];
            *(BYTE **)(p + 0x2c) = test & 8 ? g_track : 0;
            *(DWORD *)(p + 0xc4) = kinds[(test / 15) % 9];
            *(void **)(p + 0xe0) = test & 0x10 ? PreTick : 0;
            *(void **)(p + 0xe4) = test & 0x20 ? Motion : 0;
            *(void **)(p + 0xe8) = test & 0x40 ? Leave : 0;
            *(int *)(p + 0xec) = speeds[(test / 135) % 10];
            *(int *)(p + 0x108) = test * 31 - 16000;
            *(int *)(p + 0x1cc) = (test / 1350) % 4;
            *(BYTE **)(g_track + 0x10) = test & 0x80 ? g_track : 0;
            *(BYTE **)(g_track + 0x20) = test & 0x100 ? g_track : 0;
            *(BYTE **)(g_track + 0x28) = g_segment;
            *(int *)(g_segment + 8) = test & 0x200 ? *(int *)(p + 0x1c) : -32768;
            g_nTrackPosition = *(int *)(g_retail + 0xb6e5c) = test % 257 - 128;
            g_nRenderFarClip = *(int *)(g_retail + 0xb6e50) = test % 32769 - 8192;
            g_nTrackScrollBase = *(int *)(g_retail + 0x9f240) = test % 16385 - 8192;
            if (g_side) UpdateEntity(p, frame, (char)((test >> 10) & 1));
            else ((void (__fastcall *)(BYTE *, int, char))(g_retail + 0x37e60))(p, frame, (char)((test >> 10) & 1));
            memcpy(g_nodeCopy[g_side], g_nodes, sizeof(g_nodes));
            memcpy(g_nodeCopy[g_side][33], g_riders[0], 0x32c);
            memset(g_state[g_side], 0, sizeof(g_state[g_side]));
        }
        Check(test, "entity tick");
    }
    printf("Entity scheduling/callbacks: %d paired cases passed\n", test);
}
static void Pace(void)
{
    int test, i;
    for (test = 0; test < 65536; ++test) {
        for (g_side = 0; g_side < 2; ++g_side) {
            Begin(test);
            for (i = 0; i < 16; ++i) {
                memset(g_specs[i], 0, sizeof(g_specs[i])); memset(g_groups[i], 0, sizeof(g_groups[i]));
                ((BYTE **)&g_apRacers)[i] = i == 0 || ((test >> i) & 1) ? g_nodes[i] : 0;
                ((BYTE **)&g_apRacers)[16 + i] = g_riders[i];
                *(BYTE **)(g_nodes[i] + 0x304) = g_specs[i];
                *(int *)(g_nodes[i] + 0x314) = (test * 1771UL + i * 731UL) % 33001;
                g_nodes[i][0x300] = (BYTE)((test >> ((i + 7) % 16)) & 1);
                *(BYTE **)(g_specs[i] + 0x10) = g_groups[i];
                *(DWORD *)(g_specs[i] + 4) = (test + i) % 4 * 64;
                *(int *)(g_groups[i] + 0x20) = (test + i) % 3;
                *(BYTE **)(g_riders[i] + 0x1c4) = g_nodes[i];
                *(int *)(g_riders[i] + 0x1fc) = i ? (test + i) % 20 - 1 : test % 16 + 1;
            }
            memcpy(g_retail + 0xc7f70, &g_apRacers, sizeof(g_apRacers));
            g_dwFrameCounter = *(DWORD *)(g_retail + 0xb7ecc) = test & 1 ? test : 0xfffffff0UL;
            g_nNextPaceFrame = *(int *)(g_retail + 0x642e4) = test % 7 ? g_dwFrameCounter : g_dwFrameCounter + 1;
            if (test % 13 == 0) g_pPlayerRacer = 0, *(BYTE **)(g_retail + 0x642d8) = 0;
            if (g_side) AdjustRacerPacingByPlace();
            else ((void (*)(void))(g_retail + 0x7610))();
            memcpy(g_nodeCopy[g_side], g_nodes, sizeof(g_nodes));
            g_state[g_side][0] = g_side ? g_nNextPaceFrame : *(DWORD *)(g_retail + 0x642e4);
            g_state[g_side][1] = g_state[g_side][2] = g_state[g_side][3] = 0;
        }
        Check(test, "race pacing");
    }
    printf("Race pacing: %d paired cases passed\n", test);
}
int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: ENTITYFRAMEPROBE retail.exe");
    g_retail = MapRetail(argv[1]);
    Patch(0x00438a70, UnlinkListNode); Patch(0x00438c20, ReturnNodeToPool); Patch(0x00437c10, TraceEntityPoolReturn);
    PatchOwn(ScheduleEntityPoolReturn, TraceEntityPoolReturn);
    Lists(); Tick(); Pace();
    return 0;
}
