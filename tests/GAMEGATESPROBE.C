#include "RETAIL.H"
#include "../src/RACEWIRE.H"

BYTE g_bIsNetworkHost,g_bHasJoinedNetwork,g_bCopReleasePending,g_abSessionRoster[0x108],g_abNetSendInputRecords[0x180];
DWORD g_dwFrameCounter,g_dwInputMask;
char HaveAllClientsFinished(void);
int CountActiveRacers(void);
BYTE IsCopReleasePending(void);
void __fastcall SendRacerInput(BYTE *pRacer);
static BYTE *g_retail,g_bike[0x32c],g_packets[2][0x180];
static DWORD g_trace[2][12][3],g_count[2],g_result[2];
static int g_side,g_test;

char __fastcall IsNetworkClientRacing(int client)
{
    DWORD *p=g_trace[g_side][g_count[g_side]++];
    p[0]=1;p[1]=client;
    return (g_test&(1<<client))?(char)(0x80|(g_test>>8)):0;
}
void __fastcall BroadcastNetworkDirty(BYTE tag,BYTE racer)
{
    DWORD *p=g_trace[g_side][g_count[g_side]++];
    p[0]=2;p[1]=tag;p[2]=racer;
}
static void Patch(DWORD a,void *f)
{
    BYTE *p=g_retail+a-0x400000;
    p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Seed(int test)
{
    int i;
    g_test=test;memset(g_trace[g_side],0,sizeof(g_trace[g_side]));g_count[g_side]=0;
    g_bIsNetworkHost=g_retail[0xc5af9]=(BYTE)(test&1);
    g_bHasJoinedNetwork=g_retail[0xc5b00]=(BYTE)((test>>1)&1);
    g_bCopReleasePending=g_retail[0x6cf20]=(BYTE)test;
    g_retail[0x6cf24]=(BYTE)~test;
    for(i=0;i<0x108;++i) g_abSessionRoster[i]=(BYTE)(test+i*7);
    for(i=0;i<8;++i) {
        g_abSessionRoster[i*32+7]=(test&(1<<(i+2)))?(BYTE)(i+1):0;
        g_abSessionRoster[i*32+6]=(test&(1<<(i+10)))?(BYTE)(0x80+i):0;
    }
    memcpy(g_retail+0x97300,g_abSessionRoster,sizeof(g_abSessionRoster));
    for(i=0;i<0x180;++i) g_abNetSendInputRecords[i]=(BYTE)(test*19+i);
    memcpy(g_retail+0xc2310,g_abNetSendInputRecords,sizeof(g_abNetSendInputRecords));
    g_dwFrameCounter=*(DWORD *)(g_retail+0xb7ecc)=test*0x213783UL;
    g_dwInputMask=*(DWORD *)(g_retail+0xb7ed0)=test*0x798467UL;
    g_bike[0x328]=(BYTE)((test>>2)%16);
}
int main(int argc,char **argv)
{
    int phase,test;
    if(argc!=2) Fail("Usage: GAMEGATESPROBE retail.exe");
    g_retail=MapRetail(argv[1]);Patch(0x42fb20,IsNetworkClientRacing);Patch(0x43c640,BroadcastNetworkDirty);
    for(phase=0;phase<4;++phase) for(test=0;test<(phase==0?262144:8192);++test) {
        for(g_side=0;g_side<2;++g_side) {
            Seed(test);g_result[g_side]=0;
            if(phase==0) g_result[g_side]=g_side?HaveAllClientsFinished():((char (*)(void))(g_retail+0x2fbd0))();
            if(phase==1) g_result[g_side]=g_side?CountActiveRacers():((int (*)(void))(g_retail+0x31870))();
            if(phase==2) g_result[g_side]=g_side?IsCopReleasePending():((BYTE (*)(void))(g_retail+0x32940))();
            if(phase==3) {
                if(g_side) SendRacerInput(g_bike);
                else ((void (__fastcall *)(BYTE *))(g_retail+0x403a0))(g_bike);
            }
            memcpy(g_packets[g_side],g_side?g_abNetSendInputRecords:g_retail+0xc2310,sizeof(g_abNetSendInputRecords));
        }
        if(g_result[0]!=g_result[1]||g_count[0]!=g_count[1]||
            memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))||memcmp(g_packets[0],g_packets[1],sizeof(g_packets[0]))) {
            printf("Game gates phase %d case %d differs\n",phase,test);Fail("Game gate comparison failed");
        }
    }
    printf("Roster gates, mode identity and input packets: 286720 paired retail/C cases passed\n");
    return 0;
}
