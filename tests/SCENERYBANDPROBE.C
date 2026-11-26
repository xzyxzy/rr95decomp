#include "RETAIL.H"
#include "../src/RENDERVIEW.H"
#include "../src/OBJPOOL.H"

void __fastcall DispatchTileSpriteList(BYTE *pView, int nMinimum, int nMaximum);
void __fastcall EmitTileHazards(BYTE *pView, DWORD dwMask, int nMinimum, int nMaximum);
void __fastcall DrawViewEntitiesInRange(BYTE *pView, int nMinimum, int nMaximum);

int g_nEntityScanStart,g_nEntityScanResumeIndex;
BYTE *g_apVisibleEntities[50];
int g_anPerspectiveScale[0x1100], g_nViewWidth, g_nViewHeight, g_anRenderCameraSnapshot[10];
DWORD g_adwReciprocalTable[1024];
BYTE *g_pPlayerRacer;
// OBJSCHED.C's outside references, which these cases never reach.
int g_anCameraFrame[10];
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
BYTE g_apRacers[0x80];
DWORD g_dwFrameCounter;
int g_nTrackPosition, g_nRenderFarClip, g_nTrackScrollBase;
int __fastcall UpdateRacerFinishDistance(struct Rider *pRacer) { Fail("Unexpected finish distance update"); return 0; }
BYTE __fastcall DetectCollisions(ObjNode **ppHead) { Fail("Unexpected collision scan"); return 0; }
void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal) { Fail("Unexpected race result"); }
void AdjustRacerPacingByPlace(void) { Fail("Unexpected pacing adjustment"); }
ObjNode *__fastcall AcquirePoolNode(ObjList *pPool) { Fail("Unexpected pool node"); return 0; }
void __fastcall ReturnNodeToPool(ObjNode *pNode) { Fail("Unexpected entity release"); }
void __fastcall UnlinkListNode(ObjNode *pNode) { Fail("Unexpected entity unlink"); }
void __fastcall FreeListIfEmpty(ObjList *pList) { Fail("Unexpected list release"); }
int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *pTile, int nLane, int nZ) { Fail("Unexpected surface height"); return 0; }
ObjList *__fastcall InitializeList(ObjList *pList) { Fail("Unexpected list setup"); return 0; }
void __fastcall InsertSortedListNode(ObjList *pList, ObjNode *pNode, int nKeyOffset, char bAscending) { Fail("Unexpected sorted insert"); }

// The linked production units also contain the full projection and level dispatch.
// These boundaries must not be reached by the band traversal cases below.
DWORD *__fastcall PushScaledSpriteNode(DWORD *pTemplate, int *pSpan)
{
    Fail("Unexpected perspective quad"); return 0;
}
DWORD *__fastcall AppendMappedQuadNode(DWORD *pTemplate, POINT *pCorners)
{
    Fail("Unexpected mapped quad"); return 0;
}
DWORD *__fastcall PushHorizontalQuadNode(DWORD *pTemplate, POINT *pCorners)
{
    Fail("Unexpected horizontal quad"); return 0;
}
DWORD __fastcall GetRenderNodeSource(DWORD *pNode, int nUnused)
{
    Fail("Unexpected render node source lookup"); return 0;
}
void *__fastcall GetMafEntry(DWORD dwEntry, DWORD dwTable)
{
    Fail("Unexpected shape bank lookup"); return 0;
}
void *__fastcall GetMafLeaf(DWORD dwEntry, DWORD dwTable, DWORD dwLeaf)
{
    Fail("Unexpected child shape lookup"); return 0;
}
struct ShapeFrame *__fastcall SelectShapeFrameRecord(struct AnimShape *pShape, int nFrame)
{
    Fail("Unexpected frame selection"); return 0;
}
DWORD *__fastcall ReserveRenderPoolSlot(DWORD *pTemplate) { Fail("Unexpected racer sprite"); return 0; }
void __fastcall RotateNodeQuadByAngle(int *pNode, int *pSpan, int *pAnchor, int nAngle) { Fail("Unexpected racer sprite"); }
void __fastcall ComputeNodeStepsByReciprocal(int *pNode, int *pSpan) { Fail("Unexpected racer sprite"); }


static BYTE *g_retail,g_tile[0x200],g_entities[9][0x32c],g_otherTile[0x200];
static int g_item[65],g_context[8],g_side,g_case,g_tests,g_count,g_trace[2][512],g_counts[2],g_cursor[2];
static BYTE g_snapshot[2][0x200];
static DWORD g_seed;
static DWORD Next(void) { g_seed=g_seed*1664525UL+1013904223UL;return g_seed; }
static void Event(int n) { if(g_count==512) Fail("Scenery band trace overflow");g_trace[g_side][g_count++]=n; }
static void Patch(DWORD a,void *f)
{
    BYTE *p=g_retail+a-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void __fastcall ProjectSceneryProbe(int *view,BYTE *sprites,int index,char individual)
{
    if(view!=g_item || index<0 || index>7) Fail("Scenery band project arguments differ");
    Event(1);Event(index);Event(individual);Event(sprites[2]);Event(sprites[3]);Event(sprites[4]);
    Event(((int *)(sprites+12))[index]);Event(((int *)(sprites+44))[index]);
    if(individual && !(sprites[4]&4) && (g_case&4)) {
        sprites[4]|=4;sprites[1]=(BYTE)(13+index);*(DWORD *)(sprites+8)=0x12340000+index;
    }
    if(!individual && (g_case&8)) g_tile[0x60]=1;
}
void __fastcall ProjectScenerySprite(int *pView, BYTE *pList, int nIndex, char bResolved);

static void HookProjection(void)
{
    BYTE *p = (BYTE *)ProjectScenerySprite;
    DWORD dwProtection;

    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &dwProtection)) Fail("Cannot hook C projection");
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)ProjectSceneryProbe - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    if (!VirtualProtect(p, 5, dwProtection, &dwProtection)) Fail("Cannot restore C projection protection");
}

static void __fastcall DrawEntity(BYTE *entity,int *view)
{
    if(view!=g_item) Fail("Entity draw context differs");Event(2);Event((int)(entity-g_entities[0])/0x32c);
    if(g_case&16) g_tile[0x3d]=0;
    if(g_case&32) g_item[6]=146;
}
static void Reset(void)
{
    int i;g_seed=g_case;g_count=0;memset(g_trace[g_side],0,sizeof(g_trace[0]));
    memset(g_tile,0,sizeof(g_tile));memset(g_item,0,sizeof(g_item));memset(g_context,0,sizeof(g_context));
    memset(g_entities,0,sizeof(g_entities));
    g_item[2]=(int)g_context;g_item[3]=(int)g_tile;g_item[6]=(g_case%3)+145;
    g_context[2]=10;
    g_tile[0x3d]=(BYTE)(g_case%3);g_tile[0x60]=(BYTE)(g_case%9);g_tile[0x62]=8;g_tile[0x63]=0x32;g_tile[0x64]=(BYTE)(g_case&7);
    for(i=0;i<2;++i) {
        BYTE *p=g_tile+0x40+i*16;
        p[0]=(BYTE)(i+10);p[1]=(BYTE)(Next()&7);p[2]=(BYTE)(Next()%40);
        *(int *)(p+8)=i*20-10;*(int *)(p+12)=i*10;
    }
    for(i=0;i<8;++i) { *(int *)(g_tile+0x6c+i*4)=i*20-60;*(int *)(g_tile+0x8c+i*4)=i*10; }
    for(i=0;i<9;++i) {
        if(i) g_apVisibleEntities[i-1]=g_entities[i];
        *(int *)(g_entities[i]+0x44)=((i+8)*256)+(Next()&255);
        *(BYTE **)(g_entities[i]+0x54)=(Next()&1)?g_tile:g_otherTile;
        *(int *)(g_entities[i]+0x50)=(int)(Next()%40000)-20000;
        *(void **)(g_entities[i]+0xdc)=(Next()&3)?DrawEntity:0;
    }
    g_nEntityScanStart=g_case%9-1;g_nEntityScanResumeIndex=123;
    memcpy(g_retail+0xc3d30,g_apVisibleEntities,sizeof(g_apVisibleEntities));
    *(int *)(g_retail+0x977bc)=g_nEntityScanStart;*(int *)(g_retail+0x977c0)=g_nEntityScanResumeIndex;
}
static void Cases(void)
{
    int kind,min,max;DWORD mask;
    for(kind=0;kind<3;++kind) for(g_case=0;g_case<8192;++g_case) {
        for(g_side=0;g_side<2;++g_side) {
            Reset();min=(g_case%7-3)*20;max=min+1+g_case%90;mask=(g_case&1)?0xff8:0xfffff007UL;
            if(kind==0) {
                if(g_side) DispatchTileSpriteList((BYTE *)g_item,min,max);
                else ((void (__fastcall *)(int *,int,int))(g_retail+0x4b5f0))(g_item,min,max);
            } else if(kind==1) {
                if(g_side) EmitTileHazards((BYTE *)g_item,mask,min,max);
                else ((void (__fastcall *)(int *,DWORD,int,int))(g_retail+0x4b980))(g_item,mask,min,max);
            } else {
                if(g_side) DrawViewEntitiesInRange((BYTE *)g_item,min,max);
                else ((void (__fastcall *)(int *,int,int))(g_retail+0x38610))(g_item,min,max);
            }
            g_counts[g_side]=g_count;g_cursor[g_side]=g_side?g_nEntityScanResumeIndex:*(int *)(g_retail+0x977c0);
            memcpy(g_snapshot[g_side],g_tile,sizeof(g_tile));
        }
        if(g_counts[0]!=g_counts[1] || g_cursor[0]!=g_cursor[1] || memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0])) || memcmp(g_snapshot[0],g_snapshot[1],sizeof(g_tile))) {
            fprintf(stderr,"Scenery band kind %d case %d counts %d/%d cursor %d/%d\n",kind,g_case,g_counts[0],g_counts[1],g_cursor[0],g_cursor[1]);
            Fail("Scenery band order or writeback differs");
        }
        ++g_tests;
    }
}
int main(int argc,char **argv)
{
    if(argc!=2) Fail("Usage: SCENERYBANDPROBE retail.exe");g_retail=MapRetail(argv[1]);
    Patch(0x0044b630,ProjectSceneryProbe);HookProjection();
    Cases();printf("Scenery bands and actor order: %d paired retail/C cases passed\n",g_tests);return 0;
}
