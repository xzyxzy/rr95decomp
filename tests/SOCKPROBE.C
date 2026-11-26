#include "RETAIL.H"
#include "../src/NETSESSION.H"
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
char __fastcall SendBroadcastPacket(const void *pPacket, int nLength);

int g_nNetworkTransport, g_dwNetworkError, g_nBroadcastSendFlags;
SOCKET g_adwClientSockets[8], g_dwReceiveSocket, g_dwBroadcastSocket;
char g_szLocalHostName[80];
char g_szIpxNetworkZeros[] = "00000000";
extern int g_nLocalAddressTransport, g_nBroadcastAddrLength, g_nLocalSockAddrLength;
extern struct sockaddr g_pReceiveSockAddr, g_BroadcastSockAddr, g_CachedLocalAddress;
char CloseBroadcastSocket(void);
char CloseReceiveSocket(void);

// Production definitions whose header prototypes now live in build-time records.
void __fastcall DecodeHexString(char *pBytes, const char *pszHex, int nCount);
void __fastcall GetLocalAddress(void *pDest, char bRefresh);
int __fastcall InitializeIpxAddress(void *pAddress, int *pFamily, int *pProtocol, DWORD dwPort);
int __fastcall InitializeUdpAddress(void *pAddress, int *pFamily, int *pProtocol, DWORD dwPort);
int __fastcall ReceiveUdpPacket(void *pDest, DWORD dwCapacity);
DWORD __fastcall WaitForNetworkThread(SOCKET hSocket, const struct sockaddr *pAddress, int nLength);

// Production definitions whose header prototypes now live in build-time records.
char __fastcall InitializeNetworkClient(int nClient, const union PeerAddress *pPeer);
char __fastcall OpenNetworkSocket(const union PeerAddress *pPeer);

static BYTE *g_image;
static int g_side, g_cases, g_kind, g_error, g_cached, g_transport, g_client, g_wait;
static int g_count[2], g_socketCount, g_attempts, g_length = 19, g_optional;
static DWORD g_exit, g_available = 19;
static WORD g_port = 0x8123;
static BYTE g_packet[80];
static DWORD g_host = 0x04030201;
static char *g_hosts[] = {(char *)&g_host, 0};
static struct hostent g_hostEntry;

typedef struct Event { DWORD kind, a, b, c; BYTE data[80]; } Event;
typedef struct Snapshot {
    DWORD result, sockets[8], receive, broadcast;
    int error, flags, cached, recvLength, sendLength;
    short port;
    BYTE addresses[48], output[80];
} Snapshot;
static Event g_events[2][128];

static Event *Trace(int kind, DWORD a, DWORD b, DWORD c)
{
    Event *e;
    if (g_count[g_side] == 128) Fail("Socket trace overflow");
    e = &g_events[g_side][g_count[g_side]++];
    e->kind = kind; e->a = a; e->b = b; e->c = c;
    return e;
}
SOCKET WINAPI socket(int family, int type, int protocol)
{
    Trace(1, family, type, protocol);
    return g_error == 1 ? INVALID_SOCKET : 0x300 + g_socketCount++;
}
int WINAPI bind(SOCKET s, const struct sockaddr *address, int length)
{
    Event *e = Trace(2, s, length, 0);
    if (length != 14 && length != 16) Fail("Bad bind address length");
    memcpy(e->data, address, length);
    return g_error == 2 ? SOCKET_ERROR : 0;
}
int WINAPI ioctlsocket(SOCKET s, long command, u_long *value)
{
    Trace(3, s, command, *value);
    if (command == FIONREAD) *value = g_available;
    return g_error == 3 ? SOCKET_ERROR : 0;
}
int WINAPI recvfrom(SOCKET s, char *data, int length, int flags, struct sockaddr *from, int *fromLength)
{
    Trace(4, s, length, flags);
    if (g_error == 4) return SOCKET_ERROR;
    if (length > 0 && length <= 80) memset(data, 0x69, length);
    memset(from, 0x42, *fromLength);
    return length;
}
int WINAPI getsockname(SOCKET s, struct sockaddr *address, int *length)
{
    Trace(5, s, *length, 0);
    if (g_error == 5) return SOCKET_ERROR;
    *(WORD *)((BYTE *)address + (g_transport == SESSION_UDP ? 2 : 12)) = g_port;
    return 0;
}
int WINAPI closesocket(SOCKET s)
{
    Trace(6, s, 0, 0);
    return g_error == 6 ? SOCKET_ERROR : 0;
}
struct hostent * WINAPI gethostbyname(const char *name)
{
    if (strcmp(name, "HOST")) Fail("Wrong host lookup name");
    Trace(7, 0, 0, 0);
    return &g_hostEntry;
}
u_short WINAPI htons(u_short value) { return (value >> 8) | (value << 8); }
u_long WINAPI htonl(u_long value)
{
    return ((value & 0xff) << 24) | ((value & 0xff00) << 8) | ((value >> 8) & 0xff00) | (value >> 24);
}
int WINAPI setsockopt(SOCKET s, int level, int option, const char *value, int length)
{
    Trace(8, s, level, option)->data[0] = (BYTE)*(const int *)value;
    if (length != 4) Fail("Wrong socket option length");
    return g_error == 8 ? SOCKET_ERROR : 0;
}
int WINAPI sendto(SOCKET s, const char *data, int length, int flags, const struct sockaddr *address, int addressLength)
{
    Event *e = Trace(9, s, length, flags);
    if (length < 0 || length > 60) Fail("Unexpected broadcast length");
    memcpy(e->data, data, length);
    memcpy(e->data + 60, address, addressLength);
    return g_error == 9 ? SOCKET_ERROR : length;
}
int WINAPI connect(SOCKET s, const struct sockaddr *address, int length)
{
    Event *e = Trace(10, s, length, 0);
    memcpy(e->data, address, length);
    return g_error == 10 ? SOCKET_ERROR : 0;
}
static HANDLE WINAPI StartThread(LPSECURITY_ATTRIBUTES attrs, DWORD stack, LPTHREAD_START_ROUTINE proc,
                                  LPVOID param, DWORD flags, LPDWORD id)
{
    if (attrs || stack || flags) Fail("Unexpected connect thread setup");
    Trace(12, 0, 0, 0);
    *id = 123; ++g_attempts; g_exit = proc(param);
    return (HANDLE)0x123;
}
static DWORD WINAPI WaitThread(HANDLE handle, DWORD time)
{
    Trace(13, (DWORD)handle, time, 0);
    return g_attempts <= g_wait ? WAIT_TIMEOUT : WAIT_OBJECT_0;
}
static BOOL WINAPI EndThread(HANDLE handle, DWORD code) { Trace(14, (DWORD)handle, code, 0); return 1; }
static BOOL WINAPI ThreadResult(HANDLE handle, LPDWORD result)
{
    Trace(15, (DWORD)handle, 0, 0); *result = g_exit;
    return g_error != 15;
}
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static void Seed(void)
{
    SOCKET *sockets = g_side ? g_adwClientSockets : (SOCKET *)(g_image + 0x9bd00);
    int i;
    g_count[g_side] = g_socketCount = g_attempts = 0;
    memset(g_events[g_side], 0, sizeof(g_events[g_side]));
    for (i = 0; i < 8; ++i) sockets[i] = 0x100 + i;
    for (i = 0; i < 80; ++i) g_packet[i] = (BYTE)(i + 1);
    if (g_side) {
        g_nNetworkTransport = g_transport; g_dwNetworkError = 73; g_nBroadcastSendFlags = 4;
        g_dwReceiveSocket = g_dwBroadcastSocket = g_cached ? 0x246 : INVALID_SOCKET;
        g_nLocalAddressTransport = g_cached ? g_transport : -1; g_wLocalPort = (short)g_port;
        g_nBroadcastAddrLength = g_nLocalSockAddrLength = g_transport == SESSION_UDP ? 16 : 14;
        memset(&g_pReceiveSockAddr, 0x21, 16); memset(&g_BroadcastSockAddr, 0x22, 16); memset(&g_CachedLocalAddress, 0x23, 16);
        strcpy(g_szLocalHostName, "HOST");
    } else {
        *(int *)(g_image + 0x6c4cc) = g_transport; *(int *)(g_image + 0x9bd78) = 73; *(int *)(g_image + 0x9bd20) = 4;
        *(SOCKET *)(g_image + 0x6e100) = *(SOCKET *)(g_image + 0x6e108) = g_cached ? 0x246 : INVALID_SOCKET;
        *(int *)(g_image + 0x6e104) = g_cached ? g_transport : -1; *(short *)(g_image + 0x6e0fc) = (short)g_port;
        *(int *)(g_image + 0x9bd90) = *(int *)(g_image + 0x9bda8) = g_transport == SESSION_UDP ? 16 : 14;
        memset(g_image + 0x9bd80, 0x21, 16); memset(g_image + 0x9bd98, 0x22, 16); memset(g_image + 0x9bdb0, 0x23, 16);
        strcpy((char *)g_image + 0xc1220, "HOST");
    }
}
static void Run(Snapshot *s)
{
    BYTE output[80];
    int family = 97, protocol = 98;
    int *pFamily = g_optional & 1 ? &family : 0;
    int *pProtocol = g_optional & 2 ? &protocol : 0;
    char hex[5];
    Seed(); memset(s, 0, sizeof(*s)); memset(output, 0xa7, sizeof(output));
    switch (g_kind) {
    case 0: case 1:
        if (g_side) s->result = g_kind ? InitializeIpxAddress(output,pFamily,pProtocol,g_port) : InitializeUdpAddress(output,pFamily,pProtocol,g_port);
        else s->result = ((int (__fastcall *)(void *,int *,int *,DWORD))(g_image + (g_kind ? 0x41cd0 : 0x41c90)))(output,pFamily,pProtocol,g_port);
        *(int *)(output + 32) = family; *(int *)(output + 36) = protocol; break;
    case 2:
        s->result = g_side ? ReceiveUdpPacket((char *)output,g_length) : ((int (__fastcall *)(char *,DWORD))(g_image+0x41d00))((char *)output,g_length); break;
    case 3:
        if (g_side) GetLocalAddress(output,(char)g_optional); else ((void (__fastcall *)(void *,char))(g_image+0x421e0))(output,(char)g_optional); break;
    case 4:
        s->result = (BYTE)(g_side ? SendBroadcastPacket((char *)g_packet,19) : ((char (__fastcall *)(const char *,int))(g_image+0x42330))((char *)g_packet,19)); break;
    case 5:
        s->result = (BYTE)(g_side ? OpenNetworkSocket((const union PeerAddress *)g_packet) : ((char (__fastcall *)(const BYTE *))(g_image+0x41ea0))(g_packet)); break;
    case 6:
        s->result = (BYTE)(g_side ? InitializeNetworkClient(g_client,(const union PeerAddress *)g_packet) : ((char (__fastcall *)(int,const BYTE *))(g_image+0x42070))(g_client,g_packet)); break;
    case 7:
        s->result = g_side ? WaitForNetworkThread(0x135,(struct sockaddr *)g_packet,14) : ((DWORD (__fastcall *)(SOCKET,const struct sockaddr *,int))(g_image+0x41fb0))(0x135,(struct sockaddr *)g_packet,14); break;
    case 9:
        s->result = (BYTE)(g_side ? CloseBroadcastSocket() : ((char (*)(void))(g_image+0x424d0))()); break;
    case 10:
        s->result = (BYTE)(g_side ? CloseReceiveSocket() : ((char (*)(void))(g_image+0x42500))()); break;
    case 8:
        hex[0] = (char)g_length; hex[1] = (char)g_optional; hex[2] = 'A'; hex[3] = 'f'; hex[4] = 0;
        if (g_side) DecodeHexString((char *)output,hex,2); else ((void (__fastcall *)(char *,const char *,int))(g_image+0x41a50))((char *)output,hex,2); break;
    }
    memcpy(s->output,output,80);
    memcpy(s->sockets,g_side ? g_adwClientSockets : (SOCKET *)(g_image+0x9bd00),32);
    if (g_side) {
        s->receive=g_dwReceiveSocket; s->broadcast=g_dwBroadcastSocket; s->error=g_dwNetworkError;
        s->flags=g_nBroadcastSendFlags; s->cached=g_nLocalAddressTransport; s->port=g_wLocalPort; s->recvLength=g_nLocalSockAddrLength; s->sendLength=g_nBroadcastAddrLength;
        memcpy(s->addresses,&g_pReceiveSockAddr,16); memcpy(s->addresses+16,&g_BroadcastSockAddr,16); memcpy(s->addresses+32,&g_CachedLocalAddress,16);
    } else {
        s->receive=*(SOCKET *)(g_image+0x6e100); s->broadcast=*(SOCKET *)(g_image+0x6e108); s->error=*(int *)(g_image+0x9bd78);
        s->flags=*(int *)(g_image+0x9bd20); s->cached=*(int *)(g_image+0x6e104); s->port=*(short *)(g_image+0x6e0fc);
        s->recvLength=*(int *)(g_image+0x9bda8); s->sendLength=*(int *)(g_image+0x9bd90);
        memcpy(s->addresses,g_image+0x9bd80,16); memcpy(s->addresses+16,g_image+0x9bd98,16); memcpy(s->addresses+32,g_image+0x9bdb0,16);
    }
}
static void Check(int kind)
{
    Snapshot s[2]; unsigned int i;
    g_kind=kind; g_side=0; Run(s); g_side=1; Run(s+1);
    if (memcmp(s,s+1,sizeof(*s)) || g_count[0]!=g_count[1] || memcmp(g_events[0],g_events[1],sizeof(g_events[0]))) {
        fprintf(stderr,"Socket mismatch kind=%d error=%d cache=%d transport=%x client=%d wait=%d length=%d optional=%d counts=%d/%d\n",
            kind,g_error,g_cached,g_transport,g_client,g_wait,g_length,g_optional,g_count[0],g_count[1]);
        for(i=0;i<sizeof(*s);++i) if(((BYTE *)s)[i]!=((BYTE *)(s+1))[i]) {fprintf(stderr,"snapshot %u: %x/%x\n",i,((BYTE *)s)[i],((BYTE *)(s+1))[i]);break;}
        for(i=0;i<sizeof(g_events[0]);++i) if(((BYTE *)g_events[0])[i]!=((BYTE *)g_events[1])[i]) {fprintf(stderr,"event %u: %x/%x\n",i,((BYTE *)g_events[0])[i],((BYTE *)g_events[1])[i]);break;}
        Fail("Socket retail/C mismatch");
    }
    ++g_cases;
}
int main(int argc,char **argv)
{
    int kind,i; static const int lengths[]={0,1,18,19,20,80,-1};
    if(argc!=2) Fail("Usage: SOCKPROBE retail.exe");
    g_image=MapRetail(argv[1]); g_hostEntry.h_addr_list=g_hosts;
    Hook(0x55d20,socket); Hook(0x55d1a,bind); Hook(0x55d38,ioctlsocket); Hook(0x55d32,recvfrom);
    Hook(0x55d44,getsockname); Hook(0x55d0e,closesocket); Hook(0x55d4a,gethostbyname); Hook(0x55d26,htons);
    Hook(0x55d2c,htonl); Hook(0x55d50,setsockopt); Hook(0x55d14,sendto); Hook(0x55d3e,connect);
    *(void **)(g_image+0xca6ac)=StartThread; HookImport("CreateThread",StartThread);
    *(void **)(g_image+0xca7ac)=WaitThread; HookImport("WaitForSingleObject",WaitThread);
    *(void **)(g_image+0xca644)=EndThread; HookImport("TerminateThread",EndThread);
    *(void **)(g_image+0xca630)=ThreadResult; HookImport("GetExitCodeThread",ThreadResult);
    for(g_optional=0;g_optional<4;++g_optional) for(i=0;i<256;++i) {g_port=(WORD)(i*257); Check(0); Check(1);}
    g_port=0x8123;
    for(g_transport=NETWORK_TRANSPORT_TAPI;g_transport<=SESSION_UDP+1;++g_transport)
        for(g_cached=0;g_cached<2;++g_cached) for(g_error=0;g_error<=15;++g_error)
            for(g_wait=0;g_wait<=3;++g_wait) for(g_client=0;g_client<8;++g_client)
                for(kind=2;kind<=7;++kind) {g_optional=g_client&1; Check(kind);}
    for(g_cached=0;g_cached<2;++g_cached) for(g_error=0;g_error<=15;++g_error) {Check(9);Check(10);}
    g_error=0;g_wait=0;g_cached=1;
    for(i=0;i<7;++i) {g_length=lengths[i]; g_available=i&1?0:19; Check(2);}
    for(g_length=0;g_length<256;++g_length) for(g_optional=0;g_optional<256;++g_optional) Check(8);
    printf("Lobby sockets: %d paired retail/C cases passed (Winsock and thread APIs controlled)\n",g_cases);
    return 0;
}
