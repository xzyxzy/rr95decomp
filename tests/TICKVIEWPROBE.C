#include "RETAIL.H"
#include "../src/RACEWIRE.H"
#include "../src/OBJPOOL.H"
#include "../src/CAMERAFRAME.H"

struct Racer *g_pPlayerRacer;
DWORD g_dwFrameCounter;
ObjList *g_pEntityList;
int g_anCameraFrame[10],g_anRenderCameraSnapshot[10],g_nLastCameraZ,g_nVisibleEntityCount;
extern int g_nTwoTickCountdown,g_nThreeTickCountdown;
extern BYTE *g_apVisibleEntities[50];
void ProcessGameTick(void);
void UpdateRenderList(void);
void __fastcall ProcessActiveEntities(int);
void UpdateCameraTarget(void);
void FindNearestRacers(void);
// OBJSCHED.C's outside references, which these cases never reach.
struct RacerTable g_apRacers;
BYTE g_bDemoMode;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
BYTE g_bPlayerFinishOrder, g_bPlayerFinishPlace;
int g_nMaxRacerCount;
int g_nRaceEndDelay;
int g_nGameRaceState;
int g_nTrackPosition, g_nRenderFarClip, g_nTrackScrollBase;
struct Racer *g_pCopRacer;
char **g_pLocaleStrings;
struct Rider *g_pNearestRider;
BYTE *g_pSegmentTable[128];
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
static BYTE g_player[0x32c],g_rider[0x32c],g_tiles[2][0x200],g_nodes[66][0x32c];
static ObjList g_list;
static DWORD g_trace[2][128][3],g_count[2],g_state[2][78];
static BYTE g_saved[2][sizeof(g_nodes)];
static int g_side,g_test;
#define ACTIVE(t,s,a) (*(t *)(g_side?(void *)&(s):(void *)(g_retail+(a)-0x400000)))
static DWORD *Log(int kind)
{
    DWORD *p;
    if(g_count[g_side]>=128) Fail("Tick trace overflow");
    p=g_trace[g_side][g_count[g_side]++];p[0]=kind;return p;
}
void DrainMafBankRequestRing(void) {Log(1);}
static void __fastcall TraceProcessActiveEntities(int bands)
{
    Log(2)[1]=bands;
    if(g_test&0x8000) *(DWORD *)(g_rider+0x10)=g_dwFrameCounter;
}
static void TraceUpdateCameraTarget(void)
{
    Log(3);ACTIVE(int,g_nCameraZ,0x4b7ef4)+=g_test%257-128;
}
void __fastcall AdvanceCameraTrack(int distance)
{
    DWORD *p=Log(4);p[1]=distance;p[2]=ACTIVE(int,g_nLastCameraZ,0x4b7f08);
    if(g_test&1) ACTIVE(int,g_nLastCameraZ,0x4b7f08)+=distance/2;
    if(g_test&2) ++ACTIVE(int,g_nCameraZ,0x4b7ef4);
}
void __fastcall UpdateTrafficSpawnTimers(int distance)
{
    Log(5)[1]=distance;
    if(g_test&4) ++ACTIVE(int,g_nLastCameraZ,0x4b7f08);
}
static void TraceFindNearestRacers(void)
{
    DWORD *p=Log(6);p[1]=ACTIVE(int,g_nVisibleEntityCount,0x46dcc4);p[2]=ACTIVE(int,g_nRenderSkyPan,0x4bc7e8);
}
static void Patch(DWORD a,void *f)
{
    BYTE *p=g_retail+a-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
// ProcessGameTick and UpdateRenderList reach these three inside OBJSCHED.C, so the C side's entries are redirected too.
static void PatchOwn(void *pfnTarget, void *pfn)
{
    BYTE *p = (BYTE *)pfnTarget;
    DWORD dwProtection;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &dwProtection)) Fail("Cannot redirect a C function");
    p[0] = 0xe9; *(DWORD *)(p + 1) = (DWORD)pfn - (DWORD)(p + 5);
    VirtualProtect(p, 5, dwProtection, &dwProtection);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void Seed(int test)
{
    int i;
    g_test=test;
    memset(g_trace[g_side],0,sizeof(g_trace[g_side]));g_count[g_side]=0;
    memset(g_player,0,sizeof(g_player));memset(g_rider,0,sizeof(g_rider));memset(g_tiles,0,sizeof(g_tiles));
    for(i=0;i<10;++i) {
        g_anCameraFrame[i]=test*71363UL+i*997UL;
        g_anRenderCameraSnapshot[i]=test*43717UL+i*17UL;
    }
    g_nLastCameraZ=*(int *)(g_retail+0xb7f08)=test*65791UL;
    g_nCameraZ=g_nLastCameraZ+(test%2049)-1024;
    g_nRoadScroll=test*0x716723UL;
    memcpy(g_retail+0xb7ee0,g_anCameraFrame,40);memcpy(g_retail+0xbc7d0,g_anRenderCameraSnapshot,40);
    g_nTwoTickCountdown=*(int *)(g_retail+0x75610)=test%7-3;
    g_nThreeTickCountdown=*(int *)(g_retail+0x75614)=test%9-4;
    g_dwFrameCounter=*(DWORD *)(g_retail+0xb7ecc)=test;
    *(BYTE **)(g_retail+0x642d8)=g_player;g_pPlayerRacer=(struct Racer *)g_player;
    *(BYTE **)(g_player+0x2fc)=g_rider;
    g_player[0xc0]=(BYTE)(test&0x10);
    *(DWORD *)(g_rider+0x10)=test&8?g_dwFrameCounter:g_dwFrameCounter-1;
    *(BYTE **)(g_rider+0x13c)=g_tiles[0];*(BYTE **)(g_rider+0x140)=g_tiles[1];
    *(int *)(g_tiles[0]+0xb8)=test*0x7593UL;*(int *)(g_tiles[1]+0xb8)=test*0x3845UL;
    g_nVisibleEntityCount=*(int *)(g_retail+0x6dcc4)=test;
    for(i=0;i<50;++i) g_apVisibleEntities[i]=((BYTE **)(g_retail+0xc3d30))[i]=(BYTE *)(0x87650001UL+i);
}
static void Snapshot(void)
{
    memcpy(g_state[g_side],g_side?(BYTE *)g_anCameraFrame:g_retail+0xb7ee0,40);
    memcpy(g_state[g_side]+10,g_side?(BYTE *)g_anRenderCameraSnapshot:g_retail+0xbc7d0,40);
    g_state[g_side][20]=ACTIVE(int,g_nLastCameraZ,0x4b7f08);
    g_state[g_side][21]=ACTIVE(int,g_nTwoTickCountdown,0x475610);
    g_state[g_side][22]=ACTIVE(int,g_nThreeTickCountdown,0x475614);
    g_state[g_side][23]=ACTIVE(int,g_nVisibleEntityCount,0x46dcc4);
    memcpy(g_state[g_side]+24,g_side?(BYTE *)g_apVisibleEntities:g_retail+0xc3d30,50*4);
    g_state[g_side][75]=g_count[g_side];
    memcpy(g_saved[g_side],g_nodes,sizeof(g_nodes));
}
static void Check(const char *name,int test)
{
    int i;
    if(memcmp(g_state[0],g_state[1],sizeof(g_state[0]))||
       memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))||memcmp(g_saved[0],g_saved[1],sizeof(g_saved[0]))) {
        printf("%s case %d differs\n",name,test);
        for(i=0;i<78;++i) if(g_state[0][i]!=g_state[1][i]) printf("state %d %08lx/%08lx\n",i,g_state[0][i],g_state[1][i]);
        Fail("Tick/view comparison failed");
    }
}
int main(int argc,char **argv)
{
    int test,i,j,count,base;
    if(argc!=2) Fail("Usage: TICKVIEWPROBE retail.exe");
    g_retail=MapRetail(argv[1]);Patch(0x44b0e0,DrainMafBankRequestRing);Patch(0x438170,TraceProcessActiveEntities);
    Patch(0x437c30,TraceUpdateCameraTarget);Patch(0x454120,AdvanceCameraTrack);Patch(0x44dd90,UpdateTrafficSpawnTimers);
    Patch(0x438550,TraceFindNearestRacers);
    PatchOwn(ProcessActiveEntities,TraceProcessActiveEntities);PatchOwn(UpdateCameraTarget,TraceUpdateCameraTarget);PatchOwn(FindNearestRacers,TraceFindNearestRacers);
    for(test=0;test<65536;++test) {
        for(g_side=0;g_side<2;++g_side) {
            Seed(test);
            if(g_side) ProcessGameTick();else ((void (*)(void))(g_retail+0x4b3b0))();
            Snapshot();
        }
        Check("game tick",test);
    }
    for(test=0;test<32768;++test) {
        count=test%65;
        for(g_side=0;g_side<2;++g_side) {
            Seed(test);base=(test%513)-256;g_nCameraZ=*(int *)(g_retail+0xb7ef4)=base;
            for(i=0;i<66;++i) for(j=0;j<0x32c/4;++j) ((DWORD *)g_nodes[i])[j]=test*14731UL+i*31+j;
            for(i=0;i<count+2;++i) {
                *(BYTE **)g_nodes[i]=i==count+1?0:g_nodes[i+1];
                *(BYTE **)(g_nodes[i]+4)=i?g_nodes[i-1]:0;
                *(int *)(g_nodes[i]+0x1c)=base+i*((test/65)%257)-((test/16705)%2)*256;
                *(DWORD *)(g_nodes[i]+0xdc)=test&1?1:((test>>(i%15))&1);
            }
            g_list.pHead=(ObjNode *)g_nodes[0];g_list.pTail=(ObjNode *)g_nodes[count+1];
            g_pEntityList=*(ObjList **)(g_retail+0x6dcc8)=&g_list;
            if(g_side) UpdateRenderList();else ((void (*)(void))(g_retail+0x38450))();
            Snapshot();
        }
        Check("visible list",test);
    }
    printf("Game tick/camera snapshot and visible list: 98304 paired cases passed\n");return 0;
}
