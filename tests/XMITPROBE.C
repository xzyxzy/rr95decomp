#include "RETAIL.H"
#include "../src/NETFRAME.H"
#include <winsock.h>

int g_nNetworkTransport;
BYTE g_bIsNetworkHost;
DWORD g_adwRxFrameCounts[8], g_adwRxIdleTicks[8], g_adwSerialReceiveStage[8];
BYTE g_abClientCloseScheduled[8], g_abResendTicks[8];
SOCKET g_adwClientSockets[8];
int g_dwNetworkError;
extern DWORD g_adwSendQueueHead[8], g_adwSendMsgDoneCount[8], *g_pNetworkPacketAvailableList;
extern DWORD g_adwRecvLastFragment[8], g_adwClientXmitSeqEpoch[8], g_adwSendEpochPending[8];
extern DWORD g_adwRecvSeqEpoch[8], g_adwRecvEpochPending[8], g_adwRecvAssemblyPhase[8];
extern void *g_pNetworkPacketPool;
DWORD __fastcall GetNetworkPlayerData(int nClient);
int __fastcall ReceiveNetworkPacket(int nClient, DWORD dwTag, void *pDest, int nCapacity);

typedef struct Region { BYTE *data; DWORD rva, size; } Region;
#define REGION(name, rva) {(BYTE *)&name, rva, sizeof(name)}
static Region g_regions[] = {
    REGION(g_adwSendLastFragmentOrdinal,0x79310), REGION(g_abAckQueueTick,0x79330), REGION(g_adwSendSeqNumBase,0x793a8),
    REGION(g_adwSendQueueHead,0x793c8), REGION(g_adwSendMsgDoneCount,0x793e8), REGION(g_abRecvFragmentDone,0x79408),
    REGION(g_adwSendNextFragment,0x79808), REGION(g_abAckQueueSeq,0x79828), REGION(g_pNetworkPacketAvailableList,0x79918),
    REGION(g_adwSendQueueRings,0x79920), REGION(g_adwRecvLastFragment,0x7a320), REGION(g_adwSendWindowBase,0x7a340),
    REGION(g_adwClientXmitSeqEpoch,0x7a380), REGION(g_abSendFragmentTries,0x7a3a0), REGION(g_adwSendEpochPending,0x7a4a0),
    REGION(g_adwRecvSeqNumBase,0x7a500), REGION(g_abSendFragmentTick,0x7e3a0), REGION(g_pNetworkPacketPool,0x7e4a0),
    REGION(g_adwRecvSeqEpoch,0x7e4c8), REGION(g_adwRecvWindowBase,0x7e508), REGION(g_adwSendMsgActive,0x7e528),
    REGION(g_adwRecvEpochPending,0x7e548), REGION(g_adwRecvAssemblyPhase,0x7e568), REGION(g_abSendFragmentAcked,0x7e588),
    REGION(g_adwSendQueueTail,0x7e988), REGION(DAT_004977cc,0x977cc), REGION(g_adwSerialReceiveStage,0x977d8),
    REGION(g_adwTxIdleTicks,0x97800), REGION(g_bNetTick,0x97820), REGION(g_abClientCloseScheduled,0x97830),
    REGION(g_abResendTicks,0x97838), REGION(g_adwRxIdleTicks,0x97860), REGION(g_abHelloFrame,0x97880),
    REGION(g_adwLinkState,0x978d0), REGION(g_adwClientSockets,0x9bd00), REGION(g_dwNetworkError,0x9bd78),
    REGION(g_anRecvMsgSize,0x7a4c0), REGION(g_apRecvBuffer,0x7a4e0), REGION(g_adwRecvMsgTags,0x7e4e8),
    REGION(g_adwRxFrameCounts,0x97840), REGION(g_dwLastPeerHelloId,0x978f0)
};
#undef REGION

static BYTE *g_image;
static DWORD g_payload[8][2048];
static int g_side, g_cases, g_kind, g_client, g_size = 135, g_firstMode, g_currentMode;
static int g_transport, g_serial, g_state = 1, g_busy = 0xff, g_active = 0xff, g_closing, g_sockets = 0xff;
static int g_tail, g_queued = 2, g_owned, g_sent, g_lastTick, g_tick, g_delay;
static int g_sendMode, g_sendIndex, g_socketError, g_closeError;
static DWORD g_timer, g_priority, g_acks, g_sequence;
static DWORD g_rxPayload[8][2048], g_rxEpoch, g_rxMarks, g_unused;
static BYTE g_frame[256];
static int g_rxState = RX_PACKET_ASSEMBLING, g_rxFirst, g_rxWrap, g_txWrap, g_wire, g_frameType = XMIT_CONTINUATION;
static int g_callbackMutates, g_nullPacket;
typedef struct Event { DWORD kind, client, size; BYTE data[76]; } Event;
static Event g_events[2][192];
static int g_count[2];
typedef struct Snapshot { DWORD result, used; BYTE data[8192]; } Snapshot;

static BYTE *At(void *data, DWORD rva) { return g_side ? (BYTE *)data : g_image + rva; }
static Event *Trace(DWORD kind, DWORD client, DWORD size)
{
    Event *e;
    if (g_count[g_side] == 192) Fail("Transmit trace overflow");
    e = &g_events[g_side][g_count[g_side]++]; memset(e,0,sizeof(*e));
    e->kind = kind; e->client = client; e->size = size; return e;
}
DWORD __fastcall SendNetworkPacket(int client, BYTE *data, DWORD size)
{
    Event *e;
    if (client < 0 || client >= 8 || (size != 6 && size != 76)) Fail("Invalid transmit frame");
    e = Trace(1,client,size);
    // The retail socket path leaves the two serial-checksum bytes unspecified.
    memcpy(e->data,data,size-2);
    ((DWORD *)At(g_adwTxIdleTicks,0x97800))[client] = 0;
    return 1;
}
int PASCAL closesocket(SOCKET socket)
{
    Trace(2,(DWORD)socket,0); return g_closeError ? SOCKET_ERROR : 0;
}
int PASCAL send(SOCKET socket, const char *data, int size, int flags)
{
    Event *e;
    int result;
    if (++g_sendIndex > 8 || flags || size != 32) Fail("Socket send escaped bounded fixture");
    e = Trace(3,(DWORD)socket,size); memcpy(e->data,data,size);
    result = size; g_socketError = WSAENOTSOCK;
    switch (g_sendMode) {
    case 1: result = SOCKET_ERROR; break;
    case 2: result = SOCKET_ERROR; if (g_sendIndex == 1) g_socketError = WSAEWOULDBLOCK; break;
    case 3:
        if (g_sendIndex == 1) { result = SOCKET_ERROR; g_socketError = WSAEWOULDBLOCK; }
        else if (g_sendIndex > 2) result = SOCKET_ERROR;
        break;
    case 4: result = SOCKET_ERROR; if (g_sendIndex <= 2) g_socketError = WSAEWOULDBLOCK; break;
    case 5: result = size / 2; break;
    }
    return result;
}
int PASCAL WSAGetLastError(void) { Trace(4,g_socketError,0); return g_socketError; }
static void WINAPI Pause(DWORD delay) { if (delay) Fail("Unexpected socket retry delay"); Trace(5,delay,0); }
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static void __fastcall Complete(int client)
{
    if (client < 0 || client >= 8) Fail("Invalid completion client");
    Trace(6,client,0);
    if (g_callbackMutates) {
        ((DWORD *)At(g_adwSendLastFragmentOrdinal,0x79310))[client] = 0;
        ((DWORD *)At(g_adwSendQueueTail,0x7e988))[client] = (((DWORD *)At(g_adwSendQueueTail,0x7e988))[client] + 1) & 15;
    }
}
void __fastcall HandleGameplayFrame(int client, const BYTE *frame)
{
    Event *e = Trace(7,client,76); memcpy(e->data,frame,76);
}
static DWORD Hash(const void *data, DWORD size)
{
    const BYTE *p = (const BYTE *)data;
    DWORD value = 2166136261UL;
    while (size--) { value ^= *p++; value *= 16777619UL; }
    return value;
}
static void Initialize(void)
{
    unsigned r;
    int i,j,last,first,current;
    DWORD *ring = (DWORD *)At(g_adwSendQueueRings,0x79920);
    WORD *prior = (WORD *)At(g_abAckQueueSeq,0x79828);
    for (r = 0; r < sizeof(g_regions)/sizeof(g_regions[0]); ++r)
        memset(At(g_regions[r].data,g_regions[r].rva),0xa5,g_regions[r].size);
    last = g_size <= 63 ? 0 : (g_size - 63) / 71 + 1;
    first = g_firstMode == 0 ? 0 : g_firstMode == 1 ? last : last < 32 ? 0 : 32;
    switch (g_currentMode) {
    case 0: current = first; break;
    case 1: current = first - 1; break;
    case 2: current = first + 1; break;
    case 3: current = first + 30; break;
    case 4: current = first + 31; break;
    default: current = last + 1; break;
    }
    for (i = 0; i < 8; ++i) {
        g_payload[i][0] = 0x12345678 + i;
        ((DWORD *)At(g_adwSendLastFragmentOrdinal,0x79310))[i] = last;
        ((DWORD *)At(g_adwSendSeqNumBase,0x793a8))[i] = g_sequence + i;
        ((DWORD *)At(g_adwRecvSeqNumBase,0x7a500))[i] = g_sequence + i * 3;
        ((DWORD *)At(g_adwRecvWindowBase,0x7e508))[i] = 0xff + i;
        ((DWORD *)At(g_adwSendWindowBase,0x7a340))[i] = first;
        ((DWORD *)At(g_adwSendNextFragment,0x79808))[i] = current;
        ((DWORD *)At(g_adwSendMsgActive,0x7e528))[i] = (g_busy >> i) & 1;
        ((DWORD *)At(g_adwSerialReceiveStage,0x977d8))[i] = (g_active >> i) & 1;
        ((DWORD *)At(g_adwLinkState,0x978d0))[i] = g_state;
        ((DWORD *)At(g_adwTxIdleTicks,0x97800))[i] = g_timer;
        ((DWORD *)At(g_adwRxIdleTicks,0x97860))[i] = 0xfffffff0 + i;
        ((DWORD *)At(g_adwSendQueueTail,0x7e988))[i] = g_tail;
        ((DWORD *)At(g_adwSendQueueHead,0x793c8))[i] = (g_tail + g_queued) & 15;
        At(g_abClientCloseScheduled,0x97830)[i] = (BYTE)((g_closing >> i) & 1);
        At(g_abResendTicks,0x97838)[i] = (BYTE)g_delay;
        ((SOCKET *)At(g_adwClientSockets,0x9bd00))[i] = g_sockets & (1 << i) ? 0x100 + i : INVALID_SOCKET;
        ((int *)At(g_anRecvMsgSize,0x7a4c0))[i] = g_size;
        ((void **)At(g_apRecvBuffer,0x7a4e0))[i] = g_rxPayload[i];
        ((DWORD *)At(g_adwRecvLastFragment,0x7a320))[i] = last;
        ((DWORD *)At(g_adwRecvAssemblyPhase,0x7e568))[i] = g_rxState;
        ((DWORD *)At(g_adwRecvWindowBase,0x7e508))[i] = g_rxFirst;
        ((DWORD *)At(g_adwRecvEpochPending,0x7e548))[i] = g_rxWrap;
        ((DWORD *)At(g_adwRecvSeqEpoch,0x7e4c8))[i] = g_rxEpoch;
        ((DWORD *)At(g_adwSendEpochPending,0x7a4a0))[i] = g_txWrap;
        ((DWORD *)At(g_adwClientXmitSeqEpoch,0x7a380))[i] = g_rxEpoch;
        for (j = 0; j < 16; ++j) {
            ring[(i * 16 + j) * 5] = (DWORD)g_payload[i];
            ring[(i * 16 + j) * 5 + 1] = (DWORD)Complete;
            ring[(i * 16 + j) * 5 + 2] = 0x45670000 + i;
            ring[(i * 16 + j) * 5 + 3] = g_size;
            ring[(i * 16 + j) * 5 + 4] = g_owned;
        }
        for (j = 0; j < 15; ++j) {
            prior[i * 15 + j] = (WORD)(g_priority & (1 << j) ? 0x12f0 + j : 0xffff);
            At(g_abAckQueueTick,0x79330)[i * 15 + j] = (BYTE)(i * 16 + j);
        }
        for (j = 0; j < 32; ++j) {
            ((DWORD *)At(g_abSendFragmentAcked,0x7e588))[i * 32 + j] = (g_acks >> j) & 1;
            ((DWORD *)At(g_abRecvFragmentDone,0x79408))[i * 32 + j] = (g_rxMarks >> j) & 1;
            At(g_abSendFragmentTries,0x7a3a0)[i * 32 + j] = (BYTE)g_sent;
            At(g_abSendFragmentTick,0x7e3a0)[i * 32 + j] = (BYTE)g_lastTick;
        }
    }
    if (g_client < 0 || g_client >= 8) Fail("Invalid fixture client");
    memset(g_rxPayload[g_client],0xcd,sizeof(g_rxPayload[g_client]));
    for (i = 0; i < 256; ++i) g_frame[i] = (BYTE)(i * 71 + 37);
    g_frame[0] = (BYTE)g_frameType; g_frame[1] = (BYTE)g_tick;
    g_frame[2] = (BYTE)(g_wire + ((DWORD *)At((g_kind == 11 || (g_kind == 14 && g_frameType == XMIT_PRIORITY)) ?
        g_adwSendSeqNumBase : g_adwRecvSeqNumBase,(g_kind == 11 || (g_kind == 14 && g_frameType == XMIT_PRIORITY)) ? 0x793a8 : 0x7a500))[g_client]);
    if (g_frameType == XMIT_FIRST) { *(DWORD *)(g_frame+3) = g_size; *(DWORD *)(g_frame+7) = 0x12345678; }
    if (g_kind == 15 || g_frameType == RX_HANDSHAKE) *(DWORD *)(g_frame+4) = *(DWORD *)(At(g_abHelloFrame,0x97880)+4) + g_wire;
    *(DWORD **)At(&g_pNetworkPacketAvailableList,0x79918) = 0;
    *(void **)At(&g_pNetworkPacketPool,0x7e4a0) = g_payload;
    *At(&g_bNetTick,0x97820) = (BYTE)g_tick;
    if (g_side) { g_nNetworkTransport = g_transport; g_bIsNetworkHost = (BYTE)g_serial; }
    else { *(int *)(g_image + 0x6c4cc) = g_transport; g_image[0xc5af9] = (BYTE)g_serial; }
    g_count[g_side] = 0; g_sendIndex = 0; g_socketError = 0;
}
static void Run(Snapshot *s)
{
    unsigned r;
    int i;
    Initialize(); memset(s,0,sizeof(*s));
    switch (g_kind) {
    case 0: s->result = g_side ? SendPriorityPacket(g_client) : ((int (__fastcall *)(int))(g_image+0x1230))(g_client); break;
    case 1: if (g_side) BuildNetworkPacket(g_client); else ((void (__fastcall *)(int))(g_image+0x1730))(g_client); break;
    case 2: if (g_side) ProcessNetworkTransmit(); else ((void (*)(void))(g_image+0x3b6f0))(); break;
    case 3: if (g_side) SendNetworkStatus(g_client); else ((void (__fastcall *)(int))(g_image+0x3c3f0))(g_client); break;
    case 4: if (g_side) CloseNetworkSocket(g_client); else ((void (__fastcall *)(int))(g_image+0x41e70))(g_client); break;
    case 5: if (g_side) SendNetworkData(g_client,(const char *)g_payload[g_client],32);
        else ((void (__fastcall *)(int,const char *,int))(g_image+0x428a0))(g_client,(const char *)g_payload[g_client],32); break;
    case 6: if (g_side) UpdateNetworkPriority(g_client,(BYTE)g_wire,(BYTE)g_tick);
        else ((void (__fastcall *)(int,WORD,BYTE))(g_image+0x11a0))(g_client,(WORD)g_wire,(BYTE)g_tick); break;
    case 7: s->result = g_side ? ExpandAckSequence(g_client,(BYTE)g_wire) :
        ((int (__fastcall *)(int,BYTE))(g_image+0x10e0))(g_client,(BYTE)g_wire); break;
    case 8: s->result = g_side ? ExpandReceiveSequence(g_client,(BYTE)g_wire) :
        ((int (__fastcall *)(int,BYTE))(g_image+0x1120))(g_client,(BYTE)g_wire); break;
    case 9:
        ((DWORD *)At(g_adwSendWindowBase,0x7a340))[g_client] = g_wire;
        if (g_side) UpdateNetworkState(g_client); else ((void (__fastcall *)(int))(g_image+0x1350))(g_client); break;
    case 10:
        ((DWORD *)At(g_adwRecvWindowBase,0x7e508))[g_client] = g_wire;
        if (g_side) AdvanceNetworkState(g_client); else ((void (__fastcall *)(int))(g_image+0x1660))(g_client); break;
    case 11: if (g_side) ConfirmPacketReceive(g_client,g_frame); else ((void (__fastcall *)(int,const BYTE *))(g_image+0x12c0))(g_client,g_frame); break;
    case 12: if (g_side) ProcessNetworkEventQueue(g_client); else ((void (__fastcall *)(int))(g_image+0x1010))(g_client); break;
    case 13: if (g_side) ProcessNetworkPacket(g_client,g_frame); else ((void (__fastcall *)(int,const BYTE *))(g_image+0x13d0))(g_client,g_frame); break;
    case 14: if (g_side) DispatchNetworkPacket(g_client,g_frame); else ((void (__fastcall *)(int,const BYTE *))(g_image+0x3b8c0))(g_client,g_frame); break;
    case 15: s->result = g_side ? HandlePacketHandshake(g_client,g_frame) :
        ((DWORD (__fastcall *)(int,const BYTE *))(g_image+0x3c430))(g_client,g_frame); break;
    case 16: if (g_side) ExecuteNetworkCallback(g_client,g_nullPacket ? 0 : g_payload[g_client],(BYTE)g_owned,g_unused);
        else ((void (__fastcall *)(int,DWORD *,BYTE,DWORD))(g_image+0x1080))(g_client,g_nullPacket ? 0 : g_payload[g_client],(BYTE)g_owned,g_unused); break;
    case 17: {
        BYTE output[8192];
        int round,j,fragment,last,offset,length,attempt,blockStart,blockEnd;
        DWORD base,tag;
        last = g_size <= 63 ? 0 : (g_size-63)/71+1;
        for (round = 0; round < 2; ++round) {
            base = ((DWORD *)At(g_adwRecvSeqNumBase,0x7a500))[g_client];
            for (j = 0; j <= last; ++j) {
                fragment = j;
                if (j && g_currentMode == 1) {
                    blockStart = ((j-1)/30)*30+1; blockEnd = blockStart+29;
                    if (blockEnd > last) blockEnd = last;
                    fragment = blockEnd-(j-blockStart);
                }
                memset(g_frame,0,sizeof(g_frame));
                g_frame[0] = (BYTE)(fragment ? XMIT_CONTINUATION : XMIT_FIRST);
                g_frame[1] = (BYTE)j; g_frame[2] = (BYTE)(base+fragment);
                offset = fragment ? fragment*71-8 : 0;
                length = fragment ? 71 : 63;
                if (g_size-offset < length) length = g_size-offset;
                if (!fragment) { *(DWORD *)(g_frame+3)=g_size; *(DWORD *)(g_frame+7)=0x76543210; }
                memcpy(g_frame+(fragment ? 3 : 11),(BYTE *)g_payload[g_client]+offset,length);
                for (attempt = 0; attempt < (g_currentMode == 2 ? 2 : 1); ++attempt) {
                    if (g_side) DispatchNetworkPacket(g_client,g_frame);
                    else ((void (__fastcall *)(int,const BYTE *))(g_image+0x3b8c0))(g_client,g_frame);
                }
            }
            tag = g_side ? GetNetworkPlayerData(g_client) : ((DWORD (__fastcall *)(int))(g_image+0x1b00))(g_client);
            if (tag != 0x76543210) Fail("Reassembly did not publish the completed message");
            memset(output,0x9a,sizeof(output));
            length = g_side ? ReceiveNetworkPacket(g_client,tag,output,g_size) :
                ((int (__fastcall *)(int,DWORD,void *,int))(g_image+0x1b20))(g_client,tag,output,g_size);
            if (length != g_size || memcmp(output,g_payload[g_client],g_size)) Fail("Reassembled payload differs from fixture");
            s->result = s->result * 33 + Hash(output,sizeof(output));
        }
        break;
    }
    }
    for (r = 0; r < sizeof(g_regions)/sizeof(g_regions[0]); ++r) {
        if (s->used + g_regions[r].size > sizeof(s->data)) Fail("Transmit snapshot overflow");
        memcpy(s->data+s->used,At(g_regions[r].data,g_regions[r].rva),g_regions[r].size); s->used += g_regions[r].size;
    }
    for (i = 0; i < 8; ++i) { memcpy(s->data+s->used,g_payload[i],4); s->used += 4; }
    if (g_kind == 13 || g_kind == 14) {
        DWORD hash = Hash(g_rxPayload[g_client],sizeof(g_rxPayload[g_client]));
        memcpy(s->data+s->used,&hash,4); s->used += 4;
    }
}
static void Check(int kind)
{
    Snapshot s[2];
    g_kind = kind; g_side = 0; Run(s); g_side = 1; Run(s+1);
    if (memcmp(s,s+1,sizeof(*s)) || g_count[0] != g_count[1] ||
        memcmp(g_events[0],g_events[1],g_count[0]*sizeof(Event))) {
        fprintf(stderr,"Transmit mismatch case=%d kind=%d client=%d size=%d first=%d current=%d timer=%lx priority=%lx ack=%lx state=%d busy=%x closing=%x sent=%d tick=%d/%d delay=%d transport=%d serial=%d events=%d/%d\n",
            g_cases,kind,g_client,g_size,g_firstMode,g_currentMode,g_timer,g_priority,g_acks,g_state,g_busy,g_closing,
            g_sent,g_lastTick,g_tick,g_delay,g_transport,g_serial,g_count[0],g_count[1]);
        Fail("Retail and C transmit state or frames differ");
    }
    ++g_cases;
}
int main(int argc, char **argv)
{
    int i,j,k,m,mode;
    int sizes[] = {0,1,62,63,64,133,134,135,204,205,206,2200,2272,4095};
    DWORD priorities[] = {0,1,0x4000,0x5555,0x7fff};
    DWORD acks[] = {0,1,0x80000000,0xaaaaaaaa,0xffffffff};
    DWORD timers[] = {0,22,23,24,25,0xffffffff,0x7fffffff,0x80000000};
    int masks[] = {0,1,0x55,0x80,0xff};
    int states[] = {0,1,2,-1};
    if (argc != 2) Fail("Usage: XMITPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Hook(0x3b830,SendNetworkPacket); Hook(0x55d0e,closesocket); Hook(0x55d74,send); Hook(0x55d6e,WSAGetLastError);
    Hook(0x3e9c0,HandleGameplayFrame);
    HookImport("Sleep",Pause); *(void **)(g_image+0xca6a0) = Pause;
    for (i = 0; i < 8; ++i) for (j = 0; j < 2048; ++j) g_payload[i][j] = 0xabcd0000 + i * 2048 + j;
    for (g_client = 0; g_client < 8; ++g_client) {
        for (i = 0; i < 5; ++i) for (j = 0; j < 256; ++j) {
            g_priority = priorities[i]; g_sequence = j; Check(0);
        }
        for (i = 0; i < 4; ++i) { g_state = states[i]; Check(3); }
        for (g_sockets = 0; g_sockets <= 0xff; g_sockets += 0xff) {
            for (g_closeError = 0; g_closeError < 2; ++g_closeError) Check(4);
            for (g_sendMode = 0; g_sendMode < 6; ++g_sendMode) Check(5);
        }
    }
    g_sockets = 0xff; g_priority = 0; g_state = 1; g_closeError = 0;
    for (g_client = 0; g_client < 8; ++g_client) for (i = 0; i < 14; ++i) {
        g_size = sizes[i];
        for (g_firstMode = 0; g_firstMode < 3; ++g_firstMode) for (g_currentMode = 0; g_currentMode < 6; ++g_currentMode) {
            for (j = 0; j < 5; ++j) for (mode = 0; mode < 4; ++mode) {
                g_acks = acks[j]; g_sent = mode == 0 ? 0 : mode == 3 ? 255 : 1;
                g_tick = mode & 1 ? 0 : 255; g_lastTick = mode & 1 ? 255 : 0; g_delay = mode & 2 ? 127 : 1;
                Check(1);
            }
        }
    }
    g_size = 135; g_firstMode = g_currentMode = 0; g_acks = 0;
    for (g_client = 0; g_client < 8; ++g_client) for (g_tick = 0; g_tick < 256; ++g_tick) {
        g_sent = 1; g_lastTick = 127; g_delay = 1; Check(1);
    }
    g_client = 0;
    for (mode = 0; mode < 3; ++mode) for (g_serial = 0; g_serial < 2; ++g_serial) {
        g_transport = NETWORK_TRANSPORT_TAPI + mode;
        for (i = 0; i < 8; ++i) for (j = 0; j < 4; ++j) for (k = 0; k < 5; ++k) for (m = 0; m < 5; ++m) {
            g_timer = timers[i]; g_state = states[j]; g_priority = priorities[k];
            g_active = masks[m]; g_busy = masks[(m+1)%5]; g_closing = masks[(m+2)%5]; g_sockets = masks[(m+3)%5];
            g_tail = m & 1 ? 15 : 0; g_owned = m & 1; g_queued = m == 4 ? 15 : 2;
            g_sent = k & 1; g_tick = 0; g_lastTick = 255; g_delay = k & 2 ? 2 : 1;
            g_closeError = k & 1; Check(2);
        }
    }
    g_client = 0; g_size = 135; g_firstMode = g_currentMode = 0; g_acks = 0;
    g_closing = 0; g_owned = 0; g_tail = 0; g_queued = 2;
    for (g_client = 0; g_client < 8; ++g_client) for (i = 0; i < 4; ++i) {
        g_sequence = i == 0 ? 0 : i == 1 ? 255 : i == 2 ? 0xffffff00 : 0xffffffff;
        for (g_rxWrap = 0; g_rxWrap < 2; ++g_rxWrap) for (j = 0; j < 3; ++j) {
            g_txWrap = g_rxWrap; g_rxEpoch = j == 0 ? 0 : j == 1 ? 256 : 0xfffffe00;
            for (g_wire = 0; g_wire < 256; ++g_wire) { Check(7); Check(8); }
        }
    }
    g_rxEpoch = 0;
    for (g_client = 0; g_client < 8; ++g_client) for (g_rxWrap = 0; g_rxWrap < 2; ++g_rxWrap) {
        g_txWrap = g_rxWrap;
        for (g_wire = 0; g_wire < 512; ++g_wire) { Check(9); Check(10); }
    }
    g_rxWrap = g_txWrap = 0;
    for (g_client = 0; g_client < 8; ++g_client) for (i = 0; i < 5; ++i) {
        g_priority = priorities[i];
        for (g_wire = 0; g_wire < 512; ++g_wire) { g_tick = g_wire ^ 0x5a; Check(6); }
    }
    for (g_client = 0; g_client < 8; ++g_client) for (g_owned = 0; g_owned < 256; ++g_owned) {
        for (g_callbackMutates = 0; g_callbackMutates < 2; ++g_callbackMutates) {
            Check(12);
            for (g_nullPacket = 0; g_nullPacket < 2; ++g_nullPacket) {
                g_unused = g_nullPacket ? 0xffffffff : 0x12345678; Check(16);
            }
        }
    }
    g_nullPacket = g_callbackMutates = 0; g_owned = 5; g_priority = 0; g_sequence = 255;
    for (g_client = 0; g_client < 8; ++g_client) for (i = 0; i < 4; ++i) {
        g_size = sizes[i * 4];
        for (g_firstMode = 0; g_firstMode < 2; ++g_firstMode) for (j = 0; j < 3; ++j) {
            g_acks = acks[j * 2];
            for (g_wire = 0; g_wire < 90; ++g_wire) Check(11);
        }
    }
    g_acks = 0; g_owned = 0; g_firstMode = 0; g_wire = 0; g_rxFirst = 0;
    for (g_client = 0; g_client < 8; ++g_client) for (i = 0; i < 14; ++i) {
        g_size = sizes[i];
        for (g_rxState = 0; g_rxState < 3; ++g_rxState) for (j = 0; j < 3; ++j) {
            g_frameType = j == 0 ? XMIT_FIRST : j == 1 ? XMIT_CONTINUATION : RX_AGGREGATE;
            for (g_rxFirst = 0; g_rxFirst < 3; ++g_rxFirst) for (k = 0; k < 8; ++k) {
                g_wire = k < 4 ? k : k == 4 ? 30 : k == 5 ? 31 : k == 6 ? 240 : 255;
                Check(13); Check(14);
            }
        }
    }
    g_rxFirst = 0; g_rxState = RX_PACKET_IDLE;
    for (g_client = 0; g_client < 8; ++g_client) for (i = 0; i < 14; ++i) {
        g_size = sizes[i];
        for (g_currentMode = 0; g_currentMode < 3; ++g_currentMode) Check(17);
    }
    g_frameType = RX_HANDSHAKE;
    for (g_client = 0; g_client < 8; ++g_client) for (g_state = 0; g_state < 4; ++g_state) {
        for (g_wire = 0; g_wire < 2; ++g_wire) { Check(15); Check(14); }
        g_frameType = RX_GAMEPLAY; Check(14); g_frameType = 255; Check(14); g_frameType = RX_HANDSHAKE;
    }
    printf("Transport/ACK/reassembly: %d paired retail/C cases passed (frame-send, gameplay and Winsock boundaries controlled)\n",g_cases);
    return 0;
}
