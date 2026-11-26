#include "RETAIL.H"
#include "../src/RENDERVIEW.H"
#include "../src/RENDERNODE.H"
#include "../src/OBJPOOL.H"

#include "../src/CAMERAFRAME.H"
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void *__fastcall GetMafEntry(DWORD dwEntry, DWORD dwTable);
void *__fastcall GetMafGroupLeaf(DWORD dwEntry, DWORD dwTable, DWORD dwGroup, DWORD dwLeaf);
void *__fastcall GetRootFamilyEntry(DWORD dwIndex);
int g_nViewWidth,g_anRenderCameraSnapshot[10],g_anPerspectiveScale[0x1100];
struct CrossStreetShapes g_CrossStreetSurfaceShapes;
void *g_apCrossStreetRoadShapes[3],*g_apRoadShapes[3];
DWORD *g_pDefaultRenderTemplate;
int g_nMafStreamCount;
void *g_pMafStreamBank[4];
DWORD g_adwMafBankLock[4];
DWORD *g_pMafRootFamily;
// LEVELRENDER.C's and OBJSCHED.C's outside references, which these cases never reach.
BYTE g_RenderBucketTemplate[0x90];
BYTE g_aRenderBuckets[0x44 * 0x90];
int g_anCameraFrame[10];
int g_anDepthRamp[33];
int g_anDepthRampBase[32];
BYTE g_apRacers[0x80];
BYTE g_bDemoMode;
BYTE g_bDepthRampReady;
BYTE g_bHiRes;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
BYTE g_bPlayerFinishOrder, g_bPlayerFinishPlace;
DWORD g_dwFrameCounter;
int g_nDepthRampLast, g_nMatteLoadCount;
int g_nLatchedForkBranch;
int g_nMaxRacerCount;
int g_nRaceEndDelay;
int g_nGameRaceState;
int g_nTrackPosition;
struct Racer *g_pCopRacer;
char **g_pLocaleStrings;
struct Rider *g_pNearestRider;
struct Racer *g_pPlayerRacer;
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
void __fastcall DrawHorizonBitmap(int nX, int nY) { Fail("Unexpected sky scroll"); }
void __fastcall EmitForkInnerSides(struct RenderSlot *pSlot) { Fail("Unexpected fork sides"); }
void __fastcall EmitRoadsideRailPanel(struct TileView *pView, int nSide) { Fail("Unexpected rail panel"); }
void FlushRenderPool(void) { Fail("Unexpected render flush"); }
int PresentFrameWithHUD(void) { Fail("Unexpected frame present"); return 0; }
void TouchPoolPages(void) { Fail("Unexpected pool touch"); }
void UpdateRaceHUD(void) { Fail("Unexpected HUD update"); }
int g_nViewHeight;
struct RenderSlot g_aRenderSlots[RENDER_SLOT_COUNT];
void __fastcall FillNodeRectFromSpan(struct RenderNode *pNode,int *pSpan) { Fail("Unexpected roadside span"); }
struct RenderNode *__fastcall ReserveRenderPoolSlot(struct RenderNode *pTemplate) { Fail("Unexpected roadside node"); return 0; }
struct RenderNode *__fastcall EmitFlatColorQuad(POINT *pCorners,BYTE bColor) { Fail("Unexpected roadside fill"); return 0; }
struct RenderNode *__fastcall EmitFlatColorRect(int *pRect,BYTE bColor) { Fail("Unexpected roadside fill"); return 0; }
struct RenderNode *__fastcall AppendMappedQuadNode(struct RenderNode *pTemplate,POINT *pCorners) { Fail("Unexpected roadside quad"); return 0; }
void __fastcall EmitEdgeBlockQuads(struct EdgeBlock *pBlock) { Fail("Unexpected edge block"); }
void __fastcall EmitEdgeBlockSprites(struct EdgeBlock *pBlock) { Fail("Unexpected edge block"); }
void __fastcall DispatchRoadsideByTileType(struct TileView *pView,int nSide) { Fail("Unexpected roadside dispatch"); }
void __fastcall MapNodeToVerticalQuad(struct RenderNode *pSprite,POINT *pCorner) { Fail("Unexpected roadside node"); }
void __fastcall MapNodeToHorizontalQuad(struct RenderNode *pNode,POINT *pCorners) { Fail("Unexpected roadside node"); }
void __fastcall EmitSplitGapFill(struct RenderSlot *pSlot) { Fail("Unexpected gap fill"); }
void __fastcall SetQuadHorizontalExtent(struct RenderNode *pNode,int *pSpan) { Fail("Unexpected roadside span"); }
void __fastcall SetQuadCornerRect(struct RenderNode *pSprite,int *pSpan) { Fail("Unexpected terrain band"); }
struct RenderNode *__fastcall PushRenderNode(struct RenderNode *pTemplate) { Fail("Unexpected roadside node"); return 0; }
struct RenderNode *__fastcall PushAxisAlignedNode(struct RenderNode *pTemplate,int *pSpan) { Fail("Unexpected roadside node"); return 0; }
DWORD *__fastcall GetRenderNodeSource(struct RenderNode *pNode,int nUnused) { Fail("Unexpected render node source"); return 0; }
int __fastcall SeededRandomStub(int *pSeed) { Fail("Unexpected cross street"); return 0; }
static int g_randomCount[2],g_prepareCount[2],g_invisibleCount[2],g_resourceCase;
static DWORD g_resourceTrace[2][2][4],g_rootFamily[5],g_rootItems[65];
static BYTE g_resource[64][32];
static int g_itemCopies[2][65]; static BYTE g_tileCopies[2][0x200];
static BYTE *g_retail;
static int g_side,g_tests,g_mutate,g_count[2];
static DWORD g_trace[2][256][8],g_nodes[9][26],g_nodeCopies[2][9][26];
static int g_item[65],g_next[65]; static BYTE g_tile[0x200],g_nextTile[0x200];
static DWORD g_roots[4][5],g_tables[4][4][65],g_groups3[4][64][3],g_groups4[4][64][3],g_leaves[4][64][2][4],g_lumps[64][4];
static DWORD g_bucket[36],g_bucketCopies[2][36];

struct RenderNode *__fastcall PushHorizontalQuadNode(struct RenderNode *pNode,POINT *pCorners)
{
    const int *corners=(const int *)pCorners; DWORD *node=(DWORD *)pNode; DWORD *out; int id=(int)(node-g_nodes[0])/26;
    if(id<0 || id>=9 || g_count[g_side]>=256) Fail("Invalid road bucket emit");
    out=g_trace[g_side][g_count[g_side]++]; out[0]=id; out[1]=node[12];
    out[2]=corners[0]; out[3]=corners[1]; out[4]=corners[2]; out[5]=corners[4]; out[6]=corners[6]; out[7]=corners[7];
    if(g_mutate && g_count[g_side]==1) { if(g_side) g_nViewWidth=31; else *(int *)(g_retail+0x6667c)=31; }
    return 0;
}
static void Patch(DWORD address,void *f)
{
    BYTE *p=g_retail+address-0x400000; p[0]=0xe9; *(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void NodeTables(int mask)
{
    int i;
    g_CrossStreetSurfaceShapes.pIntersectionRoadShape=g_nodes[0]; g_pCrossStreetStripShape2=g_nodes[1]; g_pDefaultRenderTemplate=g_nodes[8];
    *(void **)(g_retail+0xc3cb0)=g_CrossStreetSurfaceShapes.pIntersectionRoadShape; *(void **)(g_retail+0xc3cc0)=g_pCrossStreetStripShape2; *(void **)(g_retail+0xb7e74)=g_pDefaultRenderTemplate;
    for(i=0;i<3;++i) {
        g_apCrossStreetRoadShapes[i]=(mask&(1<<i))?0:g_nodes[i+2]; g_apRoadShapes[i]=(mask&(8<<i))?0:g_nodes[i+5];
        *(void **)(g_retail+0xc3cd0+i*4)=g_apCrossStreetRoadShapes[i]; *(void **)(g_retail+0xc3ce0+i*4)=g_apRoadShapes[i];
    }
    if(mask&64) g_CrossStreetSurfaceShapes.pIntersectionRoadShape=*(void **)(g_retail+0xc3cb0)=0;
    if(mask&128) g_pCrossStreetStripShape2=*(void **)(g_retail+0xc3cc0)=0;
}
static void Selectors(void)
{
    static int widths[]={-513,-256,-1,0,1,255,256,257,511,768,0x7fffffff,(int)0x80000000UL};
    int a,b,flags,force,column; DWORD *p,*q;
    g_item[3]=(int)g_tile;
    for(flags=0;flags<256;++flags) for(force=0;force<2;++force) for(a=0;a<12;++a) for(b=0;b<12;++b) for(column=0;column<6;++column) {
        g_tile[0x36]=(BYTE)(force?0x20:0); g_tile[0x37]=(BYTE)flags; NodeTables((flags+a+b+column)&255);
        p=SelectRoadLaneShape(g_item,0x1357,widths[a],widths[b],column);
        q=((DWORD *(__fastcall *)(int *,int,int,int,DWORD))(g_retail+0x3c0b0))(g_item,0x1357,widths[a],widths[b],column);
        if(p!=q) Fail("Road bucket selection differs"); ++g_tests;
    }
}
static void Roads(void)
{
    int test,i;
    for(test=0;test<16384;++test) {
        for(g_side=0;g_side<2;++g_side) {
            g_count[g_side]=0; g_mutate=test&1024; memset(g_nodes,0x5a,sizeof(g_nodes));
            memset(g_item,0,sizeof(g_item)); memset(g_next,0,sizeof(g_next)); memset(g_tile,0,sizeof(g_tile)); memset(g_nextTile,0,sizeof(g_nextTile));
            g_item[0]=(int)g_next; g_item[3]=(int)g_tile; g_next[3]=(int)g_nextTile;
            g_item[64]=test&1?0:1; g_item[9]=((test%81)-40)*65536; g_next[9]=((test%63)-31)*65536;
            g_item[12]=((test%997)-498)*65536; g_item[16]=((test%809)-404)*65536;
            g_item[10]=test*0x367219UL; g_item[14]=test*0x113719UL;
            *(int *)(g_tile+0x30)=(test%1025)-1; *(int *)(g_tile+0x2c)=((test*3)%1025)-1;
            g_tile[0x34]=(test>>1)&3; g_tile[0x35]=(test>>3)&3;
            g_tile[0x36]=(BYTE)(test&32?0x20:0); g_tile[0x37]=(BYTE)(test>>6);
            g_tile[0x3c]=test&512?3:1; g_nextTile[0x3c]=test&256?3:0;
            g_nViewWidth=*(int *)(g_retail+0x6667c)=test&128?320:640;
            NodeTables(test&255);
            if(g_side) EmitRoadSurface(g_item); else ((void (__fastcall *)(int *))(g_retail+0x3c170))(g_item);
            memcpy(g_nodeCopies[g_side],g_nodes,sizeof(g_nodes));
        }
        if(g_count[0]!=g_count[1] || memcmp(g_trace[0],g_trace[1],g_count[0]*sizeof(g_trace[0][0])) || memcmp(g_nodeCopies[0],g_nodeCopies[1],sizeof(g_nodes))) {
            printf("Road case %d differs emissions %d/%d\n",test,g_count[0],g_count[1]); Fail("Road bucket geometry differs");
        }
        ++g_tests;
    }
    for(i=0;i<9;++i) if(g_nodes[i][0]!=0x5a5a5a5a) Fail("Road emission damaged a template header");
}
static void Projection(void)
{
    int test,i,x,y,point[2][2]; DWORD depth;
    for(test=0;test<32768;++test) {
        depth=(test*17U)%0x2200;
        g_nViewWidth=*(int *)(g_retail+0x6667c)=(test%1025)-512;
        g_nRenderCameraX=*(int *)(g_retail+0xbc7d8)=test*0x43191UL;
        g_nRenderCameraY=*(int *)(g_retail+0xbc7dc)=test*0x12377UL;
        i=(depth&~1U)>>1;
        g_anPerspectiveScale[i]=*(int *)(g_retail+0x6f098+i*4)=test*0x817771UL;
        x=test*0x711229UL; y=test*0x361741UL;
        WorldToScreenCoord(x,y,depth,point[1]); ((void (__fastcall *)(int,int,DWORD,int *))(g_retail+0x43940))(x,y,depth,point[0]);
        if(memcmp(point[0],point[1],sizeof(point[0]))) Fail("World projection differs");
        ++g_tests;
        if(i<0x10ff) {
            g_anPerspectiveScale[i]=*(int *)(g_retail+0x6f098+i*4)=17; g_anPerspectiveScale[i+1]=*(int *)(g_retail+0x6f098+i*4+4)=19;
            WorldToScreenCoord(x,y,depth,g_anPerspectiveScale+i);
            ((void (__fastcall *)(int,int,DWORD,int *))(g_retail+0x43940))(x,y,depth,(int *)(g_retail+0x6f098+i*4));
            if(memcmp(g_anPerspectiveScale+i,g_retail+0x6f098+i*4,8)) Fail("Projection reciprocal alias differs"); ++g_tests;
        }
        g_nVisibleEntityCount=*(int *)(g_retail+0x6dcc4)=test*0x7132923UL;
        ResetEntityScan(); ((void (*)(void))(g_retail+0x385f0))();
        if(g_nEntityScanStart!=*(int *)(g_retail+0x977bc)) Fail("Initial render cursor differs");
        g_nEntityScanResumeIndex=*(int *)(g_retail+0x977c0)=test*0x4351973UL;
        ResumeEntityScan(); ((void (*)(void))(g_retail+0x38600))();
        if(g_nEntityScanStart!=*(int *)(g_retail+0x977bc)) Fail("Restored render cursor differs"); ++g_tests;
    }
}
static void Banks(void)
{
    int b,t,entry,g,leaf;
    for(entry=0;entry<64;++entry) { g_lumps[entry][0]=(entry&3)?RESOURCE_MAGIC:0xdeadbeef; g_lumps[entry][1]=1; g_lumps[entry][2]=entry; g_lumps[entry][3]=~entry; }
    for(b=0;b<4;++b) {
        g_pMafStreamBank[b]=g_roots[b]; *(void **)(g_retail+0x9e550+b*4)=g_roots[b]; g_roots[b][0]=4;
        for(t=0;t<4;++t) {
            g_roots[b][t+1]=(DWORD)(g_tables[b][t]+1); g_tables[b][t][0]=64;
            for(entry=0;entry<64;++entry) g_tables[b][t][entry+1]=(DWORD)(t==1?g_groups3[b][entry]+1:g_groups4[b][entry]+1);
        }
        for(entry=0;entry<64;++entry) {
            g_groups3[b][entry][0]=g_groups4[b][entry][0]=2;
            for(g=0;g<2;++g) {
                g_groups3[b][entry][g+1]=(DWORD)(g_lumps[(entry+b+g)&63]+2);
                g_groups4[b][entry][g+1]=(DWORD)(g_leaves[b][entry][g]+1); g_leaves[b][entry][g][0]=3;
                for(leaf=0;leaf<3;++leaf) g_leaves[b][entry][g][leaf+1]=((entry+b+g+leaf)%7)?(DWORD)(g_lumps[(entry+b+g*3+leaf)&63]+2):0;
            }
        }
    }
}
static void Maf(void)
{
    int test,b,bank,table,group,leaf,count,busy,operation,i; DWORD entry,result[2],locks[2][4];
    Banks();
    for(test=0;test<65536;++test) {
        entry=test*0x731591UL; bank=(entry&192)>>6; table=(test>>3)%6-1; group=(test>>6)%4-1; leaf=(test>>8)%5-1;
        count=test%7-1; busy=(test>>10)&3;
        for(g_side=0;g_side<2;++g_side) {
            g_nMafStreamCount=*(int *)(g_retail+0x755f8)=count;
            for(b=0;b<4;++b) g_adwMafBankLock[b]=*(DWORD *)(g_retail+0x9e630+b*4)=b==bank?busy:0;
            result[g_side]=g_side?(DWORD)GetMafGroupLeaf(entry,table,group,leaf):((DWORD (__fastcall *)(DWORD,DWORD,DWORD,DWORD))(g_retail+0x4ada0))(entry,table,group,leaf);
            memcpy(locks[g_side],g_side?(void *)g_adwMafBankLock:g_retail+0x9e630,16);
        }
        if(result[0]!=result[1] || memcmp(locks[0],locks[1],16)) Fail("Four-level MAF lookup differs"); ++g_tests;
    }
    for(test=0;test<4096;++test) for(operation=0;operation<2;++operation) {
        for(g_side=0;g_side<2;++g_side) {
            g_nMafStreamCount=*(int *)(g_retail+0x755f8)=(test>>8)%6;
            for(b=0;b<4;++b) g_adwMafBankLock[b]=*(DWORD *)(g_retail+0x9e630+b*4)=(test>>10)&1;
            memset(g_item,0,sizeof(g_item)); memset(g_tile,0,sizeof(g_tile));
            g_item[3]=(int)g_tile; g_item[63]=(int)g_bucket;
            g_tile[0x39]=(BYTE)test; g_tile[0x148]=(BYTE)(test*3); g_tile[0x149]=(BYTE)(test*7);
            for(i=0;i<36;++i) g_bucket[i]=0xabcdef00+i;
            if(operation) { if(g_side) BindTunnelArchShapes(g_item); else ((void (__fastcall *)(int *))(g_retail+0xccf0))(g_item); }
            else { if(g_side) BindRoadsideWallShapes(g_item); else ((void (__fastcall *)(int *))(g_retail+0xccb0))(g_item); }
            memcpy(g_bucketCopies[g_side],g_bucket,sizeof(g_bucket)); memcpy(locks[g_side],g_side?(void *)g_adwMafBankLock:g_retail+0x9e630,16);
        }
        if(memcmp(g_bucketCopies[0],g_bucketCopies[1],sizeof(g_bucket)) || memcmp(locks[0],locks[1],16)) Fail("Roadside wall and tunnel arch binding differs"); ++g_tests;
    }
}
int GetRandomInt(void)
{
    return g_resourceCase*17 + g_randomCount[g_side]++;
}
// MAF.obj holds the real one; the probe sends both sides to this one.
struct RenderNode *__fastcall PrepareResourceNode(struct PglcResource *,int,int);
static void RedirectOwn(void *pFunction, void *pTarget)
{
    DWORD old;
    BYTE *p = (BYTE *)pFunction;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) Fail("Cannot redirect a merged unit's function");
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pTarget - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    VirtualProtect(p, 5, old, &old);
}
static DWORD *__fastcall ProbePrepareResourceNode(DWORD *resource,int width,int height)
{
    DWORD *out=g_resourceTrace[g_side][g_prepareCount[g_side]++];
    out[0]=(DWORD)resource; out[1]=width; out[2]=height;
    return g_resourceCase&16?0:resource;
}
char __fastcall IsFirstPixelZero(struct RenderNode *node)
{
    g_resourceTrace[g_side][g_invisibleCount[g_side]++][3]=(DWORD)node;
    return (char)(g_resourceCase>>1);
}
static void HillProfile(void)
{
    static int scales[]={-2147483647-1,-65536,-1,0,1,65535,65536,65537,131072,0x7fffffff};
    int test,i,result[2];
    for(test=0;test<65536;++test) {
        for(g_side=0;g_side<2;++g_side) {
            for(i=0;i<65;++i) g_item[i]=test*0x471171UL+i*0x328913UL;
            g_item[3]=(int)g_tile; g_item[8]=scales[test%10];
            for(i=0;i<12;++i) *(int *)(g_tile+0xf0+i*4)=test*0x114199UL+i*0x1843271UL;
            if(test&1) {
                g_item[4]=test%257-128; g_item[5]=test%511-255;
                for(i=0;i<12;++i) *(int *)(g_tile+0xf0+i*4)=(test+i*7)%65537-32768;
            }
            g_nViewWidth=*(int *)(g_retail+0x6667c)=(test%1025)-512;
            g_nRenderCameraX=*(int *)(g_retail+0xbc7d8)=test&1?0:test*0x43191UL;
            g_nRenderCameraY=*(int *)(g_retail+0xbc7dc)=test&1?0:test*0x12377UL;
            result[g_side]=g_side?ProjectHillProfile(g_item):((int (__fastcall *)(int *))(g_retail+0x1d6d0))(g_item);
            memcpy(g_itemCopies[g_side],g_item,sizeof(g_item));
        }
        if(result[0]!=result[1] || memcmp(g_itemCopies[0],g_itemCopies[1],sizeof(g_item))) Fail("Hill profile projection differs");
        ++g_tests;
    }
}
static void ShallowMaf(void)
{
    int test,b,bank,table,i; DWORD entry,result[2],locks[2][4];
    Banks();
    g_pMafRootFamily=g_rootFamily; *(DWORD **)(g_retail+0x75600)=g_rootFamily;
    g_rootFamily[2]=(DWORD)(g_rootItems+1);
    for(i=0;i<64;++i) g_rootItems[i+1]=(i&7)?(DWORD)g_lumps[i]:0;
    for(test=0;test<65536;++test) {
        entry=test*0x731591UL; bank=(entry&192)>>6; table=(test>>3)%6-1;
        for(g_side=0;g_side<2;++g_side) {
            g_nMafStreamCount=*(int *)(g_retail+0x755f8)=test%7-1;
            for(b=0;b<4;++b) g_adwMafBankLock[b]=*(DWORD *)(g_retail+0x9e630+b*4)=b==bank?(test>>10)&3:0;
            result[g_side]=g_side?(DWORD)GetMafEntry(entry,table):((DWORD (__fastcall *)(DWORD,DWORD))(g_retail+0x4ac00))(entry,table);
            memcpy(locks[g_side],g_side?(void *)g_adwMafBankLock:g_retail+0x9e630,16);
        }
        if(result[0]!=result[1] || memcmp(locks[0],locks[1],16)) Fail("Two-level MAF lookup differs"); ++g_tests;
        g_rootFamily[0]=test%5; g_rootItems[0]=(test>>2)%65; entry=(test>>8)%67-1;
        if((DWORD)GetRootFamilyEntry(entry)!=((DWORD (__fastcall *)(DWORD))(g_retail+0x4aca0))(entry)) Fail("Root resource lookup differs"); ++g_tests;
    }
}
static void RoadsideSprites(void)
{
    int test,i,b,t; DWORD locks[2][4];
    Banks();
    g_pMafRootFamily=g_rootFamily; *(DWORD **)(g_retail+0x75600)=g_rootFamily;
    g_rootFamily[2]=(DWORD)(g_rootItems+1);
    for(b=0;b<4;++b) for(t=0;t<4;++t) for(i=0;i<64;++i)
        g_tables[b][t][i+1]=(i&7)?(DWORD)g_resource[i]:0;
    for(i=0;i<64;++i) g_rootItems[i+1]=(i&1)?(DWORD)g_resource[i]:0;
    for(test=0;test<8192;++test) {
        g_resourceCase=test;
        for(i=0;i<64;++i) g_resource[i][0x16]=(BYTE)(test+i);
        g_rootFamily[0]=test%4; g_rootItems[0]=(test>>2)%65;
        for(g_side=0;g_side<2;++g_side) {
            g_randomCount[g_side]=g_prepareCount[g_side]=g_invisibleCount[g_side]=0;
            memset(g_resourceTrace[g_side],0,sizeof(g_resourceTrace[g_side]));
            memset(g_item,0x39,sizeof(g_item)); memset(g_tile,0x51,sizeof(g_tile)); memset(g_nextTile,0x61,sizeof(g_nextTile));
            for(i=0;i<36;++i) g_bucket[i]=0x87654321+i;
            g_item[3]=(int)(test&128?g_nextTile:g_tile); g_item[63]=(int)g_bucket;
            g_tile[0x148]=(BYTE)test; g_tile[0x149]=(BYTE)(test*3);
            g_nextTile[0x148]=(BYTE)(test*7); g_nextTile[0x149]=(BYTE)(test*11);
            g_nMafStreamCount=*(int *)(g_retail+0x755f8)=(test>>8)%6;
            for(b=0;b<4;++b) g_adwMafBankLock[b]=*(DWORD *)(g_retail+0x9e630+b*4)=(test>>11)&1;
            if(g_side) BindRoadsideSprites(g_tile,g_item); else ((void (__fastcall *)(BYTE *,int *))(g_retail+0xb8e0))(g_tile,g_item);
            memcpy(g_tileCopies[g_side],g_tile,sizeof(g_tile)); memcpy(g_bucketCopies[g_side],g_bucket,sizeof(g_bucket));
            memcpy(locks[g_side],g_side?(void *)g_adwMafBankLock:g_retail+0x9e630,16);
        }
        if(memcmp(g_tileCopies[0],g_tileCopies[1],sizeof(g_tile)) || memcmp(g_bucketCopies[0],g_bucketCopies[1],sizeof(g_bucket)) ||
           memcmp(locks[0],locks[1],16) || g_randomCount[0]!=g_randomCount[1] || g_prepareCount[0]!=g_prepareCount[1] ||
           g_invisibleCount[0]!=g_invisibleCount[1] || memcmp(g_resourceTrace[0],g_resourceTrace[1],sizeof(g_resourceTrace[0])))
            Fail("Roadside sprite binding differs");
        ++g_tests;
    }
}
int main(int argc,char **argv)
{
    if(argc!=2) Fail("Usage: VIEWPROBE retail.exe"); g_retail=MapRetail(argv[1]);
    Patch(0x00450720,PushHorizontalQuadNode);
    Patch(0x00441750,GetRandomInt); Patch(0x0044a870,ProbePrepareResourceNode); RedirectOwn(PrepareResourceNode,ProbePrepareResourceNode); Patch(0x00450ab0,IsFirstPixelZero);
    Selectors(); Roads(); Projection(); Maf(); HillProfile(); ShallowMaf(); RoadsideSprites();
    printf("Render view and resource lookup: %d paired retail/C cases passed\n",g_tests);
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
