#include "RETAIL.H"
#include "../src/RACECOLL.H"
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall HandleTileHazardCollision(struct Entity *pEntity, struct TileHazard *pHazard, struct CollisionBox *pBounds);

DWORD g_dwFrameCounter;
// The production definition is in SOUND.obj, outside this isolated probe's link.
struct Entity g_SyntheticCollisionBody;
static BYTE *g_retail;
static BYTE g_entities[18][0x32c], g_tiles[18][0x200];
static int g_boxes[4][4], g_gateBoxes[2][4][4];
static BYTE g_saved[2][sizeof(g_entities)], g_static[2][0x1a8];
static DWORD g_trace[2][1024][4], g_count[2], g_state[2][2];
static int g_side, g_test;
static unsigned long g_cases;
static DWORD g_random;
static DWORD Random(void) { g_random=g_random*1664525UL+1013904223UL;return g_random; }
static DWORD Normalize(DWORD p)
{
    if(p==(DWORD)&g_SyntheticCollisionBody||p==(DWORD)(g_retail+0xc3e90)) return 0x4c3e90;
    return p;
}
static DWORD *Log(DWORD kind)
{
    DWORD *p;
    if(g_count[g_side]>=1024) Fail("Collision trace overflow");
    p=g_trace[g_side][g_count[g_side]++];p[0]=kind;return p;
}
void __fastcall MoveRacerForward(BYTE *p,int distance,BYTE camera)
{
    DWORD *e=Log(1);e[1]=Normalize((DWORD)p);e[2]=distance;e[3]=camera;
    *(int *)(p+0x1c)+=distance;
    if(g_test&0x8000) *(int *)(p+0x28)+=distance*256;
}
static void __fastcall Contact(struct Entity *pEntity)
{
    BYTE *p=(BYTE *)pEntity;
    DWORD *e=Log(2);e[1]=(DWORD)p;e[2]=Normalize(*(DWORD *)(p+0x1a0));e[3]=p[0x19c];
    ++*(DWORD *)(p+0x1a8);
    if(g_test&0x4000) *(DWORD *)(p+0x1a4)=0;
}
static void Patch(DWORD a,void *f)
{
    BYTE *p=g_retail+a-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Seed(int test)
{
    int i,j;
    g_test=test;g_random=test*7919UL+331;
    memset(g_entities,0,sizeof(g_entities));memset(g_tiles,0,sizeof(g_tiles));
    memset(g_trace[g_side],0,sizeof(g_trace[g_side]));g_count[g_side]=0;
    g_dwFrameCounter=*(DWORD *)(g_retail+0xb7ecc)=test%23;
    for(i=0;i<18;++i) {
        int *p=(int *)g_entities[i];
        for(j=0x1c/4;j<0x44/4;++j) p[j]=(int)(Random()%0x20001)-0x10000;
        p[0x1c/4]=(int)(Random()%1025)-512;
        p[0x20/4]=test&1?0:(int)(Random()%0x4001)-0x2000;
        p[0x28/4]=(int)(Random()%0x20001)-0x10000;
        p[0x174/4]=(Random()%0x2000)+1;
        p[0x178/4]=(Random()%256)+1;
        p[0x17c/4]=Random()%0x8000+1;
        p[0x194/4]=Random()%256+1;
        p[0x108/4]=Random()%0x400001-0x200000;
        p[0x10c/4]=Random()%0x400001-0x200000;
        p[0x110/4]=Random()%0x400001-0x200000;
        p[0xc4/4]=1<<(Random()%6);
        p[0x10/4]=test&2?g_dwFrameCounter:g_dwFrameCounter-1;
        g_entities[i][0xc0]=(BYTE)(test>>((i+1)%12));
        g_tiles[i][0x36]=(BYTE)((test+i)%4);
        *(BYTE **)(g_entities[i]+0x2c)=g_tiles[i];
        *(BYTE **)(g_entities[i]+0x140)=g_tiles[i];
        *(CollisionCallback *)(g_entities[i]+0x1a4)=test&4?Contact:0;
        if(test%7==0) memcpy(g_entities[i]+0x30,g_entities[i]+0x1c,20);
    }
    for(i=0;i<0x1a8/4;++i) {
        ((int *)&g_SyntheticCollisionBody)[i]=(int)Random();
        ((int *)(g_retail+0xc3e90))[i]=((int *)&g_SyntheticCollisionBody)[i];
    }
    g_bCollisionResolved=*(BYTE *)(g_retail+0x977b4)=(BYTE)test;
}
static void Snapshot(DWORD fault)
{
    int i;
    memcpy(g_saved[g_side],g_entities,sizeof(g_entities));
    for(i=0;i<18;++i) {
        DWORD *p=(DWORD *)(g_saved[g_side]+i*0x32c+0x1a0);*p=Normalize(*p);
    }
    memcpy(g_static[g_side],g_side?(BYTE *)&g_SyntheticCollisionBody:g_retail+0xc3e90,0x1a8);
    g_state[g_side][0]=g_side?g_bCollisionResolved:*(BYTE *)(g_retail+0x977b4);
    g_state[g_side][1]=fault;
}
static void Check(const char *name,int test)
{
    int i;
    if(memcmp(g_saved[0],g_saved[1],sizeof(g_saved[0]))||
       memcmp(g_static[0],g_static[1],sizeof(g_static[0]))||
       memcmp(g_state[0],g_state[1],sizeof(g_state[0]))||g_count[0]!=g_count[1]||
       memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))) {
        printf("%s collision case %d differs, traces %lu/%lu faults %08lx/%08lx\n",name,test,g_count[0],g_count[1],g_state[0][1],g_state[1][1]);
        for(i=0;i<sizeof(g_saved[0])/4;++i) if(((DWORD *)g_saved[0])[i]!=((DWORD *)g_saved[1])[i])
            printf("entity %d offset %x: %08lx/%08lx\n",i*4/0x32c,i*4%0x32c,((DWORD *)g_saved[0])[i],((DWORD *)g_saved[1])[i]);
        for(i=0;i<0x1a8/4;++i) if(((DWORD *)g_static[0])[i]!=((DWORD *)g_static[1])[i])
            printf("static offset %x: %08lx/%08lx\n",i*4,((DWORD *)g_static[0])[i],((DWORD *)g_static[1])[i]);
        Fail("Collision comparison failed");
    }
    ++g_cases;
}
static void Pairs(void)
{
    int test;DWORD fault;
    for(test=0;test<131072;++test) {
        for(g_side=0;g_side<2;++g_side) {
            Seed(test);
            if(test%31==0) *(BYTE **)(g_entities[0]+0x144)=g_entities[1];
            if(test%37==0) *(BYTE **)(g_entities[1]+0x144)=g_entities[0];
            if(test%41==0) *(int *)(g_entities[1]+0x194)=-*(int *)(g_entities[0]+0x194);
            fault=0;
            __try {
                if(g_side) ResolveCollision((struct Entity *)g_entities[0],(struct Entity *)g_entities[1]);
                else ((void (__fastcall *)(BYTE *,BYTE *))(g_retail+0x36a40))(g_entities[0],g_entities[1]);
            } __except(EXCEPTION_EXECUTE_HANDLER) {fault=GetExceptionCode();}
            Snapshot(fault);
        }
        Check("pair",test);
    }
}
static void Boundaries(void)
{
    int test,i,j,kind;int bounds[4];DWORD fault;
    for(test=0;test<65536;++test) {
        kind=test%3;
        for(g_side=0;g_side<2;++g_side) {
            Seed(test);
            g_tiles[0][0x60]=(BYTE)(test%5);
            g_tiles[0][0x61]=(BYTE)((test/5)%5);
            g_tiles[0][0x3d]=(BYTE)((test/25)%3);
            *(int **)(g_tiles[0]+0x68)=&g_boxes[0][0];
            *(DWORD *)(g_tiles[0]+0xac)=test&0x4000;
            for(i=0;i<4;++i) {
                *(int *)(g_tiles[0]+0x6c+i*4)=(int)(Random()%4097)-2048;
                g_boxes[i][0]=(int)(Random()%0x10001)-0x8000;
                g_boxes[i][1]=(int)(Random()%0x10001)-0x8000;
                g_boxes[i][2]=g_boxes[i][0]+Random()%0x10001;
                g_boxes[i][3]=g_boxes[i][1]+Random()%0x10001;
            }
            for(i=0;i<2;++i) {
                BYTE *gate=g_tiles[0]+0x40+i*16;
                gate[2]=(BYTE)((test/75)%5);gate[3]=(BYTE)((test/375)%5);
                *(int **)(gate+4)=&g_gateBoxes[i][0][0];*(int *)(gate+8)=(int)(Random()%129)-64;
                for(j=0;j<4;++j) {
                    g_gateBoxes[i][j][0]=(int)(Random()%0x10001)-0x8000;
                    g_gateBoxes[i][j][1]=(int)(Random()%0x10001)-0x8000;
                    g_gateBoxes[i][j][2]=g_gateBoxes[i][j][0]+Random()%0x10001;
                    g_gateBoxes[i][j][3]=g_gateBoxes[i][j][1]+Random()%0x10001;
                }
            }
            memcpy(bounds,g_boxes[0],16);fault=0;
            __try {
                if(kind==0) {
                    if(g_side) CheckRoadsideObjectCollisions((struct Entity *)g_entities[0]);
                    else ((void (__fastcall *)(BYTE *))(g_retail+0x373f0))(g_entities[0]);
                } else if(kind==1) {
                    if(g_side) HandleTileHazardCollision((struct Entity *)g_entities[0],(struct TileHazard *)(g_tiles[0]+0x40),(struct CollisionBox *)bounds);
                    else ((void (__fastcall *)(BYTE *,BYTE *,int *))(g_retail+0x37750))(g_entities[0],g_tiles[0]+0x40,bounds);
                } else {
                    if(g_side) CollideWithFixedObstacle((struct Entity *)g_entities[0],test%4097-2048,(struct CollisionBox *)bounds);
                    else ((void (__fastcall *)(BYTE *,int,int *))(g_retail+0x37660))(g_entities[0],test%4097-2048,bounds);
                }
            } __except(EXCEPTION_EXECUTE_HANDLER) {fault=GetExceptionCode();}
            memcpy(g_entities[17],bounds,16);
            Snapshot(fault);
        }
        Check("boundary",test);
    }
}
static void Scan(void)
{
    int test,i,count;ObjNode *head;DWORD fault;
    for(test=0;test<32768;++test) {
        count=test%16;
        for(g_side=0;g_side<2;++g_side) {
            Seed(test);head=(ObjNode *)g_entities[0];
            for(i=0;i<count+2;++i) {
                *(BYTE **)g_entities[i]=i==count+1?0:g_entities[i+1];
                *(BYTE **)(g_entities[i]+4)=i?g_entities[i-1]:0;
                *(int *)(g_entities[i]+0x1c)=i*64-512;
                *(int *)(g_entities[i]+0x28)=(int)(Random()%8193)-4096;
                *(int *)(g_entities[i]+0x174)=4096;
                if(test&8) *(int *)(g_entities[i]+0x20)=0;
                *(DWORD *)(g_entities[i]+0x10)=test&2?g_dwFrameCounter:g_dwFrameCounter-1;
            }
            fault=0;
            __try {
                if(g_side) DetectCollisions(&head);
                else ((BYTE (__fastcall *)(ObjNode **))(g_retail+0x368f0))(&head);
            } __except(EXCEPTION_EXECUTE_HANDLER) {fault=GetExceptionCode();}
            Snapshot(fault);
        }
        Check("scan",test);
    }
}
int main(int argc,char **argv)
{
    if(argc!=2) Fail("Usage: COLLISIONPROBE retail.exe");
    g_retail=MapRetail(argv[1]);Patch(0x439270,MoveRacerForward);
    Pairs();Boundaries();Scan();
    printf("Collision response, roadside/gates and pair scanning: %lu paired cases passed\n",g_cases);
    return 0;
}
