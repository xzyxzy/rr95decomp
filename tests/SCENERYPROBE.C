#include "RETAIL.H"
#include "../src/RENDERNODE.H"
#include "../src/RENDERVIEW.H"
#include "../src/CAMERAFRAME.H"
#include "../src/ANIMLOOK.H"

enum { SCENERY_DYNAMIC_FRAME = 0xbc614e };
int __fastcall InterpolateXPosition(int *pNode, int nColumn, int nRow);
int __fastcall InterpolateYPosition(int *pNode, int nColumn, int nRow);
int __fastcall CalculateBaseX(int *pNode, int nRow);
int __fastcall CalculateBaseY(int *pNode, int nRow);
DWORD *__fastcall PushScaledSpriteNode(DWORD *pTemplate, int *pSpan);
void __fastcall ProjectScenerySprite(int *pView, BYTE *pList, int nIndex, char bResolved);

int g_anPerspectiveScale[0x1100], g_nViewWidth, g_nViewHeight, g_anRenderCameraSnapshot[10];
DWORD g_adwReciprocalTable[1024], *g_pDefaultRenderTemplate, *g_pRenderPoolFirstEmptySlot, *g_pRenderPoolTailSlot;
static BYTE *g_retail;
static int g_side,g_tests,g_case,g_calls,g_fail,g_swapCache;
static DWORD g_seed;
static DWORD g_pool[4][RENDER_NODE_DWORDS],g_template[RENDER_NODE_DWORDS],g_frame[7],g_descriptor[32];
static BYTE g_cache[2][0x200],g_sprites[0x54],g_tile[0x200],g_shape[16];
static int g_item[65],g_next[65],g_context[8],g_anchor[2],g_trace[2][128];
static struct Snapshot {
    DWORD pool[4][RENDER_NODE_DWORDS],templateWords[RENDER_NODE_DWORDS];
    BYTE cache[2][0x200],sprites[0x54];
    int trace[128],calls,cursor;
} g_results[2];
static DWORD Next(void) { g_seed=g_seed*1664525UL+1013904223UL;return g_seed; }
static void Event(int n) { if(g_calls==128) Fail("Scenery trace overflow");g_trace[g_side][g_calls++]=n; }
static void Patch(DWORD a,void *f)
{
    BYTE *p=g_retail+a-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
// DISPCEL.obj holds the real one; the probe sends both sides to this one.
void FlushRenderPool(void);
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
static void ProbeFlushRenderPool(void)
{
    Event(1);
    if(g_side) g_pRenderPoolFirstEmptySlot=g_pool[1];else *(DWORD **)(g_retail+0x9e660)=g_pool[1];
}
void *__fastcall GetMafEntry(DWORD entry,DWORD table)
{
    Event(2);Event(entry);Event(table);return g_fail==1?0:(void *)g_shape;
}
void *__fastcall GetMafLeaf(DWORD entry,DWORD table,DWORD leaf)
{
    Event(3);Event(entry);Event(table);Event(leaf);return g_fail==1?0:(void *)g_shape;
}
struct ShapeFrame *__fastcall SelectShapeFrameRecord(struct AnimShape *shape,int frame)
{
    if((BYTE *)shape!=g_shape || frame!=2) Fail("Scenery shape lookup differs");Event(4);
    if(g_swapCache) g_item[63]=(int)g_cache[1];
    if(g_fail==2) return 0;
    g_template[2]=g_frame[1];
    g_template[15]=g_adwReciprocalTable[g_frame[5]];g_template[16]=g_adwReciprocalTable[g_frame[6]];
    return (struct ShapeFrame *)g_frame;
}
static void Reset(int seed)
{
    int i;g_seed=seed;g_calls=0;memset(g_trace[g_side],0,sizeof(g_trace[0]));
    for(i=0;i<sizeof(g_pool)/4;++i) ((DWORD *)g_pool)[i]=Next();
    for(i=0;i<RENDER_NODE_DWORDS;++i) g_template[i]=Next();
    memset(g_cache,0,sizeof(g_cache));memset(g_sprites,0x65,sizeof(g_sprites));
    memset(g_descriptor,0,sizeof(g_descriptor));memset(g_context,0,sizeof(g_context));
    memset(g_item,0,sizeof(g_item));memset(g_next,0,sizeof(g_next));
    for(i=0;i<1024;++i) g_adwReciprocalTable[i]=(DWORD)i;
    g_adwReciprocalTable[32]=0x80000005UL;g_adwReciprocalTable[64]=0x80000006UL;
    for(i=0;i<0x1100;++i) g_anPerspectiveScale[i]=0x10000/(1+i);
    g_nViewWidth=(seed&1)?320:640;g_nViewHeight=(seed&1)?240:480;
    memset(g_anRenderCameraSnapshot,0,sizeof(g_anRenderCameraSnapshot));
    g_nRenderCameraX=seed%700-350;g_nRenderCameraY=seed%101-50;
    g_item[0]=(int)g_next;g_item[2]=(int)g_context;g_item[3]=(int)g_tile;g_item[63]=(int)g_cache[0];
    g_item[4]=(int)(Next()%1200)-600;g_item[5]=(int)(Next()%200)-100;g_item[6]=Next()%5000;
    g_next[4]=g_item[4]+17;g_next[5]=g_item[5]-11;g_context[4]=(seed%3)?0x700000:0x2000000;
    g_frame[0]=(DWORD)g_template;g_frame[1]=(DWORD)g_descriptor;g_frame[2]=(DWORD)g_anchor;
    g_frame[3]=0x12345678;g_frame[4]=(seed%3)?0x88:0;g_frame[5]=32;g_frame[6]=64;
    g_descriptor[0]=(seed&2)?SCENERY_DYNAMIC_FRAME:0;
    ((short *)g_descriptor)[2]=-7;((short *)g_descriptor)[3]=-3;((short *)g_descriptor)[4]=41;((short *)g_descriptor)[5]=61;
    g_descriptor[3]=0xa5a5a5a5;g_anchor[0]=(int)(Next()%30)-15;g_anchor[1]=Next()%80;
    g_template[15]=32;g_template[16]=64;
    g_sprites[2]=(BYTE)(seed%255);g_sprites[3]=0x45;g_sprites[4]=(BYTE)(seed&7);
    for(i=0;i<8;++i) { ((int *)(g_sprites+12))[i]=i*100-300;((int *)(g_sprites+44))[i]=i*7-25; }
    g_pDefaultRenderTemplate=g_template;g_pRenderPoolFirstEmptySlot=g_pool[(seed&8)?3:0];g_pRenderPoolTailSlot=g_pool[2];
    g_fail=seed%7;g_swapCache=(seed&16)!=0;
}
static void ToRetail(void)
{
    memcpy(g_retail+0x6f098,g_anPerspectiveScale,sizeof(g_anPerspectiveScale));
    memcpy(g_retail+0xb6e70,g_adwReciprocalTable,sizeof(g_adwReciprocalTable));
    memcpy(g_retail+0xbc7d0,g_anRenderCameraSnapshot,sizeof(g_anRenderCameraSnapshot));
    *(int *)(g_retail+0x6667c)=g_nViewWidth;*(int *)(g_retail+0x66678)=g_nViewHeight;
    *(DWORD **)(g_retail+0xb7e74)=g_pDefaultRenderTemplate;*(DWORD **)(g_retail+0x9e660)=g_pRenderPoolFirstEmptySlot;*(DWORD **)(g_retail+0x9e668)=g_pRenderPoolTailSlot;
}
static void Capture(void)
{
    struct Snapshot *s=&g_results[g_side];
    memset(s,0,sizeof(*s));memcpy(s->pool,g_pool,sizeof(g_pool));memcpy(s->templateWords,g_template,sizeof(g_template));
    memcpy(s->cache,g_cache,sizeof(g_cache));memcpy(s->sprites,g_sprites,sizeof(g_sprites));memcpy(s->trace,g_trace[g_side],sizeof(s->trace));
    s->calls=g_calls;s->cursor=(int)(g_side?g_pRenderPoolFirstEmptySlot:*(DWORD **)(g_retail+0x9e660));
}
static void Compare(const char *kind)
{
    if(memcmp(g_results,g_results+1,sizeof(g_results[0]))) {
        int i;BYTE *a=(BYTE *)g_results,*b=(BYTE *)(g_results+1);
        for(i=0;i<sizeof(g_results[0]);++i) if(a[i]!=b[i]) break;
        fprintf(stderr,"%s case %d first difference %d: %02x/%02x\n",kind,g_case,i,a[i],b[i]);Fail("Scenery differs");
    }
    ++g_tests;
}
static void Projection(void)
{
    int idx,individual;
    for(g_case=0;g_case<16384;++g_case) {
        for(g_side=0;g_side<2;++g_side) {
            Reset(g_case);idx=g_case%4;individual=g_case&1;
            if(g_case&4) {
                if(individual) *(DWORD **)(g_cache[0]+0x78+idx*12)=g_frame;else *(DWORD **)(g_cache[0]+0x64)=g_frame;
            }
            if(g_case&32) {
                if(individual) *(BYTE **)(g_cache[0]+0x68+idx*4)=g_shape;else *(BYTE **)(g_cache[0]+0x58)=g_shape;
            }
            if(g_fail==3) g_frame[0]=0;
            ToRetail();
            if(g_side) ProjectScenerySprite(g_item,g_sprites,idx,(char)individual);
            else ((void (__fastcall *)(int *,BYTE *,int,char))(g_retail+0x4b630))(g_item,g_sprites,idx,(char)individual);
            Capture();
        }
        Compare("projection");
    }
}
static void Nodes(void)
{
    int span[4],i;DWORD *out[2];
    for(g_case=0;g_case<16384;++g_case) {
        for(g_side=0;g_side<2;++g_side) {
            Reset(g_case);
            for(i=0;i<4;++i) span[i]=Next();
            g_template[15]=(g_case&1)?0x80000000UL+(g_case%32):Next();
            g_template[16]=(g_case&2)?0x80000000UL+(g_case%32):Next();
            ToRetail();
            out[g_side]=g_side?PushScaledSpriteNode(g_case%3?g_template:0,span):((DWORD *(__fastcall *)(DWORD *,int *))(g_retail+0x50960))(g_case%3?g_template:0,span);
            Capture();
        }
        if(out[0]!=out[1]) Fail("Perspective node identity differs");Compare("node");
    }
}
static void Interpolation(void)
{
    int words[12],i,column,row,a[4],b[4];g_seed=1;
    for(g_case=0;g_case<32768;++g_case) {
        for(i=0;i<12;++i) words[i]=Next();column=Next();row=Next();
        a[0]=((int (__fastcall *)(int *,int,int))(g_retail+0xfec0))(words,column,row);b[0]=InterpolateXPosition(words,column,row);
        a[1]=((int (__fastcall *)(int *,int,int))(g_retail+0xfef0))(words,column,row);b[1]=InterpolateYPosition(words,column,row);
        a[2]=((int (__fastcall *)(int *,int))(g_retail+0xff20))(words,row);b[2]=CalculateBaseX(words,row);
        a[3]=((int (__fastcall *)(int *,int))(g_retail+0xff30))(words,row);b[3]=CalculateBaseY(words,row);
        if(memcmp(a,b,sizeof(a))) Fail("Node interpolation differs");++g_tests;
    }
}
int main(int argc,char **argv)
{
    if(argc!=2) Fail("Usage: SCENERYPROBE retail.exe");g_retail=MapRetail(argv[1]);
    Patch(0x00450420,ProbeFlushRenderPool);RedirectOwn(FlushRenderPool,ProbeFlushRenderPool);Patch(0x0044ac00,GetMafEntry);Patch(0x0044acd0,GetMafLeaf);Patch(0x0040b750,SelectShapeFrameRecord);
    Interpolation();Nodes();Projection();
    printf("Scenery projection and perspective nodes: %d paired retail/C cases passed\n",g_tests);return 0;
}

// What MAF.obj and DISPCEL.obj call beyond this probe: none of it runs here.
DWORD *__fastcall PoolAlloc(unsigned int nBytes) { Fail("Unexpected cel allocation"); return 0; }
void __fastcall PoolFree(void *pAllocation) { Fail("Unexpected cel release"); }
void __fastcall SetRenderDimensions(DWORD dwX, DWORD dwY, DWORD dwWidth, DWORD dwHeight) { Fail("Unexpected viewport change"); }
DWORD __fastcall BuildSceneRenderList(struct RenderNode *pList) { Fail("Unexpected render list"); return 0; }
void __fastcall GetSinCosForAngle(DWORD dwAngle, int *pSin, int *pCos) { Fail("Unexpected cel rotation"); }
