#include "RETAIL.H"
#include "../src/NETSESSION.H"
#include <stdarg.h>

int __fastcall ResetAllNetworkClients(const DWORD *, int);
void __fastcall InitializeNetworkInfo(const DWORD *, int);
char InitializeNetworkLayer(void);
void __fastcall EncodeHexString(char *, const BYTE *, int);
char __fastcall EncodeHexNibble(BYTE);
char __fastcall SendNetworkDatagram(void *, int, const char *, int);
char __fastcall ReceiveBroadcastPacket(char *, int);
char *__stdcall FormatNetworkAddress(struct sockaddr);
extern char g_szNetworkAddressText[80];
extern int g_nBroadcastRecvAddrLength;
extern struct sockaddr g_BroadcastRecvAddr;
SOCKET g_dwBroadcastSocket;

DWORD g_adwSerialReceiveStage[8], g_dwLastPeerHelloId;
BYTE g_bNetTick, g_abHelloFrame[76];
SOCKET g_adwClientSockets[8], g_dwReceiveSocket;
char g_bWinsockStarted, g_szLocalHostName[80];
int g_dwNetworkError, g_nNetworkTransport;
static char *g_strings[512];
char **g_pLocaleStrings = g_strings;
static BYTE *g_retail;
static int g_side, g_kind, g_case, g_count, g_events[256];
static BYTE g_input[64], g_peer[16];
static char g_hex[129];
static DWORD g_id;
static struct Result {
    int result, count, events[256], error;
    DWORD counts[3][8], helloId;
    BYTE priorities[8], tick, frame[76], peer[16];
    SOCKET sockets[8], receive;
    char started, hostname[80], hex[129], formatted[80], received[64];
    int addressSize;
    SOCKET broadcast;
    BYTE address[16];
} g_results[2];
#define ACTIVE(t,s,a) (*(t *)(g_side ? (void *)&(s) : (void *)(g_retail + (a) - 0x400000)))

static void Event(int value) { if (g_count == 256) Fail("boot trace overflow"); g_events[g_count++] = value; }
static void Patch(DWORD address, void *function)
{
    BYTE *p = g_retail + address - 0x400000;
    p[0] = 0xe9; *(DWORD *)(p + 1) = (DWORD)function - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
u_short WINAPI htons(u_short value) { return (value >> 8) | (value << 8); }
u_short WINAPI ntohs(u_short value) { return (value >> 8) | (value << 8); }
void __fastcall ShutdownNetworkClient(int client)
{
    Event(1); Event(client);
    Event(ACTIVE(DWORD,g_adwRxFrameCounts[client],0x497840 + client*4));
    Event(ACTIVE(DWORD,g_adwRxIdleTicks[client],0x497860 + client*4));
    Event(ACTIVE(DWORD,g_adwSerialReceiveStage[client],0x4977d8 + client*4));
    ACTIVE(DWORD,g_adwRxFrameCounts[client],0x497840 + client*4) = 123;
    ACTIVE(DWORD,g_adwRxIdleTicks[client],0x497860 + client*4) = 456;
    ACTIVE(DWORD,g_adwSerialReceiveStage[client],0x4977d8 + client*4) = 789;
}
void __cdecl ShowErrorMessage(const char *caption, const char *format, ...)
{
    va_list args;
    Event(2); Event(caption-g_strings[0]); Event(format-g_strings[0]);
    va_start(args,format); Event(va_arg(args,int)); va_end(args);
}
int WINAPI WSAStartup(WORD version, LPWSADATA data)
{
    static int errors[] = {0,WSAEINVAL,WSASYSNOTREADY,WSAVERNOTSUPPORTED,WSANOTINITIALISED,WSAEFAULT};
    Event(3); Event(version); memset(data,0x66,sizeof(*data)); return errors[g_case%6];
}
int WINAPI gethostname(char *name, int size)
{
    if (name != (g_side ? g_szLocalHostName : (char *)(g_retail+0xc1220))) Fail("hostname output differs");
    Event(4); Event(size); strcpy(name,"paired-host"); return g_case&1 ? SOCKET_ERROR : 0;
}
void CloseReceiveSocket(void)
{
    Event(5); Event(ACTIVE(SOCKET,g_dwReceiveSocket,0x46e100));
    ACTIVE(SOCKET,g_dwReceiveSocket,0x46e100)=INVALID_SOCKET;
}
int __fastcall InitializeUdpAddress(void *address, int *family, int *protocol, DWORD port)
{
    Event(6); Event(port);
    if (!family || !protocol) Fail("UDP address outputs missing");
    *family=AF_INET; *protocol=0;
    ((WORD *)address)[0]=AF_INET; ((WORD *)address)[1]=(WORD)port;
    *(DWORD *)((BYTE *)address+4)=0;
    return 16;
}
int __fastcall InitializeIpxAddress(void *address, int *family, int *protocol, DWORD port)
{
    Event(7); Event(port); Event(family!=0); Event(protocol!=0);
    if (family) *family=AF_IPX;
    if (protocol) *protocol=1000;
    ((WORD *)address)[0]=AF_IPX; ((WORD *)address)[6]=(WORD)port;
    return 14;
}
SOCKET WINAPI socket(int family, int type, int protocol)
{
    Event(8); Event(family); Event(type); Event(protocol);
    return (g_case&7)==1 ? INVALID_SOCKET : 100+g_case;
}
int WINAPI bind(SOCKET socket, const struct sockaddr *address, int size)
{
    int i; Event(9); Event(socket); Event(size);
    for(i=0;i<size;++i)Event(((const BYTE *)address)[i]);
    return (g_case&7)==2 ? SOCKET_ERROR : 0;
}
int WINAPI sendto(SOCKET socket, const char *data, int size, int flags, const struct sockaddr *peer, int peerSize)
{
    int i; Event(10); Event(socket); Event(size); Event(flags); Event(peerSize);
    if(data!=(const char *)g_input || peer!=(const struct sockaddr *)g_peer)Fail("datagram buffer differs");
    for(i=0;i<peerSize;++i)Event(((const BYTE *)peer)[i]);
    return (g_case&7)==3 ? SOCKET_ERROR : size;
}
int WINAPI closesocket(SOCKET socket){Event(11);Event(socket);return (g_case&7)==4 ? SOCKET_ERROR : 0;}

int WINAPI setsockopt(SOCKET socket,int level,int option,const char *value,int size)
{
    Event(12);Event(socket);Event(level);Event(option);Event(size);Event(*(const int *)value);
    return (g_case&7)==5 ? SOCKET_ERROR : 0;
}
int WINAPI ioctlsocket(SOCKET socket,long command,u_long *available)
{
    static DWORD values[]={0,1,57,255,256,257,0x80000000,0xffffffff};
    Event(13);Event(socket);Event(command);*available=values[(g_case>>3)&7];
    return (g_case&7)==6 ? SOCKET_ERROR : 0;
}
int WINAPI recvfrom(SOCKET socket,char *data,int size,int flags,struct sockaddr *address,int *addressSize)
{
    Event(14);Event(socket);Event(size);Event(flags);Event(*addressSize);
    if(data!=(char *)g_input)Fail("broadcast output differs");
    memset(data,0x19,size);memset(address,0x28,16);*addressSize=14;
    return (g_case&7)==7 ? SOCKET_ERROR : size-1;
}

static void Reset(void)
{
    int i;
    g_count=0; memset(g_events,0,sizeof(g_events));
    for(i=0;i<8;++i){g_adwRxFrameCounts[i]=g_case+i;g_adwRxIdleTicks[i]=g_case-i;g_adwSerialReceiveStage[i]=g_case^i;g_abResendTicks[i]=(BYTE)(g_case+i*2);g_adwClientSockets[i]=1000+i;}
    g_dwLastPeerHelloId=0x789abcde; g_bNetTick=(BYTE)g_case;
    memset(g_abHelloFrame,0x65,sizeof(g_abHelloFrame));
    g_dwReceiveSocket=g_case&1 ? INVALID_SOCKET : 123;
    g_dwNetworkError=456; g_nNetworkTransport=g_case&2 ? SESSION_UDP : 0x186;
    g_bWinsockStarted=(char)(g_case%3); memset(g_szLocalHostName,0x43,sizeof(g_szLocalHostName));
    for(i=0;i<64;++i)g_input[i]=(BYTE)(g_case+i*13);
    for(i=0;i<16;++i)g_peer[i]=(BYTE)(g_case+i*7);
    memset(g_hex,0x77,sizeof(g_hex)); g_id=0x12340000+g_case;
    memcpy(g_retail+0x97840,g_adwRxFrameCounts,sizeof(g_adwRxFrameCounts));
    memcpy(g_retail+0x97860,g_adwRxIdleTicks,sizeof(g_adwRxIdleTicks));
    memcpy(g_retail+0x977d8,g_adwSerialReceiveStage,sizeof(g_adwSerialReceiveStage));
    memcpy(g_retail+0x97838,g_abResendTicks,sizeof(g_abResendTicks));
    memcpy(g_retail+0x97880,g_abHelloFrame,sizeof(g_abHelloFrame));
    *(DWORD *)(g_retail+0x978f0)=g_dwLastPeerHelloId; g_retail[0x97820]=g_bNetTick;
    memcpy(g_retail+0x9bd00,g_adwClientSockets,sizeof(g_adwClientSockets));
    *(SOCKET *)(g_retail+0x6e100)=g_dwReceiveSocket;
    *(int *)(g_retail+0x9bd78)=g_dwNetworkError; *(int *)(g_retail+0x6c4cc)=g_nNetworkTransport;
    g_retail[0x6e10c]=g_bWinsockStarted; memcpy(g_retail+0xc1220,g_szLocalHostName,sizeof(g_szLocalHostName));
    *(void **)(g_retail+0x75378)=g_pLocaleStrings;
    g_dwBroadcastSocket=g_case&16 ? 234 : INVALID_SOCKET;
    g_nBroadcastRecvAddrLength=g_case&2 ? 16 : 14;
    memset(&g_BroadcastRecvAddr,0x28,16);memset(g_szNetworkAddressText,0x69,80);
    *(SOCKET *)(g_retail+0x6e108)=g_dwBroadcastSocket;
    *(int *)(g_retail+0x9bcf8)=g_nBroadcastRecvAddrLength;
    memcpy(g_retail+0x9bdc0,&g_BroadcastRecvAddr,16);memcpy(g_retail+0x9bd28,g_szNetworkAddressText,80);
}
static int Invoke(void)
{
    switch(g_kind){
    case 0:return g_side ? ResetAllNetworkClients(&g_id,g_case%3) : ((int (__fastcall *)(const DWORD *,int))(g_retail+0x3b2b0))(&g_id,g_case%3);
    case 1:
        if(g_side)InitializeNetworkInfo(&g_id,g_case%3);
        else ((void (__fastcall *)(const DWORD *,int))(g_retail+0x3c380))(&g_id,g_case%3);
        return 0;
    case 2:return (BYTE)(g_side ? InitializeNetworkLayer() : ((char (*)(void))(g_retail+0x426c0))());
    case 3:
        if(g_side)EncodeHexString(g_hex,g_input,g_case%65);
        else ((void (__fastcall *)(char *,const BYTE *,int))(g_retail+0x41ad0))(g_hex,g_input,g_case%65);
        return 0;
    case 4:return (BYTE)(g_side ? EncodeHexNibble((BYTE)g_case) : ((char (__fastcall *)(BYTE))(g_retail+0x41b20))((BYTE)g_case));
    case 5:return (BYTE)(g_side ? SendNetworkDatagram(g_peer,g_case,(char *)g_input,g_case%65) : ((char (__fastcall *)(void *,int,const char *,int))(g_retail+0x41b40))(g_peer,g_case,(char *)g_input,g_case%65));
    case 6:return (BYTE)(g_side ? ReceiveBroadcastPacket((char *)g_input,g_case%65) : ((char (__fastcall *)(char *,int))(g_retail+0x42530))((char *)g_input,g_case%65));
    case 7:{
        char *result=g_side ? FormatNetworkAddress(*(struct sockaddr *)g_peer) : ((char *(__stdcall *)(struct sockaddr))(g_retail+0x42900))(*(struct sockaddr *)g_peer);
        if(result!=(g_side ? g_szNetworkAddressText : (char *)(g_retail+0x9bd28)))Fail("formatted address pointer differs");
        return 0;
    }
    }
    return 0;
}
static void Capture(int result)
{
    struct Result *out=&g_results[g_side];
    memset(out,0,sizeof(*out));out->result=result;out->count=g_count;memcpy(out->events,g_events,sizeof(g_events));
    memcpy(out->counts[0],g_side?(void *)g_adwRxFrameCounts:g_retail+0x97840,32);
    memcpy(out->counts[1],g_side?(void *)g_adwRxIdleTicks:g_retail+0x97860,32);
    memcpy(out->counts[2],g_side?(void *)g_adwSerialReceiveStage:g_retail+0x977d8,32);
    out->helloId=ACTIVE(DWORD,g_dwLastPeerHelloId,0x4978f0);out->tick=ACTIVE(BYTE,g_bNetTick,0x497820);
    memcpy(out->priorities,g_side?g_abResendTicks:g_retail+0x97838,8);
    memcpy(out->frame,g_side?g_abHelloFrame:g_retail+0x97880,76);
    memcpy(out->sockets,g_side?(void *)g_adwClientSockets:g_retail+0x9bd00,32);
    out->receive=ACTIVE(SOCKET,g_dwReceiveSocket,0x46e100);out->error=ACTIVE(int,g_dwNetworkError,0x49bd78);
    out->started=ACTIVE(char,g_bWinsockStarted,0x46e10c);
    memcpy(out->hostname,g_side?(void *)g_szLocalHostName:g_retail+0xc1220,80);
    memcpy(out->peer,g_peer,16);memcpy(out->hex,g_hex,129);
    memcpy(out->formatted,g_side ? g_szNetworkAddressText : (char *)(g_retail+0x9bd28),80);
    memcpy(out->received,g_input,64);
    out->addressSize=ACTIVE(int,g_nBroadcastRecvAddrLength,0x49bcf8);
    out->broadcast=ACTIVE(SOCKET,g_dwBroadcastSocket,0x46e108);
    memcpy(out->address,g_side ? (void *)&g_BroadcastRecvAddr : g_retail+0x9bdc0,16);
}
int main(int argc,char **argv)
{
    static char labels[512];int i;
    if(argc!=2)Fail("usage: BOOTPROBE retail.exe");
    g_retail=MapRetail(argv[1]);
    for(i=0;i<512;++i)g_strings[i]=labels+i;
    Patch(0x401bf0,ShutdownNetworkClient);Patch(0x443120,ShowErrorMessage);
    Patch(0x442500,CloseReceiveSocket);Patch(0x441c90,InitializeUdpAddress);Patch(0x441cd0,InitializeIpxAddress);
    Patch(0x455d5c,WSAStartup);Patch(0x455d56,gethostname);Patch(0x455d26,htons);
    Patch(0x455d20,socket);Patch(0x455d1a,bind);Patch(0x455d14,sendto);Patch(0x455d0e,closesocket);
    Patch(0x455d50,setsockopt);Patch(0x455d38,ioctlsocket);Patch(0x455d32,recvfrom);
    Patch(0x455d7a,ntohs);Patch(0x455e30,sprintf);
    for(g_kind=0;g_kind<8;++g_kind)for(g_case=0;g_case<8192;++g_case){
        for(g_side=0;g_side<2;++g_side){Reset();Capture(Invoke());}
        if(memcmp(g_results,g_results+1,sizeof(g_results[0]))){
            fprintf(stderr,"boot mismatch kind=%d case=%d events=%d/%d result=%d/%d\n",g_kind,g_case,g_results[0].count,g_results[1].count,g_results[0].result,g_results[1].result);
            for(i=0;i<g_results[0].count||i<g_results[1].count;++i)if(g_results[0].events[i]!=g_results[1].events[i])fprintf(stderr,"event %d: %d/%d\n",i,g_results[0].events[i],g_results[1].events[i]);
            Fail("network boot state differs");
        }
    }
    puts("PASS: 65536 paired network initialization, hex, datagram and broadcast cases; all socket and error boundaries intercepted");
    return 0;
}
