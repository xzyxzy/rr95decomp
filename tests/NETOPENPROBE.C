#include "RETAIL.H"
#include "../src/NETSESSION.H"

void *g_pNetworkPacketPool;
void *g_apRecvBuffer[8];
DWORD g_adwSendMsgCount[8],g_adwRecvSeqNumBase[8],g_adwSendSeqNumBase[8],g_adwLinkState[8],g_adwRxIdleTicks[8];
BYTE g_abResendTicks[8];
extern DWORD *g_pNetworkPacketAvailableList;
extern DWORD g_adwNetReceiveBufferCapacity[8];
extern BYTE g_abRecvBufferStorage[16000];
extern DWORD g_adwSendLastFragmentOrdinal[8],g_adwSendNextFragment[8],g_adwSendWindowBase[8],g_adwRecvWindowBase[8],g_adwSendMsgActive[8];
extern BYTE g_abSendFragmentTries[256],g_abSendFragmentTick[256];

// Production definitions whose header prototypes now live in build-time records.
void __fastcall ClearNetworkFlag(int nClient);
void __fastcall SetNetworkBuffer(int nClient, void *pBuffer, DWORD dwCapacity);
void __fastcall ShutdownNetworkClient(int nClient);

static BYTE *g_image;
static BYTE g_pool[2][0xa00],g_external[2000];
static int g_side,g_client,g_existing,g_provided,g_cases;
static DWORD g_capacity;
typedef struct Region {void *p;DWORD rva,size;} Region;
#define REGION(symbol,rva) {symbol,rva,sizeof(symbol)}
static Region g_regions[]={
    REGION(g_adwSendLastFragmentOrdinal,0x79310),REGION(g_adwSendSeqNumBase,0x793a8),REGION(g_adwSendQueueHead,0x793c8),REGION(g_adwSendMsgDoneCount,0x793e8),
    REGION(g_abRecvFragmentDone,0x79408),REGION(g_adwSendNextFragment,0x79808),REGION(g_abAckQueueSeq,0x79828),
    REGION(g_adwRecvLastFragment,0x7a320),REGION(g_adwSendWindowBase,0x7a340),REGION(g_adwNetReceiveBufferCapacity,0x7a360),REGION(g_adwClientXmitSeqEpoch,0x7a380),
    REGION(g_abSendFragmentTries,0x7a3a0),REGION(g_adwSendEpochPending,0x7a4a0),REGION(g_adwRecvSeqNumBase,0x7a500),
    REGION(g_abSendFragmentTick,0x7e3a0),REGION(g_adwSendMsgCount,0x7e4a8),REGION(g_adwRecvSeqEpoch,0x7e4c8),
    REGION(g_adwRecvWindowBase,0x7e508),REGION(g_adwSendMsgActive,0x7e528),REGION(g_adwRecvEpochPending,0x7e548),REGION(g_adwRecvAssemblyPhase,0x7e568),
    REGION(g_abSendFragmentAcked,0x7e588),REGION(g_adwSendQueueTail,0x7e988),REGION(g_abResendTicks,0x97838),
    REGION(g_adwRxIdleTicks,0x97860),REGION(g_adwLinkState,0x978d0)
};
typedef struct Snapshot {BYTE data[8192];DWORD offsets[8],poolPresent,headOffset,count;} Snapshot;
static void Hook(DWORD rva,void *fn) {g_image[rva]=0xe9;*(DWORD *)(g_image+rva+1)=(DWORD)fn-(DWORD)(g_image+rva+5);}
static void Run(int kind,Snapshot *s)
{
    unsigned int i;DWORD offset=0;BYTE *pool;DWORD *head;void **buffers=g_side?g_apRecvBuffer:(void **)(g_image+0x7a4e0);
    BYTE *storage=g_side?g_abRecvBufferStorage:g_image+0x7a520;
    memset(s,0,sizeof(*s));
    for(i=0;i<sizeof(g_regions)/sizeof(*g_regions);++i) memset(g_side?g_regions[i].p:g_image+g_regions[i].rva,(i+g_client)*7+1,g_regions[i].size);
    for(i=0;i<8;++i) buffers[i]=g_external;
    pool=g_existing?g_pool[g_side]:0;head=g_existing?(DWORD *)(pool+0x200):0;
    if(g_side) {g_pNetworkPacketPool=pool;g_pNetworkPacketAvailableList=head;} else {*(void **)(g_image+0x7e4a0)=pool;*(DWORD **)(g_image+0x79918)=head;}
    switch(kind) {
    case 0:if(g_side) SetNetworkBuffer(g_client,g_provided?g_external:0,g_capacity);else ((void (__fastcall *)(int,void *,DWORD))(g_image+0x1930))(g_client,g_provided?g_external:0,g_capacity);break;
    case 1:if(g_side) InitializeNetworkBuffer();else ((void (*)(void))(g_image+0x1c50))();break;
    case 2:if(g_side) ShutdownNetworkClient(g_client);else ((void (__fastcall *)(int))(g_image+0x1bf0))(g_client);break;
    case 3:if(g_side) ResetClientConnection(g_client);else ((void (__fastcall *)(int))(g_image+0x3b280))(g_client);break;
    case 4:if(g_side) ClearNetworkFlag(g_client);else ((void (__fastcall *)(int))(g_image+0x3c3e0))(g_client);break;
    }
    for(i=0;i<sizeof(g_regions)/sizeof(*g_regions);++i) {
        if(offset+g_regions[i].size>sizeof(s->data)) Fail("Network-open snapshot capacity");
        memcpy(s->data+offset,g_side?g_regions[i].p:g_image+g_regions[i].rva,g_regions[i].size);offset+=g_regions[i].size;
    }
    for(i=0;i<8;++i) s->offsets[i]=buffers[i]==g_external?0xffffffff:(DWORD)((BYTE *)buffers[i]-storage);
    pool=g_side?(BYTE *)g_pNetworkPacketPool:*(BYTE **)(g_image+0x7e4a0);head=g_side?g_pNetworkPacketAvailableList:*(DWORD **)(g_image+0x79918);
    s->poolPresent=pool!=0;s->headOffset=head?(DWORD)((BYTE *)head-pool):0xffffffff;
    if(!g_existing && pool) {
        while(head) {
            if((BYTE *)head<pool || (BYTE *)head>=pool+0xa00 || s->count>=20 || (BYTE *)head!=pool+(19-s->count)*0x80) Fail("Packet pool chain differs");
            ++s->count;head=(DWORD *)*head;
        }
        if(s->count!=20) Fail("Packet pool has wrong record count");
        free(pool);
    }
}
int main(int argc,char **argv)
{
    Snapshot s[2];int kind,i;static const DWORD capacities[]={0,1,1999,2000,0xffffffff};
    if(argc!=2) Fail("Usage: NETOPENPROBE retail.exe");g_image=MapRetail(argv[1]);Hook(0x55db0,malloc);
    for(g_client=0;g_client<8;++g_client) for(g_existing=0;g_existing<2;++g_existing)
        for(g_provided=0;g_provided<2;++g_provided) for(i=0;i<5;++i) for(kind=0;kind<5;++kind) {
            g_capacity=capacities[i];g_side=0;Run(kind,s);g_side=1;Run(kind,s+1);
            if(memcmp(s,s+1,sizeof(*s))) {fprintf(stderr,"Network-open mismatch kind=%d client=%d existing=%d provided=%d capacity=%lu\n",kind,g_client,g_existing,g_provided,g_capacity);Fail("Network-open retail/C mismatch");}
            ++g_cases;
        }
    printf("Network initialization: %d paired retail/C cases passed (real pool allocation and reset chain)\n",g_cases);return 0;
}
