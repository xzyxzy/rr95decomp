#include "RETAIL.H"
#include "../src/RACEWIRE.H"
#include "../src/OBJPOOL.H"

ObjList *g_pEntityList;
struct Racer *g_pPlayerRacer;
DWORD g_dwFrameCounter,g_pEntityMidBandCursor,g_pEntityRearBandCursor,g_dwEntityBandFrame;
BYTE g_bEntityReleasePending,g_bDemoMode;
int g_nTrackPosition;
extern int g_nFrameTally,g_nLastFrameTally;
void __fastcall ProcessActiveEntities(int);
void ReleaseDeadEntities(void);
void __fastcall UpdateEntity(struct Entity *,int,char);
void __fastcall SortEntities(ObjNode **);
// OBJSCHED.C's outside references, which these cases never reach.
int g_anCameraFrame[10];
int g_anRenderCameraSnapshot[10];
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
BYTE g_bPlayerFinishOrder, g_bPlayerFinishPlace;
int g_nMaxRacerCount;
int g_nRaceEndDelay;
int g_nGameRaceState;
struct Racer *g_pCopRacer;
char **g_pLocaleStrings;
struct Rider *g_pNearestRider;
BYTE *g_pSegmentTable[128];
struct RacerTable g_apRacers;
int g_nRenderFarClip, g_nTrackScrollBase;
int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer) { Fail("Unexpected finish distance update"); return 0; }
void __fastcall DispatchTileSpriteList(struct TileView *pView, int nMinPos, int nMaxPos) { Fail("Unexpected tile sprites"); }
void __fastcall EmitTileHazards(struct TileView *pView, DWORD dwKinds, int nMinPos, int nMaxPos) { Fail("Unexpected tile hazards"); }
void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal) { Fail("Unexpected race result"); }
ObjNode *__fastcall AcquirePoolNode(ObjList *pPool) { Fail("Unexpected pool node"); return 0; }
void __fastcall ReturnNodeToPool(ObjNode *pNode) { Fail("Unexpected entity release"); }
void __fastcall UnlinkListNode(ObjNode *pNode) { Fail("Unexpected entity unlink"); }
void __fastcall FreeListIfEmpty(ObjList *pList) { Fail("Unexpected list release"); }
int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *pTile, int nLane, int nZ) { Fail("Unexpected surface height"); return 0; }
ObjList *__fastcall InitializeList(ObjList *pList) { Fail("Unexpected list setup"); return 0; }
void __fastcall InsertSortedListNode(ObjList *pList, ObjNode *pNode, int nKeyOffset, char bAscending) { Fail("Unexpected sorted insert"); }

static BYTE *g_retail;
static BYTE g_nodes[34][0x32c],g_player[0x32c],g_rider[0x32c];
static BYTE g_saved[2][sizeof(g_nodes)+sizeof(g_player)+sizeof(g_rider)];
static ObjList g_list;
static DWORD g_trace[2][128][4],g_count[2],g_state[2][8];
static int g_side,g_test;
#define ACTIVE(t,s,a) (*(t *)(g_side?(void *)&(s):(void *)(g_retail+(a)-0x400000)))
static DWORD *Log(DWORD kind)
{
    DWORD *p=g_trace[g_side][g_count[g_side]++];p[0]=kind;return p;
}
static void TraceReleaseDeadEntities(void)
{
    Log(1)[1]=ACTIVE(DWORD,g_dwFrameCounter,0x4b7ecc);
    ACTIVE(BYTE,g_bEntityReleasePending,0x4977b8)=0;
    if(g_test&0x8000) ++ACTIVE(DWORD,g_dwFrameCounter,0x4b7ecc);
}
static void __fastcall TraceUpdateEntity(BYTE *p,int frame,char cull)
{
    DWORD *e=Log(2);e[1]=(DWORD)p;e[2]=frame;e[3]=cull;
    *(int *)(p+0x10)=frame;*(int *)(p+12)=frame+1;
    ++ACTIVE(int,g_nFrameTally,0x46dccc);
}
static void __fastcall TraceSortEntities(ObjNode **ppHead)
{
    Log(3)[1]=ppHead==&g_list.pHead;
}
BYTE __fastcall DetectCollisions(ObjNode **ppHead)
{
    Log(4)[1]=ppHead==&g_list.pHead;return (BYTE)(g_test&1);
}
void AdjustRacerPacingByPlace(void) {Log(5);}
static void Patch(DWORD a,void *f)
{
    BYTE *p=g_retail+a-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
// ProcessActiveEntities calls these three inside OBJSCHED.C, so the C side's entries are redirected too.
static void PatchOwn(void *pfnTarget, void *pfn)
{
    BYTE *p = (BYTE *)pfnTarget;
    DWORD dwProtection;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &dwProtection)) Fail("Cannot redirect a C function");
    p[0] = 0xe9; *(DWORD *)(p + 1) = (DWORD)pfn - (DWORD)(p + 5);
    VirtualProtect(p, 5, dwProtection, &dwProtection);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
int main(int argc,char **argv)
{
    static int frames[]={-2147483647-1,-3,-2,-1,0,1,2,3,299,300,2147483647};
    int test,i,count,frame;
    if(argc!=2) Fail("Usage: SCHEDULEPROBE retail.exe");
    g_retail=MapRetail(argv[1]);
    if(g_nFrameTally!=*(int *)(g_retail+0x6dccc)||
       g_nLastFrameTally!=*(int *)(g_retail+0x6dcd0)) Fail("Entity counter image differs");
    Patch(0x437df0,TraceReleaseDeadEntities);Patch(0x437e60,TraceUpdateEntity);
    Patch(0x4383e0,TraceSortEntities);Patch(0x4368f0,DetectCollisions);Patch(0x407610,AdjustRacerPacingByPlace);
    PatchOwn(ReleaseDeadEntities,TraceReleaseDeadEntities);PatchOwn(UpdateEntity,TraceUpdateEntity);PatchOwn(SortEntities,TraceSortEntities);
    for(test=0;test<65536;++test) {
        g_test=test;count=test%33;frame=frames[(test/33)%11];
        for(g_side=0;g_side<2;++g_side) {
            memset(g_trace[g_side],0,sizeof(g_trace[g_side]));g_count[g_side]=0;
            memset(g_nodes,0,sizeof(g_nodes));memset(g_player,0,sizeof(g_player));memset(g_rider,0,sizeof(g_rider));
            for(i=0;i<count+2;++i) {
                *(BYTE **)g_nodes[i]=i==count+1?0:g_nodes[i+1];
                *(BYTE **)(g_nodes[i]+4)=i?g_nodes[i-1]:0;
                *(int *)(g_nodes[i]+0x1c)=(i-3)*512;
                *(int *)(g_nodes[i]+12)=frame+(i%7)-3;
                *(int *)(g_nodes[i]+0x10)=frame+((i+test)%9)-5;
                *(int *)(g_nodes[i]+0xc4)=1<<((test+i)%7);
                *(BYTE **)(g_nodes[i]+0x2c)=test&(1<<(i%16))?g_player:0;
            }
            g_list.pHead=(ObjNode *)g_nodes[0];g_list.pTail=(ObjNode *)g_nodes[count+1];
            g_pEntityList=*(ObjList **)(g_retail+0x6dcc8)=&g_list;
            *(BYTE **)(g_retail+0x642d8)=g_player;g_pPlayerRacer=(struct Racer *)g_player;*(BYTE **)(g_player+0x2fc)=g_rider;
            g_dwFrameCounter=*(DWORD *)(g_retail+0xb7ecc)=frame;
            g_nTrackPosition=*(int *)(g_retail+0xb6e5c)=(test/363)%513-256;
            g_bEntityReleasePending=*(BYTE *)(g_retail+0x977b8)=(BYTE)(test&2);
            g_bDemoMode=*(BYTE *)(g_retail+0x753c8)=(BYTE)(test&4);
            g_pEntityMidBandCursor=*(DWORD *)(g_retail+0xc3cf0)=(DWORD)g_nodes[0];
            g_pEntityRearBandCursor=*(DWORD *)(g_retail+0xc3d20)=(DWORD)g_nodes[0];
            g_dwEntityBandFrame=*(DWORD *)(g_retail+0xc3e08)=123;
            g_nFrameTally=*(int *)(g_retail+0x6dccc)=test;
            g_nLastFrameTally=*(int *)(g_retail+0x6dcd0)=-test;
            if(g_side) ProcessActiveEntities(test&8);
            else ((void (__fastcall *)(int))(g_retail+0x38170))(test&8);
            memcpy(g_saved[g_side],g_nodes,sizeof(g_nodes));
            memcpy(g_saved[g_side]+sizeof(g_nodes),g_player,sizeof(g_player));
            memcpy(g_saved[g_side]+sizeof(g_nodes)+sizeof(g_player),g_rider,sizeof(g_rider));
            g_state[g_side][0]=ACTIVE(DWORD,g_dwFrameCounter,0x4b7ecc);
            g_state[g_side][1]=ACTIVE(DWORD,g_pEntityMidBandCursor,0x4c3cf0);
            g_state[g_side][2]=ACTIVE(DWORD,g_pEntityRearBandCursor,0x4c3d20);
            g_state[g_side][3]=ACTIVE(DWORD,g_dwEntityBandFrame,0x4c3e08);
            g_state[g_side][4]=ACTIVE(int,g_nFrameTally,0x46dccc);
            g_state[g_side][5]=ACTIVE(int,g_nLastFrameTally,0x46dcd0);
            g_state[g_side][6]=ACTIVE(BYTE,g_bEntityReleasePending,0x4977b8);
            g_state[g_side][7]=g_count[g_side];
        }
        if(memcmp(g_saved[0],g_saved[1],sizeof(g_saved[0]))||
           memcmp(g_state[0],g_state[1],sizeof(g_state[0]))||
           memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))) {
            printf("Schedule case %d differs\n",test);
            for(i=0;i<8;++i) printf("state %d %08lx/%08lx\n",i,g_state[0][i],g_state[1][i]);
            Fail("Schedule comparison failed");
        }
    }
    printf("Entity frame scheduling: %d paired cases passed\n",test);return 0;
}
