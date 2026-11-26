#include "RETAIL.H"
#include "../src/NETFRAME.H"
#include <winsock.h>

int g_nNetworkTransport;
BYTE g_bIsNetworkHost;
DWORD *g_pSerialPort;
DWORD g_adwRxIdleTicks[8], g_adwRxFrameCounts[8];
BYTE g_bNetTick;
extern "C" { SOCKET g_adwClientSockets[8]; }
extern "C" { int g_dwNetworkError; }

static BYTE *g_image;
static DWORD g_portStorage[(sizeof(SerialPort) + 3) / 4];
#define g_port (*(SerialPort *)g_portStorage)
static BYTE g_raw[16000], g_queue[16000], g_dest[512], g_stream[1024], g_frame[256];
static BYTE g_socketData[8][512];
static int g_side,g_cases,g_kind,g_count,g_rawPos,g_rawBytes,g_qRead,g_qCount,g_status;
static DWORD g_readResult,g_overResult,g_error,g_trace[2],g_calls[2];
static int g_apiBytes,g_overBytes,g_transport,g_serial,g_initial,g_marker,g_type,g_profile,g_chunk,g_polls;
static int g_streamSize,g_streamPos,g_readMask=0xff,g_pendingCount,g_ioError=-1,g_recvError=-1,g_capacity=256;
static int g_pending[8],g_socketSize,g_dispatched;
static DWORD g_clientOutput;
typedef struct Snapshot {
    int result,streamPos,dispatched;
    DWORD raw,queue,dest,trace,calls,client;
    BYTE port[sizeof(SerialPort)];
    DWORD states[8],timers[8],received[8];
    DWORD prefix,size,error;
    BYTE type,tick;
    int pending[8];
} Snapshot;

static DWORD Hash(const void *data,DWORD size)
{
    const BYTE *p=(const BYTE *)data;
    DWORD h=2166136261UL;
    while(size--) { h^=*p++; h*=16777619UL; }
    return h;
}
static void Trace(DWORD kind,DWORD a,DWORD b)
{
    g_trace[g_side]=(g_trace[g_side]^kind)*16777619UL;
    g_trace[g_side]=(g_trace[g_side]^a)*16777619UL;
    g_trace[g_side]=(g_trace[g_side]^b)*16777619UL;
    ++g_calls[g_side];
}
static BOOL WINAPI Read(HANDLE file,LPVOID dest,DWORD capacity,LPDWORD count,LPOVERLAPPED ov)
{
    int i,n;
    if(file!=(HANDLE)0x1357 || dest!=g_raw || capacity!=16000 || count!=&g_port.dwReadBytes || ov!=&g_port.overlapped)
        Fail("Wrong serial ReadFile arguments");
    Trace(1,capacity,Hash(ov,sizeof(*ov)));
    if(g_kind==5) {
        n=g_streamSize-g_streamPos; if(n>g_chunk) n=g_chunk;
        memcpy(dest,g_stream+g_streamPos,n); g_streamPos+=n; *count=n; return TRUE;
    }
    for(i=0;i<g_apiBytes;++i) ((BYTE *)dest)[i]=(BYTE)(i*17+31);
    *count=g_apiBytes; return (BOOL)g_readResult;
}
static BOOL WINAPI Over(HANDLE file,LPOVERLAPPED ov,LPDWORD count,BOOL wait)
{
    int i;
    if(file!=(HANDLE)0x1357 || ov!=&g_port.overlapped || count!=&g_port.dwReadBytes || wait) Fail("Wrong overlapped-read arguments");
    Trace(2,wait,Hash(ov,sizeof(*ov)));
    for(i=0;i<g_overBytes;++i) g_raw[i]=(BYTE)(i*17+31);
    *count=g_overBytes; return (BOOL)g_overResult;
}
static DWORD WINAPI Error(void) { Trace(3,g_error,0); return g_error; }
int PASCAL ioctlsocket(SOCKET socket,long command,u_long *available)
{
    int client=(int)socket-0x100;
    if(client<0 || client>7 || command!=FIONREAD) Fail("Wrong socket availability query");
    Trace(4,client,command);
    if(client==g_ioError) return SOCKET_ERROR;
    *available=g_pending[client] ? g_socketSize : 0; return 0;
}
int PASCAL recv(SOCKET socket,char *dest,int capacity,int flags)
{
    int client=(int)socket-0x100,n;
    if(client<0 || client>7 || flags || capacity<0 || capacity>512) Fail("Wrong receive arguments");
    Trace(5,client,capacity);
    if(client==g_recvError) return SOCKET_ERROR;
    n=capacity<g_socketSize ? capacity : g_socketSize;
    memcpy(dest,g_socketData[client],n); --g_pending[client]; return n;
}
void __fastcall DispatchNetworkPacket(int client,const BYTE *frame)
{
    int size=frame[0]==RX_AGGREGATE ? 218 : frame[0]==XMIT_PRIORITY ? 6 : 76;
    if(client<0 || client>7) Fail("Invalid dispatched client");
    Trace(6,client,Hash(frame,size)); ++g_dispatched;
    if(g_side) { ++g_adwRxFrameCounts[client]; g_adwRxIdleTicks[client]=0; }
    else { ++((DWORD *)(g_image+0x97840))[client]; ((DWORD *)(g_image+0x97860))[client]=0; }
}
static void Hook(DWORD rva,void *fn)
{
    g_image[rva]=0xe9; *(DWORD *)(g_image+rva+1)=(DWORD)fn-(DWORD)(g_image+rva+5);
}
static int FrameSize(void) { return g_type==RX_AGGREGATE ? 218 : g_type==XMIT_PRIORITY ? 6 : 76; }
static void MakeStream(void)
{
    int i,size=FrameSize();
    WORD crc;
    for(i=0;i<size;++i) g_frame[i]=(BYTE)(i*13+29);
    g_frame[0]=(BYTE)g_type; crc=ComputeChecksum(g_frame,size-2); *(WORD *)(g_frame+size-2)=crc;
    g_streamSize=0;
    if(g_profile==1) { g_stream[g_streamSize++]=0; g_stream[g_streamSize++]=0x10; g_stream[g_streamSize++]=0; }
    g_stream[g_streamSize++]=0x10; g_stream[g_streamSize++]=0x10;
    if(g_profile==2) g_stream[g_streamSize++]=0x10;
    memcpy(g_stream+g_streamSize,g_frame,size); g_streamSize+=size;
    if(g_profile==3 || g_profile==4) {
        if(g_profile==3) g_stream[g_streamSize-1]^=0x40;
        else { g_stream[g_streamSize-2]^=0x20; g_stream[g_streamSize-1]=0x10; }
        g_stream[g_streamSize++]=0x10;
        if(g_profile==3) g_stream[g_streamSize++]=0x10;
        memcpy(g_stream+g_streamSize,g_frame,size); g_streamSize+=size;
    } else if(g_profile==5) {
        g_stream[g_streamSize++]=0x10; g_stream[g_streamSize++]=0x10;
        memcpy(g_stream+g_streamSize,g_frame,size); g_streamSize+=size;
    }
    if(g_initial==SERIAL_RX_TYPE && g_profile==0) { memmove(g_stream,g_stream+2,g_streamSize-2); g_streamSize-=2; }
    if(g_initial==SERIAL_RX_BODY && g_profile==0) { memmove(g_stream,g_stream+3,g_streamSize-3); g_streamSize-=3; }
    g_polls=g_streamSize+4;
}
static void Initialize(void)
{
    int i;
    DWORD *states=g_side ? g_adwSerialReceiveStage : (DWORD *)(g_image+0x977d8);
    DWORD *timers=g_side ? g_adwRxIdleTicks : (DWORD *)(g_image+0x97860);
    DWORD *received=g_side ? g_adwRxFrameCounts : (DWORD *)(g_image+0x97840);
    SOCKET *sockets=g_side ? g_adwClientSockets : (SOCKET *)(g_image+0x9bd00);
    memset(&g_port,0x6b,sizeof(g_port));
    for(i=0;i<16000;++i) { g_raw[i]=(BYTE)(i*7+11); g_queue[i]=(BYTE)(i*3+17); }
    memset(g_dest,0xcc,sizeof(g_dest));
    g_port.hPort=(HANDLE)0x1357; g_port.pReadBuffer=g_raw; g_port.pQueuedData=g_queue;
    g_port.nReadPosition=g_rawPos; g_port.dwReadBytes=g_rawBytes;
    g_port.nQueueRead=g_qRead; g_port.nQueueWrite=g_qRead+g_qCount; g_port.nReadStatus=(short)g_status;
    g_streamPos=0; g_dispatched=0; g_trace[g_side]=0; g_calls[g_side]=0; g_clientOutput=0xdeadbeef;
    for(i=0;i<8;++i) {
        states[i]=g_initial; timers[i]=0xfffffff0+i; received[i]=0xaabb0000+i;
        sockets[i]=g_readMask&(1<<i) ? 0x100+i : INVALID_SOCKET;
        g_pending[i]=g_pendingCount;
    }
    if(g_side) {
        g_pSerialPort=(DWORD *)&g_port; g_nNetworkTransport=g_transport; g_bIsNetworkHost=(BYTE)g_serial;
        g_bNetTick=255; g_nSerialRxMarkerCount=g_marker; g_bTapiRxPacketType=(BYTE)g_type; g_nActiveSerialRxFrameBytes=FrameSize(); g_dwNetworkError=123;
    } else {
        *(DWORD **)(g_image+0x97650)=(DWORD *)&g_port; *(int *)(g_image+0x6c4cc)=g_transport; g_image[0xc5af9]=(BYTE)g_serial;
        g_image[0x97820]=255; *(int *)(g_image+0x97828)=g_marker; g_image[0x977d0]=(BYTE)g_type;
        *(int *)(g_image+0x977f8)=FrameSize(); *(int *)(g_image+0x9bd78)=123;
    }
}
static void Run(Snapshot *s)
{
    int i;
    Initialize(); memset(s,0,sizeof(*s));
    switch(g_kind) {
    case 0: if(g_side) ProcessSerialBuffer(&g_port); else ((void (__fastcall *)(SerialPort *))(g_image+0x33720))(&g_port); break;
    case 1: s->result=g_side ? StartSerialRead(&g_port) : ((int (__fastcall *)(SerialPort *))(g_image+0x337c0))(&g_port); break;
    case 2: s->result=g_side ? CheckSerialData(&g_port) : ((int (__fastcall *)(SerialPort *))(g_image+0x33850))(&g_port); break;
    case 3: s->result=g_side ? g_port.ReadSerialBuffer(g_dest,g_count) :
        ((int (__fastcall *)(SerialPort *,DWORD,void *,int))(g_image+0x338e0))(&g_port,0xfedcba98,g_dest,g_count); break;
    case 4: s->result=g_side ? ReadNetworkSocket((char *)g_dest,g_capacity,&g_clientOutput) :
        ((int (__fastcall *)(char *,DWORD,DWORD *))(g_image+0x427f0))((char *)g_dest,g_capacity,&g_clientOutput); break;
    case 5: for(i=0;i<g_polls;++i) {
        if(g_side) ProcessSerialNetwork(); else ((void (*)(void))(g_image+0x3b390))();
        } break;
    case 6: s->result=g_side ? VerifyChecksum(g_frame,g_count) :
        ((int (__fastcall *)(const BYTE *,int))(g_image+0x339c0))(g_frame,g_count); break;
    }
    s->streamPos=g_streamPos; s->dispatched=g_dispatched; s->raw=Hash(g_raw,sizeof(g_raw));
    s->queue=Hash(g_queue,sizeof(g_queue)); s->dest=Hash(g_dest,sizeof(g_dest));
    s->trace=g_trace[g_side]; s->calls=g_calls[g_side]; s->client=g_clientOutput; memcpy(&s->port,&g_port,sizeof(g_port));
    memcpy(s->states,g_side ? g_adwSerialReceiveStage : (DWORD *)(g_image+0x977d8),32);
    memcpy(s->timers,g_side ? g_adwRxIdleTicks : (DWORD *)(g_image+0x97860),32);
    memcpy(s->received,g_side ? g_adwRxFrameCounts : (DWORD *)(g_image+0x97840),32);
    s->prefix=g_side ? g_nSerialRxMarkerCount : *(DWORD *)(g_image+0x97828);
    s->size=g_side ? g_nActiveSerialRxFrameBytes : *(DWORD *)(g_image+0x977f8);
    s->type=g_side ? g_bTapiRxPacketType : g_image[0x977d0]; s->tick=g_side ? g_bNetTick : g_image[0x97820];
    s->error=g_side ? g_dwNetworkError : *(DWORD *)(g_image+0x9bd78); memcpy(s->pending,g_pending,sizeof(g_pending));
}
static void Check(int kind)
{
    Snapshot s[2];
    g_kind=kind; g_side=0; Run(s); g_side=1; Run(s+1);
    if(memcmp(s,s+1,sizeof(*s))) {
        fprintf(stderr,"Read mismatch case=%d kind=%d status=%d count=%d raw=%d/%d queue=%d/%d api=%d/%d result=%lx/%lx error=%lu initial=%d profile=%d type=%d chunk=%d transport=%d\n",
            g_cases,kind,g_status,g_count,g_rawPos,g_rawBytes,g_qRead,g_qCount,g_apiBytes,g_overBytes,
            g_readResult,g_overResult,g_error,g_initial,g_profile,g_type,g_chunk,g_transport);
        fprintf(stderr,"results=%d/%d trace=%lx/%lx calls=%lu/%lu dispatched=%d/%d stream=%d/%d\n",s[0].result,s[1].result,
            s[0].trace,s[1].trace,s[0].calls,s[1].calls,s[0].dispatched,s[1].dispatched,s[0].streamPos,s[1].streamPos);
        Fail("Retail and C receive I/O or framing differ");
    }
    ++g_cases;
}
int main(int argc,char **argv)
{
    int i,j,k,m,n;
    int counts[]={0,1,3,75,199,200,201,16000};
    int queues[]={0,1,100,199,200};
    int statuses[]={0,1,-1,32767,-32768};
    DWORD results[]={0,1,0x8000,0xffff,0x10000,0x10001};
    DWORD errors[]={0,5,996,997,0x103e5,0xffff};
    int capacities[]={0,1,75,76,217,218,255,256,512};
    int types[]={1,4,5,6,9,10};
    int chunks[]={1,2,16,64,200};
    if(argc!=2) Fail("Usage: READPROBE retail.exe");
    g_image=MapRetail(argv[1]);
    Hook(0x3b8c0,(void *)DispatchNetworkPacket); Hook(0x55d38,(void *)ioctlsocket); Hook(0x55d68,(void *)recv);
    HookImport("ReadFile",(void *)Read); HookImport("GetOverlappedResult",(void *)Over); HookImport("GetLastError",(void *)Error);
    *(void **)(g_image+0xca6b4)=(void *)Read; *(void **)(g_image+0xca62c)=(void *)Over; *(void **)(g_image+0xca68c)=(void *)Error;
    for(i=0;i<8;++i) for(j=0;j<5;++j) for(k=0;k<3;++k) {
        g_rawPos=k*5; g_rawBytes=counts[i]+g_rawPos; if(g_rawBytes>16000) g_rawBytes=16000;
        g_qRead=k*512; g_qCount=queues[j]; Check(0);
    }
    g_rawPos=g_rawBytes=g_qRead=0; g_apiBytes=13; g_overBytes=29;
    for(i=0;i<5;++i) for(j=0;j<6;++j) for(k=0;k<6;++k) for(m=0;m<5;++m) {
        g_status=statuses[i]; g_readResult=results[j]; g_overResult=results[(j+1)%6]; g_error=errors[k]; g_qCount=queues[m];
        Check(1); Check(2);
        for(n=0;n<7;++n) { g_count=counts[n]; Check(3); }
    }
    for(i=0;i<6;++i) {
        g_type=types[i]; g_initial=1; g_profile=0; MakeStream(); g_count=FrameSize(); Check(6);
        g_frame[g_count-1]^=0x80; Check(6);
    }
    for(i=0;i<8;++i) for(j=0;j<512;++j) g_socketData[i][j]=(BYTE)(i+j*7);
    for(i=0;i<5;++i) for(j=0;j<9;++j) for(k=0;k<3;++k) {
        g_readMask=i==0 ? 0 : i==1 ? 1 : i==2 ? 0x80 : i==3 ? 0x55 : 0xff;
        g_capacity=capacities[j]; g_pendingCount=k; g_socketSize=218;
        g_ioError=k==1 ? 0 : -1; g_recvError=k==2 ? 7 : -1; Check(4);
    }
    g_rawPos=g_rawBytes=g_qRead=g_qCount=0; g_status=1; g_transport=NETWORK_TRANSPORT_TAPI; g_readResult=1; g_error=0;
    for(g_serial=0;g_serial<2;++g_serial) for(g_initial=0;g_initial<=5;++g_initial) for(i=0;i<6;++i) {
        g_type=types[i];
        for(g_profile=0;g_profile<6;++g_profile) {
            if(g_initial>=4 && g_profile) continue;
            for(j=0;j<5;++j) { g_chunk=chunks[j]; g_marker=j%3; MakeStream(); Check(5); }
        }
    }
    g_transport=0x185; g_polls=2; g_pendingCount=2; g_ioError=g_recvError=-1;
    for(i=0;i<6;++i) for(j=0;j<5;++j) {
        g_type=types[i]; g_socketSize=FrameSize();
        for(k=0;k<8;++k) { memcpy(g_socketData[k],g_frame,256); g_socketData[k][0]=(BYTE)g_type; }
        g_readMask=j==0 ? 0 : j==1 ? 1 : j==2 ? 0x80 : j==3 ? 0x55 : 0xff; Check(5);
    }
    printf("Receive I/O/framing: %d paired retail/C cases passed (Win32, Winsock and dispatch boundaries controlled)\n",g_cases);
    return 0;
}
