#include "RETAIL.H"

int __fastcall CalculatePacketIndex(int);
void __fastcall StartQueuedTransmit(int);
int __fastcall QueueNetworkEvent(int, const void *, DWORD, DWORD, DWORD);
int __fastcall ProcessNetworkMessage(int, const void *, DWORD, DWORD, DWORD);
int __fastcall SendNetworkMessage(int, const void *, DWORD, DWORD, DWORD, void (__fastcall *)(int, const void *));
DWORD *AcquireNetworkPacket(void);
void __fastcall BroadcastNetworkMessage(int, DWORD, const void *, DWORD);
void __fastcall SendSessionDecrement(int);
void __fastcall DecrementSessionCounter(int, const void *);
void __fastcall EndMessageDialog(int);
extern DWORD g_adwSendMsgCount[8], g_adwSendLastFragmentOrdinal[8], g_adwSendNextFragment[8], g_adwSendWindowBase[8];
extern DWORD g_adwClientXmitSeqEpoch[8], g_adwSendEpochPending[8], g_adwSendMsgActive[8];
extern BYTE g_abSendFragmentAcked[1024], g_abSendFragmentTries[256], g_abSendFragmentTick[256];
extern HWND g_hMessageDialog;
DWORD g_adwSendQueueHead[8], g_adwSendQueueTail[8], g_adwSendQueueRings[8 * 16 * 5];
DWORD *g_pNetworkPacketAvailableList;
void *g_pNetworkPacketPool;
BYTE g_abSessionRoster[0x108], g_bIsNetworkHost, g_dwSessionCounter;

static BYTE *g_image;
static DWORD g_payload[128];
static struct { DWORD before[4], data[16][32], after[4]; } g_pool;
static int g_side, g_cases, g_client, g_kind, g_enabled = 1, g_free = 16, g_serial, g_session = 1;
static int g_head, g_tail, g_busy, g_ack, g_drain, g_dialog = 1;
static DWORD g_size = 1, g_flags = 1, g_sequence, g_active = 0xff;
typedef struct Event { DWORD kind, a, b; } Event;
static Event g_events[2][32];
static int g_count[2];
typedef struct Snapshot {
    DWORD result, freeHead, heads[8], sequences[8], ring[8 * 16 * 5], resets[6][8];
    BYTE roster[0x108], retry[1024], sent[256], acknowledged[256], session;
    DWORD pool[sizeof(g_pool) / sizeof(DWORD)];
} Snapshot;
static const DWORD g_resetRva[] = {0x79310,0x79808,0x7a340,0x7a380,0x7a4a0,0x7e528};

static void Trace(DWORD kind, DWORD a, DWORD b)
{
    Event *e;
    if (g_count[g_side] == 32) Fail("Queue trace overflow");
    e = &g_events[g_side][g_count[g_side]++]; e->kind = kind; e->a = a; e->b = b;
}
void ShutdownNetworkSockets(void) { Trace(1, 0, 0); }
void ResetGlobalNetworkState(void) { Trace(2, 0, 0); }
static void __fastcall Complete(int client, const void *packet) { (void)packet; Trace(3, client, 0); }
static BOOL WINAPI End(HWND window, int result) { Trace(4, (DWORD)window, result); return TRUE; }
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static DWORD *ResetArray(int i)
{
    if (!g_side) return (DWORD *)(g_image + g_resetRva[i]);
    switch (i) {
    case 0: return g_adwSendLastFragmentOrdinal;
    case 1: return g_adwSendNextFragment;
    case 2: return g_adwSendWindowBase;
    case 3: return g_adwClientXmitSeqEpoch;
    case 4: return g_adwSendEpochPending;
    default: return g_adwSendMsgActive;
    }
}
static void Initialize(void)
{
    int i, j;
    DWORD *heads = g_side ? g_adwSendQueueHead : (DWORD *)(g_image + 0x793c8);
    DWORD *tails = g_side ? g_adwSendQueueTail : (DWORD *)(g_image + 0x7e988);
    DWORD *seq = g_side ? g_adwSendMsgCount : (DWORD *)(g_image + 0x7e4a8);
    DWORD *ring = g_side ? g_adwSendQueueRings : (DWORD *)(g_image + 0x79920);
    BYTE *roster = g_side ? g_abSessionRoster : g_image + 0x97300;

    g_count[g_side] = 0; memset(g_events[g_side], 0, sizeof(g_events[g_side]));
    memset(&g_pool, 0xac, sizeof(g_pool));
    for (i = 0; i < 16; ++i) g_pool.data[i][0] = i + 1 < g_free ? (DWORD)g_pool.data[i + 1] : 0;
    for (i = 0; i < 128; ++i) g_payload[i] = 0x89877665UL + i;
    memset(roster, 0x5a, 0x108);
    for (i = 0; i < 8; ++i) {
        heads[i] = g_head; tails[i] = g_tail; seq[i] = g_sequence;
        roster[i * 32 + 7] = (BYTE)((g_active >> i) & 1);
        for (j = 0; j < 6; ++j) ResetArray(j)[i] = j == 5 ? g_busy : 0xcab0 + i + j * 8;
    }
    for (i = 0; i < 8 * 16; ++i) {
        ring[i * 5] = (DWORD)g_payload; ring[i * 5 + 1] = (DWORD)Complete;
        ring[i * 5 + 2] = 0x87650000 + i; ring[i * 5 + 3] = g_size; ring[i * 5 + 4] = 0;
    }
    *(int *)(roster + 0x100) = g_ack;
    memset(g_side ? g_abSendFragmentAcked : g_image + 0x7e588, 0x5b, 1024);
    memset(g_side ? g_abSendFragmentTries : g_image + 0x7a3a0, 0x6c, 256);
    memset(g_side ? g_abSendFragmentTick : g_image + 0x7e3a0, 0x7d, 256);
    if (g_side) {
        g_pNetworkPacketAvailableList = g_free ? g_pool.data[0] : 0; g_pNetworkPacketPool = g_enabled ? g_pool.data : 0;
        g_bIsNetworkHost = (BYTE)g_serial; g_dwSessionCounter = (BYTE)g_session;
        g_hMessageDialog = g_dialog ? (HWND)0x2468 : 0;
    } else {
        *(DWORD **)(g_image + 0x79918) = g_free ? g_pool.data[0] : 0;
        *(void **)(g_image + 0x7e4a0) = g_enabled ? g_pool.data : 0;
        g_image[0xc5af9] = (BYTE)g_serial; g_image[0x75428] = (BYTE)g_session;
        *(HWND *)(g_image + 0x9bfdc) = g_dialog ? (HWND)0x2468 : 0;
    }
}
static void Run(Snapshot *s)
{
    int i;
    DWORD *ring, *heads;
    DWORD leave = g_side ? (DWORD)DecrementSessionCounter : (DWORD)(g_image + 0x31740);
    Initialize(); memset(s, 0, sizeof(*s));
    switch (g_kind) {
    case 0: s->result = g_side ? CalculatePacketIndex((int)g_size) :
        ((int (__fastcall *)(int))(g_image + 0x1180))((int)g_size); break;
    case 1: s->result = (DWORD)(g_side ? AcquireNetworkPacket() : ((DWORD *(*)(void))(g_image + 0x1bb0))()); break;
    case 2: if (g_side) StartQueuedTransmit(g_client); else ((void (__fastcall *)(int))(g_image + 0x16d0))(g_client); break;
    case 3: s->result = g_side ? QueueNetworkEvent(g_client, g_payload, 0x12345678, g_size, g_flags) :
        ((int (__fastcall *)(int,const void *,DWORD,DWORD,DWORD))(g_image + 0x19c0))(g_client,g_payload,0x12345678,g_size,g_flags); break;
    case 4: s->result = g_side ? ProcessNetworkMessage(g_client, g_payload, 0x12345678, g_size, g_flags) :
        ((int (__fastcall *)(int,const void *,DWORD,DWORD,DWORD))(g_image + 0x1970))(g_client,g_payload,0x12345678,g_size,g_flags); break;
    case 5: s->result = g_side ? SendNetworkMessage(g_client, g_payload, 0x12345678, g_size, g_flags, Complete) :
        ((int (__fastcall *)(int,const void *,DWORD,DWORD,DWORD,void (__fastcall *)(int,const void *)))(g_image + 0x1a90))
            (g_client,g_payload,0x12345678,g_size,g_flags,Complete); break;
    case 6: if (g_side) BroadcastNetworkMessage(g_client, 0x12345678, g_payload, g_size);
        else ((void (__fastcall *)(int,DWORD,const void *,DWORD))(g_image + 0x304e0))(g_client,0x12345678,g_payload,g_size); break;
    case 7: if (g_side) SendSessionDecrement(g_client); else ((void (__fastcall *)(int))(g_image + 0x31020))(g_client); break;
    case 8: if (g_side) DecrementSessionCounter(g_client, 0); else ((void (__fastcall *)(int, const void *))(g_image + 0x31740))(g_client, 0); break;
    case 9: if (g_side) EndMessageDialog(g_client); else ((void (__fastcall *)(int))(g_image + 0x435f0))(g_client); break;
    }
    ring = g_side ? g_adwSendQueueRings : (DWORD *)(g_image + 0x79920);
    heads = g_side ? g_adwSendQueueHead : (DWORD *)(g_image + 0x793c8);
    if (g_drain) for (i = 0; i < 8; ++i) {
        if (heads[i] != (DWORD)g_head && (ring[(i * 16 + g_head) * 5 + 4] & 4)) {
            ((void (__fastcall *)(int))ring[(i * 16 + g_head) * 5 + 1])(i);
        }
    }
    memcpy(s->ring, ring, sizeof(s->ring));
    for (i = 0; i < 128; ++i) if (s->ring[i * 5 + 1] == leave) s->ring[i * 5 + 1] = 0x31740;
    s->freeHead = (DWORD)(g_side ? g_pNetworkPacketAvailableList : *(DWORD **)(g_image + 0x79918));
    memcpy(s->heads, heads, 32); memcpy(s->sequences, g_side ? g_adwSendMsgCount : (DWORD *)(g_image + 0x7e4a8), 32);
    for (i = 0; i < 6; ++i) memcpy(s->resets[i], ResetArray(i), 32);
    memcpy(s->roster, g_side ? g_abSessionRoster : g_image + 0x97300, 0x108);
    memcpy(s->retry, g_side ? g_abSendFragmentAcked : g_image + 0x7e588, 1024);
    memcpy(s->sent, g_side ? g_abSendFragmentTries : g_image + 0x7a3a0, 256);
    memcpy(s->acknowledged, g_side ? g_abSendFragmentTick : g_image + 0x7e3a0, 256);
    memcpy(s->pool, &g_pool, sizeof(g_pool));
    s->session = g_side ? g_dwSessionCounter : g_image[0x75428];
}
static void Check(int kind)
{
    Snapshot s[2];
    g_kind = kind; g_side = 0; Run(s); g_side = 1; Run(s + 1);
    if (memcmp(s, s + 1, sizeof(*s)) || g_count[0] != g_count[1] ||
        memcmp(g_events[0], g_events[1], g_count[0] * sizeof(Event))) {
        fprintf(stderr,"Queue mismatch kind=%d case=%d client=%d size=%lu flags=%lx head=%d tail=%d enabled=%d free=%d busy=%d seq=%lx active=%lx serial=%d ack=%d drain=%d\n",
            kind,g_cases,g_client,g_size,g_flags,g_head,g_tail,g_enabled,g_free,g_busy,g_sequence,g_active,g_serial,g_ack,g_drain);
        Fail("Retail and C queue/session behavior differ");
    }
    ++g_cases;
}
int main(int argc, char **argv)
{
    int i, j, k, mode;
    DWORD sizes[] = {0,1,2,3,4,63,64,127,128,129,134,135,255,1024,0x7fffffff,0x80000000,0xffffffff};
    DWORD flags[] = {0,1,2,3,4,5,0xffffffff};
    DWORD masks[] = {0,1,2,0x80,0x55,0xff};
    int acks[] = {-1,0,1,2,8,0x7fffffff,(int)0x80000000};
    if (argc != 2) Fail("Usage: QUEUEPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Hook(0x42770, ShutdownNetworkSockets); Hook(0x3b350, ResetGlobalNetworkState);
    HookImport("EndDialog", End); *(void **)(g_image + 0xca8d8) = End;
    for (i = 0; i < 17; ++i) { g_size = sizes[i]; Check(0); }
    for (g_free = 0; g_free < 17; ++g_free) Check(1);
    for (g_client = 0; g_client < 8; ++g_client) for (mode = 0; mode < 8; ++mode) {
        g_enabled = mode & 1; g_free = mode & 2 ? 16 : 0; g_busy = mode & 4;
        for (i = 0; i < 17; ++i) for (j = 0; j < 7; ++j) for (k = 0; k < 5; ++k) {
            g_size = sizes[i]; g_flags = flags[j]; g_head = k == 2 || k == 3 ? 15 : k ? 1 : 0;
            g_tail = k == 1 ? 2 : k == 3 ? 14 : 0;
            g_sequence = k == 0 ? 0 : k == 1 ? 0x7fffffff : 0xffffffff;
            Check(2); Check(3); Check(4); Check(5);
        }
    }
    g_size = 1; g_flags = 1; g_sequence = 0; g_busy = 0; g_head = g_tail = 0;
    for (g_serial = 0; g_serial < 2; ++g_serial) for (g_client = 0; g_client < 8; ++g_client) {
        for (mode = 0; mode < 8; ++mode) for (i = 0; i < 6; ++i) for (g_drain = 0; g_drain < 2; ++g_drain) {
            g_enabled = mode & 1; g_free = mode & 2 ? 16 : 0; g_head = mode & 4 ? 15 : 0;
            g_active = masks[i]; g_ack = 8; Check(6); Check(7);
        }
    }
    g_drain = 0;
    for (g_session = 0; g_session < 2; ++g_session) for (g_dialog = 0; g_dialog < 2; ++g_dialog) {
        for (g_client = 0; g_client < 8; ++g_client) for (i = 0; i < 7; ++i) {
            g_ack = acks[i]; Check(8); Check(9);
        }
    }
    printf("Queue/session: %d paired retail/C cases passed (shutdown and EndDialog boundaries controlled)\n",g_cases);
    return 0;
}
