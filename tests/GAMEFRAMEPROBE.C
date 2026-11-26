#include "RETAIL.H"
#include "../src/RACEWIRE.H"

BYTE g_bIsNetworkHost,g_bHasJoinedNetwork,g_bCopReleasePending,g_bCopAnnouncementPending;
DWORD g_dwFrameCounter,g_dwNetRemoteFrame;
extern DWORD g_dwNetPublishBits;
void __fastcall ProcessGameFrame(int nTicks);
static BYTE *g_retail;
static DWORD g_trace[2][512][4],g_count[2],g_state[2][7];
static int g_side,g_test;
#define ACTIVE(t,s,a) (*(t *)(g_side?(void *)&(s):(void *)(g_retail+(a)-0x400000)))
static DWORD *Log(int type)
{
    DWORD *p;if(g_count[g_side]>=512) Fail("Frame-loop trace overflow");
    p=g_trace[g_side][g_count[g_side]++];p[0]=type;
    p[1]=ACTIVE(DWORD,g_dwFrameCounter,0x4b7ecc);p[2]=ACTIVE(DWORD,g_dwNetRemoteFrame,0x4c3990);return p;
}
BYTE IsCopReleasePending(void) {Log(1);return ACTIVE(BYTE,g_bCopReleasePending,0x46cf20);}
BYTE IsCopAnnouncementPending(void) {Log(2);return ACTIVE(BYTE,g_bCopAnnouncementPending,0x46cf24);}
void __fastcall SetCopReleasePending(BYTE mode) {Log(3)[3]=mode;ACTIVE(BYTE,g_bCopReleasePending,0x46cf20)=mode;}
void ReleaseCopRacer(void) {Log(4);}
void LockNetworkState(void) {Log(5);ACTIVE(BYTE,g_bCopAnnouncementPending,0x46cf24)=0;}
void ProcessNetworkTransition(void) {Log(6);ACTIVE(BYTE,g_bCopAnnouncementPending,0x46cf24)=0;}
void ProcessGameTick(void)
{
    Log(7);
    if(g_test&0x1000) ACTIVE(BYTE,g_bHasJoinedNetwork,0x4c5b00)^=1;
    if(g_test&0x2000) ACTIVE(DWORD,g_dwFrameCounter,0x4b7ecc)+=1;
}
void *GetCodeEnd(void) {Log(8);return (void *)0x76543000;}
void *SelfReference(void) {Log(9);return (void *)0x12345000;}
int __fastcall SumMemoryRange(int *first,int *last) {DWORD *p=Log(10);p[1]=(DWORD)first;p[2]=(DWORD)last;return 42;}
void StartPerformanceTimer(void) {Log(11);}
void BroadcastPositionUpdates(void) {Log(12);if(g_test&0x800) ACTIVE(DWORD,g_dwNetPublishBits,0x4c5afc)^=3;}
void ReplicateNearbyRiders(void) {Log(13);}
void UpdateRenderList(void) {Log(14);}
static void Patch(DWORD a,void *f)
{
    BYTE *p=g_retail+a-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Seed(int test)
{
    static const DWORD frames[]={0,1,0x7fe,0x7ff,0xff8,0xff9,0xffa,0xfffffff0,0xffffffff};
    g_test=test;memset(g_trace[g_side],0,sizeof(g_trace[g_side]));g_count[g_side]=0;
    g_dwFrameCounter=*(DWORD *)(g_retail+0xb7ecc)=frames[(test/16)%9];
    g_dwNetRemoteFrame=*(DWORD *)(g_retail+0xc3990)=test*0x719733UL;
    g_dwNetPublishBits=*(DWORD *)(g_retail+0xc5afc)=(1UL<<((test/144)%8))-1;
    g_bCopReleasePending=g_retail[0x6cf20]=(BYTE)(test&1);g_bCopAnnouncementPending=g_retail[0x6cf24]=(BYTE)(test&2);
    g_bIsNetworkHost=g_retail[0xc5af9]=(BYTE)(test&4);g_bHasJoinedNetwork=g_retail[0xc5b00]=(BYTE)(test&8);
}
static void Snapshot(void)
{
    g_state[g_side][0]=ACTIVE(DWORD,g_dwFrameCounter,0x4b7ecc);g_state[g_side][1]=ACTIVE(DWORD,g_dwNetRemoteFrame,0x4c3990);
    g_state[g_side][2]=ACTIVE(DWORD,g_dwNetPublishBits,0x4c5afc);g_state[g_side][3]=ACTIVE(BYTE,g_bCopReleasePending,0x46cf20);
    g_state[g_side][4]=ACTIVE(BYTE,g_bCopAnnouncementPending,0x46cf24);g_state[g_side][5]=ACTIVE(BYTE,g_bHasJoinedNetwork,0x4c5b00);
    g_state[g_side][6]=g_count[g_side];
}
int main(int argc,char **argv)
{
    int test,i;
    if(argc!=2) Fail("Usage: GAMEFRAMEPROBE retail.exe");g_retail=MapRetail(argv[1]);
    Patch(0x432940,IsCopReleasePending);Patch(0x4329a0,IsCopAnnouncementPending);Patch(0x432930,SetCopReleasePending);
    Patch(0x407310,ReleaseCopRacer);Patch(0x432980,LockNetworkState);Patch(0x4329b0,ProcessNetworkTransition);
    Patch(0x44b3b0,ProcessGameTick);Patch(0x455580,GetCodeEnd);Patch(0x401000,SelfReference);
    Patch(0x44b5d0,SumMemoryRange);Patch(0x4163b0,StartPerformanceTimer);Patch(0x43cdb0,BroadcastPositionUpdates);
    Patch(0x44f040,ReplicateNearbyRiders);Patch(0x438450,UpdateRenderList);
    for(test=0;test<16384;++test) {
        for(g_side=0;g_side<2;++g_side) {
            Seed(test);
            if(g_side) ProcessGameFrame(test%20+1);else ((void (__fastcall *)(int))(g_retail+0x4b2e0))(test%20+1);
            Snapshot();
        }
        if(memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))||memcmp(g_state[0],g_state[1],sizeof(g_state[0]))) {
            printf("Game frame case %d differs\n",test);
            for(i=0;i<7;++i) if(g_state[0][i]!=g_state[1][i]) printf("state %d: %08lx/%08lx\n",i,g_state[0][i],g_state[1][i]);
            Fail("Game-frame retail comparison failed");
        }
    }
    printf("Frame catch-up, transition and publication cadence: 16384 paired retail/C cases passed\n");return 0;
}
