#include "RETAIL.H"
#include "../src/RACESYNC.H"
#include "../src/RACEINIT.H"
#include "../src/RACERLIFE.H"
#include "../src/PENDINGCOP.H"

// ProcessNetworkTransition @ 0x004329b0 now reads COPTRANSBSS's packed record.
// Seed and snapshot that same storage, not separate pre-merge scalar globals.
struct Racer *g_pPlayerRacer,*g_pCopRacer;
struct RacerTable g_apRacers;
BYTE g_bIsNetworkHost,g_bHasJoinedNetwork,g_bCopReleasePending,g_bCopAnnouncementPending;
WORD g_awClientInWorldMasks[8];signed char g_abNetworkRacerOwner[16];
BYTE g_abLocalPlayer[32];
DWORD g_adwCopBikeTemplate[26],g_adwCopRiderTemplate[26];
int g_anRacerNameLocaleIds[16],g_anCopNameLocaleIds[8],g_nLobbyStatus;
char **g_pLocaleStrings;
void __fastcall HandleCopRacerAnnouncement(BYTE *pTrack,char bName,BYTE bSource);
void ProcessNetworkTransition(void);
void __fastcall ClearRacerRaceState(BYTE *pBike);
void ProcessActiveRacers(void);
void AnnounceRaceExit(void);

static BYTE *g_retail,g_bikes[17][0x32c],g_riders[17][0x32c],g_states[17][0x200],g_track[64];
static char *g_strings[512];
static DWORD g_trace[2][128][9],g_count[2],g_values[2][66];
static BYTE g_saved[2][sizeof(g_bikes)+sizeof(g_riders)+sizeof(g_states)];
static int g_side,g_test;
#define ACTIVE(t,s,a) (*(t *)(g_side?(void *)&(s):(void *)(g_retail+(a)-0x400000)))
static DWORD *Log(int type)
{
    DWORD *p;
    if(g_count[g_side]>=128) Fail("Cop trace overflow");
    p=g_trace[g_side][g_count[g_side]++];p[0]=type;return p;
}
void ReleaseCopRacer(void) {Log(1);ACTIVE(BYTE *,g_pCopRacer,0x4642dc)=0;}
void LockNetworkState(void) {Log(2);ACTIVE(BYTE,g_bCopAnnouncementPending,0x46cf24)=0;}
struct Racer *__fastcall CreateBikeRiderPair(BYTE *bt,BYTE *rt,BYTE *track,int x,int kind,char racer,BYTE slot)
{
    DWORD *p=Log(3);
    p[1]=bt==(g_side?(BYTE *)g_adwCopBikeTemplate:g_retail+0x64310);
    p[2]=rt==(g_side?(BYTE *)g_adwCopRiderTemplate:g_retail+0x64378);
    p[3]=(DWORD)track;p[4]=x;p[5]=kind;p[6]=(BYTE)racer;p[7]=slot;
    p[8]=ACTIVE(int,g_anRacerNameLocaleIds[9],0x4641ac);
    return g_test&0x200?0:(struct Racer *)g_bikes[16];
}
int GetNetworkClientCount(void) {Log(4);return g_test%9;}
void __fastcall UpdateRacerReadyState(BYTE *bike,char ready)
{
    DWORD *p=Log(5);p[1]=(DWORD)bike;p[2]=(BYTE)ready;p[3]=(DWORD)ACTIVE(BYTE *,g_pCopRacer,0x4642dc);
    bike[0x300]=(BYTE)ready;
}
char __fastcall IsNetworkClientRacing(int client) {Log(6)[1]=client;return (char)((g_test>>(client%13))&1);}
struct Racer *__fastcall FindRacerById(int client) {Log(7)[1]=client;return g_test&0x400?0:(struct Racer *)g_bikes[client%16];}
struct RoadTile *__fastcall StepTileByDistance(struct RoadTile *tile,int distance)
{
    DWORD *p=Log(8);p[1]=(DWORD)tile;p[2]=distance;
    if(g_test&0x800) {ACTIVE(BYTE,g_PendingCopAnnouncement.bSource,0x49763e)=5;ACTIVE(BYTE,g_PendingCopAnnouncement.bCopName,0x497643)=7;}
    return (struct RoadTile *)(g_track+16);
}
char CheckAllRacersRaceReady(void) {Log(9);return (char)(g_test&0x20?1:0);}
void __fastcall SetCopReleasePending(BYTE mode) {Log(10)[1]=mode;ACTIVE(BYTE,g_bCopReleasePending,0x46cf20)=mode;}
void PublishCopState(void) {Log(11);}
void __fastcall ReassignRacerOwner(int racer) {Log(12)[1]=racer;}
void __fastcall SendRacerStatus(BYTE *bike) {Log(13)[1]=(DWORD)bike;}
void BroadcastPositionUpdates(void) {Log(14);if(g_test&0x1000) ACTIVE(BYTE,g_abLocalPlayer[0],0x4b8a10)=7;}
void __fastcall RouteNetworkMessage(int client,DWORD tag,const void *data,DWORD size)
{
    DWORD *p=Log(15);p[1]=client;p[2]=tag;p[3]=size;p[4]=*(BYTE *)data;
}
void __cdecl AppendChatLog(const char *text,...) {Log(16)[1]=(DWORD)text;}
static void Patch(DWORD a,void *fn)
{
    BYTE *p=g_retail+a-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)fn-(DWORD)(p+5);FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Seed(int test,int phase)
{
    int i,j;
    g_test=test;memset(g_trace[g_side],0,sizeof(g_trace[g_side]));g_count[g_side]=0;
    for(i=0;i<17;++i) {
        for(j=0;j<0x32c/4;++j) {((DWORD *)g_bikes[i])[j]=test*43717UL+i+j;((DWORD *)g_riders[i])[j]=test*577UL+i-j;}
        for(j=0;j<0x200/4;++j) ((DWORD *)g_states[i])[j]=test*3919UL+i*17+j;
        *(BYTE **)(g_bikes[i]+0x2fc)=g_riders[i];*(BYTE **)(g_bikes[i]+0x2c)=g_track;
        *(BYTE **)(g_riders[i]+0x1d8)=g_states[i];*(int *)(g_riders[i]+0x1fc)=test%19-5;
        *(int *)(g_bikes[i]+0x324)=(test+i)%4-1;
        g_bikes[i][0x328]=(BYTE)(i<8?i:15);
        g_states[i][0x165]=(BYTE)((test+i)%10);
        if(i<16) {((BYTE **)&g_apRacers)[i]=g_bikes[i];((BYTE **)&g_apRacers)[i+16]=g_riders[i];}
    }
    if(phase==3||phase==4) for(i=1;i<15;++i) if(test&(1<<(i%13))) ((BYTE **)&g_apRacers)[i]=0;
    memcpy(g_retail+0xc7f70,&g_apRacers,sizeof(g_apRacers));
    g_pPlayerRacer=*(BYTE **)(g_retail+0x642d8)=(phase>=3&&(test&0x100))?0:g_bikes[0];
    g_pCopRacer=*(BYTE **)(g_retail+0x642dc)=test&1?g_bikes[test%16]:0;
    for(i=0;i<16;++i) g_abNetworkRacerOwner[i]=(signed char)((test>>(i%12))&1?0:7);
    for(i=0;i<8;++i) g_awClientInWorldMasks[i]=(WORD)(test*7919UL+i*8191);
    memcpy(g_retail+0xc4fb0,g_abNetworkRacerOwner,16);memcpy(g_retail+0xc4e20,g_awClientInWorldMasks,16);
    g_bIsNetworkHost=g_retail[0xc5af9]=(BYTE)((test>>1)&1);
    g_bHasJoinedNetwork=g_retail[0xc5b00]=(BYTE)((test>>2)&1);
    g_bCopReleasePending=g_retail[0x6cf20]=3;g_bCopAnnouncementPending=g_retail[0x6cf24]=5;
    g_PendingCopAnnouncement.bSource=g_retail[0x9763e]=(BYTE)(test%16);
    g_PendingCopAnnouncement.bCopName=g_retail[0x97643]=(BYTE)(test%8);
    g_PendingCopAnnouncement.dwDistance=*(DWORD *)(g_retail+0x9763f)=test*7731UL;
    for(i=0;i<8;++i) g_anCopNameLocaleIds[i]=350+i;
    memcpy(g_retail+0x64410,g_anCopNameLocaleIds,sizeof(g_anCopNameLocaleIds));
    for(i=0;i<16;++i) g_anRacerNameLocaleIds[i]=test+i;
    memcpy(g_retail+0x64188,g_anRacerNameLocaleIds,sizeof(g_anRacerNameLocaleIds));
    memset(g_abLocalPlayer,0,sizeof(g_abLocalPlayer));g_abLocalPlayer[0]=(BYTE)(test%8);g_abLocalPlayer[2]=(BYTE)(test%5);
    memcpy(g_retail+0xb8a10,g_abLocalPlayer,sizeof(g_abLocalPlayer));
    g_nLobbyStatus=*(int *)(g_retail+0x6c448)=test;
    for(i=0;i<512;++i) g_strings[i]="race exit";
    g_pLocaleStrings=*(char ***)(g_retail+0x75378)=g_strings;
}
static void Snapshot(void)
{
    memcpy(g_saved[g_side],g_bikes,sizeof(g_bikes));memcpy(g_saved[g_side]+sizeof(g_bikes),g_riders,sizeof(g_riders));
    memcpy(g_saved[g_side]+sizeof(g_bikes)+sizeof(g_riders),g_states,sizeof(g_states));
    memcpy(g_values[g_side],g_side?(BYTE *)&g_apRacers:g_retail+0xc7f70,sizeof(g_apRacers));
    memcpy(g_values[g_side]+32,g_side?(BYTE *)g_abNetworkRacerOwner:g_retail+0xc4fb0,16);
    memcpy(g_values[g_side]+36,g_side?(BYTE *)g_awClientInWorldMasks:g_retail+0xc4e20,16);
    memcpy(g_values[g_side]+40,g_side?(BYTE *)g_anRacerNameLocaleIds:g_retail+0x64188,64);
    g_values[g_side][56]=(DWORD)ACTIVE(BYTE *,g_pCopRacer,0x4642dc);
    g_values[g_side][57]=ACTIVE(BYTE,g_bCopReleasePending,0x46cf20);g_values[g_side][58]=ACTIVE(BYTE,g_bCopAnnouncementPending,0x46cf24);
    g_values[g_side][59]=ACTIVE(BYTE,g_PendingCopAnnouncement.bSource,0x49763e);g_values[g_side][60]=ACTIVE(BYTE,g_PendingCopAnnouncement.bCopName,0x497643);
    g_values[g_side][61]=ACTIVE(DWORD,g_PendingCopAnnouncement.dwDistance,0x49763f);g_values[g_side][62]=g_count[g_side];
    g_values[g_side][63]=ACTIVE(int,g_nLobbyStatus,0x46c448);g_values[g_side][64]=ACTIVE(BYTE,g_abLocalPlayer[0],0x4b8a10);
    g_values[g_side][65]=0;
}
int main(int argc,char **argv)
{
    int phase,test,i;
    if(argc!=2) Fail("Usage: NETCOPPROBE retail.exe");
    g_retail=MapRetail(argv[1]);
    Patch(0x407310,ReleaseCopRacer);Patch(0x432980,LockNetworkState);Patch(0x405990,CreateBikeRiderPair);
    Patch(0x431840,GetNetworkClientCount);Patch(0x431960,UpdateRacerReadyState);Patch(0x42fb20,IsNetworkClientRacing);
    Patch(0x43c770,FindRacerById);Patch(0x449910,StepTileByDistance);
    Patch(0x43cdb0,BroadcastPositionUpdates);Patch(0x430530,RouteNetworkMessage);Patch(0x42f920,AppendChatLog);
    Patch(0x432930,SetCopReleasePending);Patch(0x4320d0,PublishCopState);Patch(0x432210,CheckAllRacersRaceReady);
    Patch(0x431e00,ReassignRacerOwner);Patch(0x431ce0,SendRacerStatus);
    for(phase=0;phase<5;++phase) for(test=0;test<8192;++test) {
        for(g_side=0;g_side<2;++g_side) {
            Seed(test,phase);
            if(phase==0) {
                if(g_side) HandleCopRacerAnnouncement(g_track,(char)(test%8),(BYTE)(test%8));
                else ((void (__fastcall *)(BYTE *,char,BYTE))(g_retail+0x6ee0))(g_track,(char)(test%8),(BYTE)(test%8));
            } else if(phase==1) {
                if(g_side) ProcessNetworkTransition();else ((void (*)(void))(g_retail+0x329b0))();
            } else if(phase==2) {
                if(g_side) ClearRacerRaceState(g_bikes[test%16]);else ((void (__fastcall *)(BYTE *))(g_retail+0x322e0))(g_bikes[test%16]);
            } else if(phase==3) {
                if(g_side) ProcessActiveRacers();else ((void (*)(void))(g_retail+0x32270))();
            } else {
                if(g_side) AnnounceRaceExit();else ((void (*)(void))(g_retail+0x30e00))();
            }
            Snapshot();
        }
        if(memcmp(g_values[0],g_values[1],sizeof(g_values[0]))||memcmp(g_saved[0],g_saved[1],sizeof(g_saved[0]))||memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))) {
            printf("Cop/exit phase %d case %d differs\n",phase,test);
            for(i=0;i<66;++i) if(g_values[0][i]!=g_values[1][i]) printf("state %d: %08lx/%08lx\n",i,g_values[0][i],g_values[1][i]);
            Fail("Cop/exit retail comparison failed");
        }
    }
    printf("Network cop construction, transition and race exit: 40960 paired retail/C cases passed\n");return 0;
}
