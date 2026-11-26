#include "RETAIL.H"
#include "../src/RENDERVIEW.H"

DWORD g_RenderBucketTemplate[36];
#include "../src/CAMERAFRAME.H"
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall BuildWorldRenderList(DWORD dwPosition, struct RenderSlot *pSlots, int nCount, int *pCamera, int nBranch);
int g_nViewWidth,g_anRenderCameraSnapshot[10],g_anPerspectiveScale[0x1100];
extern int g_nFullDetailCutoffSegment;
static BYTE *g_retail;
static int g_side,g_count[2],g_test;
static DWORD g_trace[2][256][3];
BYTE *g_pSegmentTable[128];
DWORD g_aRenderBuckets[68*36];
int g_anDepthRamp[33],g_nLatchedForkBranch;
int g_nViewHeight;
extern char g_bNearForkBranch;
extern BYTE g_bCamInTunnel;
extern int g_nMinRenderSlotClipY;
// LEVELRENDER.C's outside references, which these cases never reach.
BYTE g_aRenderSlots[0x22 * 0x224];
int g_anDepthRampBase[32];
void *g_apCrossStreetRoadShapes[3];
BYTE g_bDepthRampReady;
BYTE g_bHiRes;
int g_nDepthRampLast, g_nMatteLoadCount;
struct Racer *g_pPlayerRacer;
void __fastcall DispatchRoadsideByTileType(struct TileView *pView, int nSide) { Fail("Unexpected roadside dispatch"); }
void __fastcall DrawHorizonBitmap(int nX, int nY) { Fail("Unexpected sky scroll"); }
void __fastcall DrawViewEntitiesInRange(struct TileView *pView, int nMinPos, int nMaxPos) { Fail("Unexpected entity band"); }
void __fastcall EmitForkInnerSides(struct RenderSlot *pSlot) { Fail("Unexpected fork sides"); }
void __fastcall EmitRoadSurface(struct TileView *pView) { Fail("Unexpected road surface"); }
void __fastcall EmitRoadsideRailPanel(struct TileView *pView, int nSide) { Fail("Unexpected rail panel"); }
int __fastcall FillTerrainBands(struct RenderSlot *pSlot, int nSide) { Fail("Unexpected terrain bands"); return 0; }
void FlushRenderPool(void) { Fail("Unexpected render flush"); }
int PresentFrameWithHUD(void) { Fail("Unexpected frame present"); return 0; }
void ResumeEntityScan(void) { Fail("Unexpected entity scan resume"); }
void ResetEntityScan(void) { Fail("Unexpected entity scan reset"); }
void TouchPoolPages(void) { Fail("Unexpected pool touch"); }
void UpdateRaceHUD(void) { Fail("Unexpected HUD update"); }
static int g_worldSlots[34][0x89],g_worldCopies[2][34][0x89],g_segments[34][12];
static BYTE g_worldTiles[34][2][0x200],g_worldTileCopies[2][34][2][0x200];
static DWORD g_worldBuckets[2][68*36];
static int g_worldState[2][4];
static int g_items[3][65],g_context[10],g_node[3];
static BYTE g_tiles[3][0x200];
static DWORD g_bucket[36];
static int g_itemCopies[2][3][65],g_contextCopies[2][10],g_state[2];
static BYTE g_tileCopies[2][3][0x200];
static DWORD g_bucketCopies[2][36];

void __fastcall BindRoadsideSprites(BYTE *tile,int *view)
{
    DWORD *out=g_trace[g_side][g_count[g_side]++];
    out[0]=0; out[1]=(DWORD)tile; out[2]=(DWORD)view;
    *(int *)(tile+0xf4)=g_test*17-32768; *(int *)(tile+0xfc)=g_test*23-65536;
    ((DWORD *)view[63])[1]=0xfefefefe;
}
void __fastcall BindRoadsideWallShapes(int *view)
{
    DWORD *out=g_trace[g_side][g_count[g_side]++];
    out[0]=1; out[1]=(DWORD)view; out[2]=((DWORD *)view[63])[0];
    ((DWORD *)view[63])[2]=0xfdfdfdfd;
}
void __fastcall BindTunnelArchShapes(int *view)
{
    DWORD *out=g_trace[g_side][g_count[g_side]++];
    out[0]=3; out[1]=(DWORD)view; out[2]=((DWORD *)view[63])[0];
    ((DWORD *)view[63])[3]=0xfcfcfcfc;
}
static void Patch(DWORD address,void *f)
{
    BYTE *p=g_retail+address-0x400000;
    p[0]=0xe9; *(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Seed(int test)
{
    static int flags[]={0,8,16,24,72,80,88,255};
    int i,j;
    memset(g_trace[g_side],0,sizeof(g_trace[g_side])); g_count[g_side]=0;
    for(i=0;i<3;++i) {
        for(j=0;j<65;++j) g_items[i][j]=test*0x171913UL+j*0x97431UL+i*0x37143UL;
        for(j=0;j<0x80;++j) ((int *)g_tiles[i])[j]=test*0x721713UL+j*0x143373UL+i*0x612713UL;
        g_items[i][3]=(int)g_tiles[i];
        g_items[i][4]=test*1723+i*611; g_items[i][5]=test*(-919)+i*717; g_items[i][6]=1024+i*256;
        g_tiles[i][0x3c]=(BYTE)(i?(test>>(i*3))%5:test%6);
        g_tiles[i][0x37]=(BYTE)flags[(test>>(i*3+2))&7];
        *(int *)(g_tiles[i]+0x138)=(test+i*57)%257;
        *(int *)(g_tiles[i]+0x13c)=(test*3+i*29)%257;
        *(int *)(g_tiles[i]+0x154)=test%1025-512;
        *(int *)(g_tiles[i]+0x160)=(test*7)%1025-512;
    }
    for(j=0;j<36;++j) {
        g_RenderBucketTemplate[j]=((DWORD *)(g_retail+0xc10d0))[j]=test*0x123719UL+j*0x181931UL;
        g_bucket[j]=0x87654321+j;
    }
    g_node[2]=test;
    g_bucket[0]=test&1?test:((test&2)?-1:test+1);
    g_items[0][2]=(int)g_node; g_items[0][63]=(int)g_bucket;
    for(j=0;j<10;++j) g_context[j]=test*0x897123UL+j*0x113715UL;
    g_context[0]=test*97; g_context[1]=test*117; g_context[2]=test%16385-8192;
    g_context[3]=test*43; g_context[4]=512+(test%15)*256; g_context[5]=test*51; g_context[6]=test*137;
    g_context[8]=(test&4)?(int)g_items[1]:0;
    g_context[9]=(test&8)?(int)g_items[(test&16)?1:2]:0;
    g_nFullDetailCutoffSegment=*(int *)(g_retail+0xba180)=test%5-2;
    g_nViewWidth=*(int *)(g_retail+0x6667c)=test%1025-512;
    g_nRenderCameraX=*(int *)(g_retail+0xbc7d8)=test*0x43191UL;
    g_nRenderCameraY=*(int *)(g_retail+0xbc7dc)=test*0x12377UL;
}
static void WorldSeed(int test,int count,int pattern)
{
    int i,j,b,*view,type,transition=count/2;
    Seed(test);
    memset(g_worldSlots,0,sizeof(g_worldSlots));
    memset(g_worldTiles,0,sizeof(g_worldTiles));
    for(i=0;i<34;++i) {
        type=pattern==0?1:pattern==1?2:pattern==2?(i<transition?1:2):(i<transition?2:1);
        if(count==1) type=pattern&1?2:1;
        g_segments[i][0]=(int)g_segments[(i+1)%34];
        g_segments[i][2]=(i+17)*256;
        g_segments[i][3]=(int)g_worldTiles[i][0]; g_segments[i][4]=(int)g_worldTiles[i][1];
        g_segments[i][7]=type|((((test+i)%3)-1)&255)*65536;
        g_segments[i][9]=test*97+i*31; g_segments[i][10]=test*31+i*57;
        g_segments[i][11]=(test>>5)%7;
        for(b=0;b<2;++b) {
            for(j=0;j<128;++j) ((int *)g_worldTiles[i][b])[j]=test*571+i*383+b*191+j*67;
            g_worldTiles[i][b][0x3c]=(BYTE)((test+i+b)%5);
            g_worldTiles[i][b][0x37]=(BYTE)(((test+i+b)%3)*8);
            *(int *)(g_worldTiles[i][b]+0x138)=(test+i*57)%257;
            *(int *)(g_worldTiles[i][b]+0x13c)=(test*3+i*29)%257;
            *(int *)(g_worldTiles[i][b]+0x154)=test%1025-512;
            *(int *)(g_worldTiles[i][b]+0x160)=(test*7)%1025-512;
            view=g_worldSlots[i]+7+b*65;
            g_worldSlots[i][5+b]=(int)view; view[2]=(int)g_worldSlots[i];
            view[3]=(int)g_worldTiles[i][b]; view[19]=test*131-i*191;
        }
        g_anDepthRamp[i%33]=*(int *)(g_retail+0xc1160+(i%33)*4)=test*97-i*717;
    }
    for(i=0;i<128;++i) {
        g_pSegmentTable[i]=(BYTE *)g_segments[0];
        *(BYTE **)(g_retail+0x9e820+i*4)=(BYTE *)g_segments[0];
    }
    for(i=0;i<68*36;++i) g_aRenderBuckets[i]=((DWORD *)(g_retail+0xba190))[i]=0;
    g_bNearForkBranch=*(BYTE *)(g_retail+0x73498)=(test>>3)&1;
    g_nLatchedForkBranch=*(int *)(g_retail+0x76ce4)=(test>>4)&1;
    g_nViewHeight=*(int *)(g_retail+0x66678)=test%513-256;
    g_bCamInTunnel=*(BYTE *)(g_retail+0xc5e90)=0x37;
    g_nMinRenderSlotClipY=*(int *)(g_retail+0xc10c8)=0x713513;
}
static void World(void)
{
    int test,i,b,count,pattern,camera[2],*view;
    DWORD bucketBase;
    for(test=0;test<8192;++test) {
        count=test%32+1; pattern=(test>>5)&3; g_test=test;
        for(g_side=0;g_side<2;++g_side) {
            WorldSeed(test,count,pattern);
            camera[0]=test*57; camera[1]=test*121;
            if(g_side) BuildWorldRenderList((test*37)&32767,g_worldSlots[0],count,camera,(test>>7)&1);
            else ((void (__fastcall *)(DWORD,int *,int,int *,int))(g_retail+0x43d70))((test*37)&32767,g_worldSlots[0],count,camera,(test>>7)&1);
            memcpy(g_worldCopies[g_side],g_worldSlots,sizeof(g_worldSlots));
            bucketBase=g_side?(DWORD)g_aRenderBuckets:(DWORD)(g_retail+0xba190);
            for(i=0;i<34;++i) for(b=0;b<2;++b) {
                view=g_worldCopies[g_side][i]+7+b*65;
                if(view[63]) view[63]-=bucketBase;
            }
            memcpy(g_worldTileCopies[g_side],g_worldTiles,sizeof(g_worldTiles));
            memcpy(g_worldBuckets[g_side],(void *)bucketBase,sizeof(g_worldBuckets[0]));
            g_worldState[g_side][0]=g_side?g_nFullDetailCutoffSegment:*(int *)(g_retail+0xba180);
            g_worldState[g_side][1]=g_side?g_nMinRenderSlotClipY:*(int *)(g_retail+0xc10c8);
            g_worldState[g_side][2]=g_side?g_bNearForkBranch:*(BYTE *)(g_retail+0x73498);
            g_worldState[g_side][3]=g_side?g_bCamInTunnel:*(BYTE *)(g_retail+0xc5e90);
        }
        if(memcmp(g_worldCopies[0],g_worldCopies[1],sizeof(g_worldCopies[0])) ||
           memcmp(g_worldTileCopies[0],g_worldTileCopies[1],sizeof(g_worldTileCopies[0])) ||
           memcmp(g_worldBuckets[0],g_worldBuckets[1],sizeof(g_worldBuckets[0])) ||
           memcmp(g_worldState[0],g_worldState[1],sizeof(g_worldState[0])) ||
           g_count[0]!=g_count[1] || memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))) {
            printf("World case %d pattern %d count %d differs\n",test,pattern,count);
            for(i=0;i<34*0x89;++i) if(((int *)g_worldCopies[0])[i]!=((int *)g_worldCopies[1])[i])
                printf("slot %d offset %x: %08lx/%08lx\n",i/0x89,(i%0x89)*4,((int *)g_worldCopies[0])[i],((int *)g_worldCopies[1])[i]);
            Fail("World list differs");
        }
    }
    printf("World render list: %d paired retail/C cases passed\n",test);
}
int main(int argc,char **argv)
{
    int test,i;
    if(argc!=2) Fail("Usage: TILEVIEWPROBE retail.exe");
    g_retail=MapRetail(argv[1]);
    Patch(0x0040b8e0,BindRoadsideSprites); Patch(0x0040ccb0,BindRoadsideWallShapes); Patch(0x0040ccf0,BindTunnelArchShapes);
    for(i=0;i<0x1100;++i) g_anPerspectiveScale[i]=*(int *)(g_retail+0x6f098+i*4)=i*0x971713UL;
    for(test=0;test<65536;++test) {
        g_test=test;
        for(g_side=0;g_side<2;++g_side) {
            Seed(test);
            if(g_side) SetupTileView(g_tiles[0],g_items[0],g_context);
            else ((void (__fastcall *)(BYTE *,int *,int *))(g_retail+0x44630))(g_tiles[0],g_items[0],g_context);
            memcpy(g_itemCopies[g_side],g_items,sizeof(g_items)); memcpy(g_contextCopies[g_side],g_context,sizeof(g_context));
            memcpy(g_tileCopies[g_side],g_tiles,sizeof(g_tiles)); memcpy(g_bucketCopies[g_side],g_bucket,sizeof(g_bucket));
            g_state[g_side]=g_side?g_nFullDetailCutoffSegment:*(int *)(g_retail+0xba180);
        }
        if(g_count[0]!=g_count[1] || memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0])) ||
           memcmp(g_itemCopies[0],g_itemCopies[1],sizeof(g_items)) || memcmp(g_contextCopies[0],g_contextCopies[1],sizeof(g_context)) ||
           memcmp(g_tileCopies[0],g_tileCopies[1],sizeof(g_tiles)) || memcmp(g_bucketCopies[0],g_bucketCopies[1],sizeof(g_bucket)) || g_state[0]!=g_state[1]) {
            printf("Tile view setup case %d type %d differs\n",test,test%6);
            for(i=0;i<195;++i) if(((int *)g_itemCopies[0])[i]!=((int *)g_itemCopies[1])[i])
                printf("view %d offset %x: %08lx/%08lx\n",i/65,(i%65)*4,((int *)g_itemCopies[0])[i],((int *)g_itemCopies[1])[i]);
            Fail("Tile view setup differs");
        }
    }
    printf("Tile view setup: %d paired retail/C cases passed\n",test);
    World();
    return 0;
}
