#include "RETAIL.H"
#include "../src/NETSTAGE.H"
#include "../src/RACESYNC.H"

struct Racer *g_pPlayerRacer,*g_pCopRacer;
struct RacerTable g_apRacers;
int g_nMaxRacerCount,g_nNetworkTransport;
BYTE g_bIsNetworkHost,g_bHasJoinedNetwork;
DWORD g_dwFrameCounter,g_dwNetTrafficPending,g_dwNetworkPaceDeadline,g_dwLatencyProbeFrame;
signed char g_abNetPaceCorrections[16];
struct NetworkTables g_NetworkTables;
BYTE g_abNetBikeMountState[16];
BYTE g_abNetStageFrames[0x260],g_abNetStageDirtyChallenge[8],g_abNetStageDirtySessionInWorld[8],g_abNetStageDirtyRemount[0x80],g_abNetStageDirtyTraffic[8],g_abNetStageDirtyPace[8];
BYTE g_abNetStageDirtyHazard[8],g_abNetStageDirtyDamage[0x80],g_abNetStageDirtySessionOwners[8],g_abNetStageDirtyOwnerAssign[0x80],g_abNetStageDirtyRacerStatus[0x80],g_abNetStageDirtyOwnerRequest[0x80];
BYTE g_abNetStageDirtyCopState[0x40],g_abNetStageDirtyLight[8],g_abNetStageDirtyBikePos[0x80],g_abNetStageDirtyInput[0x80],g_abNetStageDirtyRiderPos[0x80];
DWORD g_adwNetStageRecordCounts[8];
extern BYTE g_abNetStageDirtyUnusedTable[0x80],g_abNetStageDirtyTransitions[0x40],g_abNetRelayDirtyUnusedFlags[0x80];
RaceStatePacket g_abNetHazardRecords[8], g_abNetTrafficRecords[8], g_abNetPaceRecords[8], g_abNetLightRecords[8];
RaceStatePacket g_abNetQueueHazard[64], g_abNetQueueTrafficSnapshots[64], g_abNetQueueLight[64];
RaceStatePacket g_abNetSendDamage[16], g_abNetSendInputRecords[16], g_abNetSendRiderPos[16], g_abNetSendEjection[32];
RaceStatePacket g_abNetSendRemount[16], g_abNetSendBikePos[16], g_abNetSendCopStateBuf[8];
RaceStatePacket g_abNetSessionOwnerBuffer, g_abNetSessionInWorldBuf, g_abChallengeRecord;
RaceStatePacket g_aNetRacerStateOut[16],g_aSendOwnerRequest[16],g_aNetSentOwnerAssign[16];
RaceSyncPacket g_aRaceSyncStateOutBuf[8],g_aRaceSyncOutList[8];
WORD g_awClientInWorldMasks[8];
signed char g_abNetworkRacerOwner[16];
CRITICAL_SECTION g_NetSendLock;
void BroadcastPositionUpdates(void);
void UpdateNetworkCounters(void);
void BuildRacerOwnerSnapshot(void);
void BuildInWorldMaskSnapshot(void);

static BYTE *g_retail,g_bikes[16][0x32c],g_riders[16][0x32c];
static DWORD g_trace[2][512][24],g_count[2],g_result[2],g_scalar[2][9];
static BYTE g_saved[2][0x8000];
static DWORD g_rng;
static int g_side,g_test,g_mode,g_active;
#define ACTIVE(t,s,a) (*(t *)(g_side?(void *)&(s):(void *)(g_retail+(a)-0x400000)))
typedef struct Table {void *p;DWORD address;int size;} Table;
static Table g_tables[]={
 {&g_NetworkTables,0x498118,sizeof(g_NetworkTables)},
 {g_abNetStageDirtyChallenge,0x498da8,sizeof(g_abNetStageDirtyChallenge)},
 {g_abNetStageDirtySessionInWorld,0x498db0,sizeof(g_abNetStageDirtySessionInWorld)},
 {g_abNetRelayDirtyRiderPos,0x498dd0,sizeof(g_abNetRelayDirtyRiderPos)},
 {g_abNetStageDirtyRemount,0x498e50,sizeof(g_abNetStageDirtyRemount)},
 {g_abNetStageDirtyUnusedTable,0x498ed0,sizeof(g_abNetStageDirtyUnusedTable)},
 {g_abNetStageDirtyTraffic,0x4990d0,sizeof(g_abNetStageDirtyTraffic)},
 {g_abNetStageDirtyPace,0x499258,sizeof(g_abNetStageDirtyPace)},
 {g_abNetRelayDirtyRemountFlags,0x499260,sizeof(g_abNetRelayDirtyRemountFlags)},
 {g_abNetStageDirtyTransitions,0x4992e0,sizeof(g_abNetStageDirtyTransitions)},
 {g_abNetStageDirtyHazard,0x499320,sizeof(g_abNetStageDirtyHazard)},
 {g_abNetStageDirtyDamage,0x499328,sizeof(g_abNetStageDirtyDamage)},
 {g_abNetStageDirtySessionOwners,0x4993a8,sizeof(g_abNetStageDirtySessionOwners)},
 {g_abNetRelayDirtyEjection,0x4993b0,sizeof(g_abNetRelayDirtyEjection)},
 {g_abNetStageFrames,0x499430,sizeof(g_abNetStageFrames)},
 {g_adwNetStageRecordCounts,0x499690,sizeof(g_adwNetStageRecordCounts)},
 {g_abNetStageDirtyOwnerAssign,0x4996b0,sizeof(g_abNetStageDirtyOwnerAssign)},
 {g_abNetRelayDirtyRacerStatus,0x499730,sizeof(g_abNetRelayDirtyRacerStatus)},
 {g_abNetStageDirtyRacerStatus,0x499b30,sizeof(g_abNetStageDirtyRacerStatus)},
 {g_abNetStageDirtyOwnerRequest,0x499bb0,sizeof(g_abNetStageDirtyOwnerRequest)},
 {g_abNetRelayDirtyUnusedFlags,0x499c30,sizeof(g_abNetRelayDirtyUnusedFlags)},
 {g_abNetRelayDirtyDamage,0x499cb0,sizeof(g_abNetRelayDirtyDamage)},
 {g_abNetStageDirtyCopState,0x499d30,sizeof(g_abNetStageDirtyCopState)},
 {g_abNetStageDirtyLight,0x499d70,sizeof(g_abNetStageDirtyLight)},
 {g_abNetQueueDirtyHazards,0x49aaf8,sizeof(g_abNetQueueDirtyHazards)},
 {g_abNetStageDirtyBikePos,0x49ab38,sizeof(g_abNetStageDirtyBikePos)},
 {g_abNetStageDirtyInput,0x49abd8,sizeof(g_abNetStageDirtyInput)},
 {g_abNetRelayDirtyInput,0x49ac58,sizeof(g_abNetRelayDirtyInput)},
 {g_abNetStageDirtyRiderPos,0x49acd8,sizeof(g_abNetStageDirtyRiderPos)},
 {g_abNetRelayDirtyOwnerAssign,0x497cd8,sizeof(g_abNetRelayDirtyOwnerAssign)},
 {g_abNetStageDirtyStateUpdate,0x4980d8,sizeof(g_abNetStageDirtyStateUpdate)},
 {g_abNetRelayDirtyCopState,0x49bc58,sizeof(g_abNetRelayDirtyCopState)},
 {g_abNetQueueDirtyTraffic,0x49bca8,sizeof(g_abNetQueueDirtyTraffic)},
 {g_abNetBikeMountState,0x49bc98,sizeof(g_abNetBikeMountState)},
 {g_abNetHazardRecords,0x4c1280,sizeof(g_abNetHazardRecords)},
 {g_abNetTrafficRecords,0x4c1340,sizeof(g_abNetTrafficRecords)},
 {g_abNetPaceRecords,0x4c2f10,sizeof(g_abNetPaceRecords)},
 {g_abNetLightRecords,0x4c35d0,sizeof(g_abNetLightRecords)},
 {g_abNetQueueHazard,0x4c1b90,sizeof(g_abNetQueueHazard)},
 {g_abNetQueueTrafficSnapshots,0x4c2910,sizeof(g_abNetQueueTrafficSnapshots)},
 {g_abNetQueueLight,0x4c2fd0,sizeof(g_abNetQueueLight)},
 {g_abNetSendDamage,0x4c1890,sizeof(g_abNetSendDamage)},
 {g_abNetSendInputRecords,0x4c2310,sizeof(g_abNetSendInputRecords)},
 {g_abNetSendRiderPos,0x4c2490,sizeof(g_abNetSendRiderPos)},
 {g_abNetSendEjection,0x4c2610,sizeof(g_abNetSendEjection)},
 {g_abNetSendRemount,0x4c39a0,sizeof(g_abNetSendRemount)},
 {g_abNetSendBikePos,0x4c3b30,sizeof(g_abNetSendBikePos)},
 {&g_abNetSessionOwnerBuffer,0x4c5140,sizeof(g_abNetSessionOwnerBuffer)},
 {&g_abNetSessionInWorldBuf,0x4c53a0,sizeof(g_abNetSessionInWorldBuf)},
 {&g_abChallengeRecord,0x4c4d40,sizeof(g_abChallengeRecord)},
 {g_aNetRacerStateOut,0x4c5220,sizeof(g_aNetRacerStateOut)},
 {g_aSendOwnerRequest,0x4c4e30,sizeof(g_aSendOwnerRequest)},
 {g_aNetSentOwnerAssign,0x4c5480,sizeof(g_aNetSentOwnerAssign)},
 {g_aRaceSyncStateOutBuf,0x4c56c0,sizeof(g_aRaceSyncStateOutBuf)},
 {g_aRaceSyncOutList,0x4c4d60,sizeof(g_aRaceSyncOutList)},
 {g_abNetSendCopStateBuf,0x4c5780,sizeof(g_abNetSendCopStateBuf)},
 {g_abNetworkRacerOwner,0x4c4fb0,sizeof(g_abNetworkRacerOwner)},
 {g_awClientInWorldMasks,0x4c4e20,sizeof(g_awClientInWorldMasks)}
};
static DWORD RandomValue(void) {g_rng=g_rng*1664525UL+1013904223UL;return g_rng;}
static DWORD *Log(int type)
{
    DWORD *p;
    if(g_count[g_side]>=512) Fail("Stage trace overflow");
    p=g_trace[g_side][g_count[g_side]++];p[0]=type;return p;
}
BYTE IsRacerTableReady(void) {Log(1);return (BYTE)g_mode;}
int GetNetworkClientCount(void) {Log(2);return g_active;}
char __fastcall IsNetworkClientRacing(int client) {Log(3)[1]=client;return (char)((g_test>>(client%13))&1);}
void __fastcall SyncRacerPosition(BYTE *rider) {Log(4)[1]=(DWORD)rider;}
void __fastcall BroadcastNetworkDirty(BYTE tag,BYTE racer) {Fail("Unexpected staging dirty broadcast");}
void __fastcall SendMessageToRider(int client,BYTE *packet,DWORD size)
{
    DWORD *p=Log(5);p[1]=client;p[2]=size;
    if(size!=0x4c) Fail("Stage packet size");
    memcpy(p+3,packet,size);
    p[22]=g_side?NET_STAGE_COUNTS[client]:((DWORD *)(g_retail+0x99690))[client];
    if(g_test&0x400) ACTIVE(int,g_nNetworkTransport,0x46c4cc)=NETWORK_TRANSPORT_TAPI;
}
void __fastcall SetNetworkDirtyFlag(int client,BYTE tag,BYTE racer)
{
    DWORD *p=Log(6);p[1]=client;p[2]=tag;p[3]=racer;
}
void __fastcall MarkNetworkDirtyPerRider(BYTE tag,BYTE kind,BYTE racer)
{
    DWORD *p=Log(7);BYTE *flags;int i;
    p[1]=tag;p[2]=kind;p[3]=racer;
    if(kind==7) flags=g_side?g_abNetStageDirtySessionOwners:g_retail+0x993a8;
    else if(kind==6) flags=g_side?g_abNetStageDirtySessionInWorld:g_retail+0x98db0;
    else flags=g_side?g_abNetStageDirtyChallenge:g_retail+0x98da8;
    for(i=0;i<8;++i) if(i!=racer) flags[i]=1;
}
void SendRaceChallenge(void)
{
    BYTE *packet=g_side?(BYTE *)&g_abChallengeRecord:g_retail+0xc4d40;
    Log(8);memset(packet,0xc8,24);MarkNetworkDirtyPerRider(15,8,((BYTE *)g_pPlayerRacer)[0x328]);
}
typedef void (WINAPI *CriticalSectionFn)(LPCRITICAL_SECTION);
static CriticalSectionFn g_enter, g_leave;
static void WINAPI Enter(LPCRITICAL_SECTION cs)
{
    if (cs == &g_NetSendLock || cs == (LPCRITICAL_SECTION)(g_retail + 0xb88e0)) Log(9);
    else g_enter(cs);
}
static void WINAPI Leave(LPCRITICAL_SECTION cs)
{
    if (cs == &g_NetSendLock || cs == (LPCRITICAL_SECTION)(g_retail + 0xb88e0)) Log(10);
    else g_leave(cs);
}
static void Patch(DWORD a,void *fn)
{
    BYTE *p=g_retail+a-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)fn-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void RetailImport(const char *name,void *fn)
{
    IMAGE_DOS_HEADER *dos=(IMAGE_DOS_HEADER *)g_retail;
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+dos->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    DWORD *names,*slots;
    for(;dll->Name;++dll) {
        names=(DWORD *)(g_retail+(DWORD)dll->OriginalFirstThunk);slots=(DWORD *)(g_retail+(DWORD)dll->FirstThunk);
        for(;*names;++names,++slots) if(!(*names&IMAGE_ORDINAL_FLAG)&&!strcmp((char *)(g_retail+*names+2),name)) {*slots=(DWORD)fn;return;}
    }
    Fail("Stage import missing");
}
static void Seed(int test,int phase)
{
    int i,j;DWORD value;BYTE *p;
    g_test=test;g_rng=test*57179UL+phase+1;
    memset(g_trace[g_side],0,sizeof(g_trace[g_side]));g_count[g_side]=0;g_result[g_side]=0;
    for(i=0;i<sizeof(g_tables)/sizeof(g_tables[0]);++i) {
        p=(BYTE *)g_tables[i].p;
        for(j=0;j<g_tables[i].size;++j) {
            value=RandomValue();p[j]=(BYTE)(value>>24);
            if((test&0x200)&&g_tables[i].address<0x49bd00&&(value&7)) p[j]=0;
        }
    }
    g_nMaxRacerCount=*(int *)(g_retail+0x642d4)=test%16+1;
    g_active=test%8+1;g_mode=(test>>1)&1;
    for(i=0;i<16;++i) {
        memset(g_bikes[i],0,0x32c);memset(g_riders[i],0,0x32c);
        *(BYTE **)(g_bikes[i]+0x2fc)=g_riders[i];g_bikes[i][0x328]=(BYTE)((test+i)%8);
        *(int *)(g_bikes[i]+0x324)=((test/8+i)%5)-1;
        value=test%97*1777+i*(test%257);
        if(test&0x1000) value=(test&0x2000)?0:0-(test%937*713+i*1131);
        *(DWORD *)(g_riders[i]+0x1f8)=value;
        g_abNetworkRacerOwner[g_bikes[i][0x328]]=(signed char)(test&0x20?test%8:(test+i)%8);
        ((BYTE **)&g_apRacers)[i]=g_bikes[i];((BYTE **)&g_apRacers)[16+i]=g_riders[i];
    }
    g_pPlayerRacer=*(BYTE **)(g_retail+0x642d8)=g_bikes[0];
    g_pCopRacer=*(BYTE **)(g_retail+0x642dc)=test&0x40?g_bikes[15]:0;
    memcpy(g_retail+0xc7f70,&g_apRacers,sizeof(g_apRacers));
    for(i=0;i<8;++i) {
        NET_STAGE_COUNTS[i]=(test+i)%3;NET_STAGE_FRAMES[i].bRecords=(BYTE)((1<<NET_STAGE_COUNTS[i])-1);
    }
    for(i=0;i<sizeof(g_tables)/sizeof(g_tables[0]);++i) memcpy(g_retail+g_tables[i].address-0x400000,g_tables[i].p,g_tables[i].size);
    g_dwNetTrafficPending=*(DWORD *)(g_retail+0xc3b20)=test;
    g_nNetworkTransport=*(int *)(g_retail+0x6c4cc)=test&0x80?NETWORK_TRANSPORT_TAPI:0;
    g_bIsNetworkHost=g_retail[0xc5af9]=(BYTE)(test&1);
    g_bHasJoinedNetwork=g_retail[0xc5b00]=(BYTE)((test>>1)&1);
    g_dwFrameCounter=*(DWORD *)(g_retail+0xb7ecc)=test*997UL;
    g_dwNetworkPaceDeadline=*(DWORD *)(g_retail+0x9bdd0)=g_dwFrameCounter+(test%3-1);
    g_dwLatencyProbeFrame=*(DWORD *)(g_retail+0xc1880)=~test;
    for(i=0;i<4;++i) ((DWORD *)g_abNetPaceCorrections)[i]=test*179UL+i;
    memcpy(g_retail+0xc1200,g_abNetPaceCorrections,16);
}
static void Snapshot(void)
{
    int i,offset=0;
    memset(g_saved[g_side],0,sizeof(g_saved[g_side]));
    for(i=0;i<sizeof(g_tables)/sizeof(g_tables[0]);++i) {
        if(offset+g_tables[i].size>sizeof(g_saved[0])) Fail("Stage snapshot overflow");
        memcpy(g_saved[g_side]+offset,g_side?g_tables[i].p:g_retail+g_tables[i].address-0x400000,g_tables[i].size);
        offset+=g_tables[i].size;
    }
    g_scalar[g_side][0]=ACTIVE(DWORD,g_dwNetTrafficPending,0x4c3b20);
    g_scalar[g_side][1]=ACTIVE(DWORD,g_dwNetworkPaceDeadline,0x49bdd0);
    g_scalar[g_side][2]=ACTIVE(DWORD,g_dwLatencyProbeFrame,0x4c1880);
    memcpy(g_scalar[g_side]+3,g_side?(BYTE *)g_abNetPaceCorrections:g_retail+0xc1200,16);
    g_scalar[g_side][7]=ACTIVE(int,g_nNetworkTransport,0x46c4cc);
    g_scalar[g_side][8]=g_count[g_side];
}
static void Check(int phase,int test)
{
    int i,j,offset=0;
    if(g_result[0]!=g_result[1]||memcmp(g_scalar[0],g_scalar[1],sizeof(g_scalar[0]))||
       memcmp(g_saved[0],g_saved[1],sizeof(g_saved[0]))||memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))) {
        printf("Stage phase %d case %d differs, results %lu/%lu, calls %lu/%lu\n",phase,test,g_result[0],g_result[1],g_count[0],g_count[1]);
        for(i=0;i<sizeof(g_tables)/sizeof(g_tables[0]);++i) {
            for(j=0;j<g_tables[i].size;++j) if(g_saved[0][offset+j]!=g_saved[1][offset+j]) {
                printf("table %08lx byte %x: %02x/%02x\n",g_tables[i].address,j,g_saved[0][offset+j],g_saved[1][offset+j]);break;
            }
            offset+=g_tables[i].size;
        }
        for(i=0;i<512;++i) if(memcmp(g_trace[0][i],g_trace[1][i],sizeof(g_trace[0][i]))) {
            printf("trace %d: %lu %lu %lu / %lu %lu %lu\n",i,g_trace[0][i][0],g_trace[0][i][1],g_trace[0][i][2],g_trace[1][i][0],g_trace[1][i][1],g_trace[1][i][2]);break;
        }
        for(i=0;i<9;++i) if(g_scalar[0][i]!=g_scalar[1][i]) printf("scalar %d: %08lx/%08lx\n",i,g_scalar[0][i],g_scalar[1][i]);
        Fail("Network staging comparison failed");
    }
}
int main(int argc,char **argv)
{
    int phase,test,client,slot;
    if(argc!=2) Fail("Usage: NETSTAGEPROBE retail.exe");
    setbuf(stdout, 0);
    g_enter = (CriticalSectionFn)GetProcAddress(GetModuleHandle("kernel32.dll"), "EnterCriticalSection");
    g_leave = (CriticalSectionFn)GetProcAddress(GetModuleHandle("kernel32.dll"), "LeaveCriticalSection");
    g_retail=MapRetail(argv[1]);
    Patch(0x43c490,IsRacerTableReady);Patch(0x431840,GetNetworkClientCount);Patch(0x42fb20,IsNetworkClientRacing);
    Patch(0x43c7e0,SyncRacerPosition);Patch(0x4305c0,SendMessageToRider);Patch(0x43c4a0,SetNetworkDirtyFlag);
    Patch(0x43c6d0,MarkNetworkDirtyPerRider);Patch(0x4327d0,SendRaceChallenge);
    HookImport("EnterCriticalSection",Enter);HookImport("LeaveCriticalSection",Leave);
    RetailImport("EnterCriticalSection",Enter);RetailImport("LeaveCriticalSection",Leave);
    for(phase=0;phase<9;++phase) for(test=0;test<(phase==7?32768:4096);++test) {
        client=test%8;slot=(test/8)%16;
        for(g_side=0;g_side<2;++g_side) {
            Seed(test,phase);
            __try {
            switch(phase) {
            case 0:if(g_side) FlushNetworkStageFrame(client);else ((void (__fastcall *)(int))(g_retail+0x3cff0))(client);break;
            case 1:g_result[g_side]=g_side?FlushNetworkQueue(client):((char (__fastcall *)(int))(g_retail+0x3d040))(client);break;
            case 2:g_result[g_side]=g_side?FlushRacerNetworkData(client):((char (__fastcall *)(int))(g_retail+0x3d430))(client);break;
            case 3:if(g_side) ProcessNetworkQueueSlot(client);else ((void (__fastcall *)(int))(g_retail+0x3d610))(client);break;
            case 4:g_result[g_side]=g_side?ProcessNetworkQueueRider(client):((char (__fastcall *)(int))(g_retail+0x3d7d0))(client);break;
            case 5:g_result[g_side]=g_side?FlushRacerQueueByIndex(client,slot):((int (__fastcall *)(int,int))(g_retail+0x3e0e0))(client,slot);break;
            case 6:if(g_side) BroadcastPositionUpdates();else ((void (*)(void))(g_retail+0x3cdb0))();break;
            case 7:if(g_side) UpdateNetworkCounters();else ((void (*)(void))(g_retail+0x42f60))();break;
            case 8:
                if(g_side) {BuildRacerOwnerSnapshot();BuildInWorldMaskSnapshot();}
                else {((void (*)(void))(g_retail+0x325d0))();((void (*)(void))(g_retail+0x32710))();}break;
            }
            } __except(printf("Exception phase %d case %d side %d at %08lx (retail %08lx)\n",phase,test,g_side,
                       (DWORD)((EXCEPTION_POINTERS *)GetExceptionInformation())->ExceptionRecord->ExceptionAddress,
                       (DWORD)((EXCEPTION_POINTERS *)GetExceptionInformation())->ExceptionRecord->ExceptionAddress-(DWORD)g_retail+0x400000),EXCEPTION_EXECUTE_HANDLER) {
                Fail("Unexpected staging exception");
            }
            Snapshot();
        }
        Check(phase,test);
    }
    printf("Frame staging, publication, snapshots and pacing: 65536 paired retail/C cases passed\n");
    return 0;
}
