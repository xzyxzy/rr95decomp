#include "RETAIL.H"
#include <stdarg.h>

DWORD __fastcall GetNetworkPlayerData(int);
int __fastcall ReceiveNetworkPacket(int, DWORD, void *, int);
void CALLBACK ProcessNetworkPlayers(UINT, UINT, DWORD, DWORD, DWORD);
void SetRaceTermination(void);
extern DWORD g_dwModemTickCounter, g_dwModemMode;
extern BYTE g_bPeerConnected, g_bNetworkRaceEntered, g_bRaceOver;
DWORD g_adwRxIdleTicks[8];
BYTE g_abSessionRoster[0x108];
extern DWORD g_adwRecvAssemblyPhase[8], g_adwRecvMsgTags[8], g_adwRecvEpochPending[8], g_adwRecvSeqEpoch[8];
extern DWORD g_adwRecvLastFragment[8], g_adwRecvWindowBase[8];
extern BYTE g_abRecvFragmentDone[8 * 128];
extern int g_anRecvMsgSize[8];
extern void *g_apRecvBuffer[8];
BYTE g_dwSessionCounter, g_bIsNetworkHost, g_bHasJoinedNetwork;
int g_nNetworkTransport;
char **g_pLocaleStrings;
extern HWND g_dwMainWindow; // GAMEFREE.C; seed the same mock handle in main.
DWORD g_dwNetworkIdleTimeoutTicks;

enum { SERIAL = 1, TRANSMIT, DISPATCH, NAME, CHAT, DECREMENT, RACERS, COLOR, ACTIVATE, RACE, CLOSE, POST };

typedef struct Event { DWORD kind, a, b; } Event;
typedef struct Snapshot {
    DWORD result, counter, receiveHash;
    BYTE notified, raceOver, dest[256];
} Snapshot;
static BYTE *g_image;
static int g_side, g_count[2], g_cases, g_client, g_kind;
static Event g_events[2][128];
static DWORD g_state, g_tag, g_counter, g_timeLimit, g_timedOut, g_active;
static int g_length, g_capacity, g_serial, g_ipx, g_transport, g_session, g_notified, g_transition, g_race;
static int g_packets, g_pending[8], g_names;
static DWORD g_payload[8][64];
static char *g_strings[0x200];
static char g_namesText[8][16];
static const DWORD g_arrays[6] = {0x7e568, 0x7e4e8, 0x7e548, 0x7e4c8, 0x7a320, 0x7e508};

static DWORD Hash(const void *p, DWORD n)
{
    const BYTE *b = (const BYTE *)p;
    DWORD h = 2166136261UL;
    while (n--) { h ^= *b++; h *= 16777619UL; }
    return h;
}
static void Trace(DWORD kind, DWORD a, DWORD b)
{
    Event *e;
    if (g_count[g_side] == 128) Fail("Network callback exceeded trace limit");
    e = &g_events[g_side][g_count[g_side]++]; e->kind = kind; e->a = a; e->b = b;
}
void ProcessSerialNetwork(void) { Trace(SERIAL, 0, 0); }
void ProcessNetworkTransmit(void) { Trace(TRANSMIT, 0, 0); }
void __fastcall SendSessionDecrement(int client) { Trace(DECREMENT, client, 0); }
void __fastcall ReleaseClientRacerAssignments(int client) { Trace(RACERS, client, 0); }
void __fastcall DeactivateNetworkRacer(int client) { Trace(COLOR, client, 0); }
void __fastcall RemoveDepartedClient(int client) { Trace(ACTIVATE, client, 0); }
char IsRaceActive(void) { Trace(RACE, g_race, 0); return (char)g_race; }
void __fastcall CloseDialogSession(int reset) { Trace(CLOSE, reset, 0); }
char *__fastcall FormatNumberedPlayerName(BYTE client)
{
    if (client > 7) Fail("Invalid name index");
    Trace(NAME, client, 0); return g_namesText[client];
}
void __cdecl AppendChatLog(const char *format, ...)
{
    char text[80];
    va_list args;
    va_start(args, format); vsprintf(text, format, args); va_end(args);
    Trace(CHAT, Hash(text, strlen(text)), 0);
}
static BOOL WINAPI Post(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (window != g_dwMainWindow || message != WM_QUIT || wParam != 8 || lParam != 8) Fail("Wrong race-termination message");
    Trace(POST, message, wParam); return 1;
}
void __fastcall DispatchNetworkMessage(DWORD tag, DWORD *message)
{
    int client = tag - 0x100;
    if (client < 0 || client > 7 || !g_pending[client]) Fail("Unexpected queued message");
    Trace(DISPATCH, tag, Hash(message, 128));
    if (--g_pending[client]) {
        if (g_side) g_adwRecvAssemblyPhase[client] = 2;
        else ((DWORD *)(g_image + 0x7e568))[client] = 2;
        g_payload[client][0] += 13;
    }
}
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static DWORD *Array(int i)
{
    if (!g_side) return (DWORD *)(g_image + g_arrays[i]);
    switch (i) {
    case 0: return g_adwRecvAssemblyPhase;
    case 1: return g_adwRecvMsgTags;
    case 2: return g_adwRecvEpochPending;
    case 3: return g_adwRecvSeqEpoch;
    case 4: return g_adwRecvLastFragment;
    default: return g_adwRecvWindowBase;
    }
}
static void Initialize(void)
{
    int i, j;
    BYTE *roster = g_side ? g_abSessionRoster : g_image + 0x97300;
    BYTE *receive = g_side ? g_abRecvFragmentDone : g_image + 0x79408;
    int *lengths = g_side ? g_anRecvMsgSize : (int *)(g_image + 0x7a4c0);
    void **buffers = g_side ? g_apRecvBuffer : (void **)(g_image + 0x7a4e0);
    DWORD *timeout = g_side ? g_adwRxIdleTicks : (DWORD *)(g_image + 0x97860);
    g_count[g_side] = 0;
    memset(roster, 0, 0x108); memset(receive, 0xbc, 8 * 128);
    for (i = 0; i < 8; ++i) {
        g_pending[i] = g_packets;
        for (j = 0; j < 6; ++j) Array(j)[i] = 0x1000 + j * 8 + i;
        Array(0)[i] = g_kind == 2 ? (g_packets ? 2 : 0) : g_state;
        Array(1)[i] = 0x100 + i;
        for (j = 0; j < 64; ++j) g_payload[i][j] = 0x10000 * i + j;
        lengths[i] = g_kind == 2 ? 128 : g_length;
        buffers[i] = g_payload[i]; timeout[i] = g_timedOut & (1 << i) ? 31 : 30;
        roster[i * 32 + 7] = (BYTE)((g_active >> i) & 1);
        if (g_names & (1 << i)) strcpy((char *)roster + i * 32 + 12, g_namesText[i]);
    }
    if (g_side) {
        g_dwModemTickCounter = g_counter; g_bPeerConnected = (BYTE)g_notified; g_bNetworkRaceEntered = (BYTE)g_transition;
        g_bRaceOver = 0; g_dwSessionCounter = (BYTE)g_session; g_bIsNetworkHost = (BYTE)g_serial;
        g_bHasJoinedNetwork = (BYTE)g_ipx; g_nNetworkTransport = g_transport;
        g_dwNetworkIdleTimeoutTicks = g_timeLimit; g_dwModemMode = 1; g_pLocaleStrings = g_strings;
    } else {
        *(DWORD *)(g_image + 0x6cf04) = g_counter; g_image[0x972e0] = (BYTE)g_notified;
        g_image[0x97630] = (BYTE)g_transition; g_image[0x753b4] = 0;
        g_image[0x75428] = (BYTE)g_session; g_image[0xc5af9] = (BYTE)g_serial; g_image[0xc5b00] = (BYTE)g_ipx;
        *(int *)(g_image + 0x6c4cc) = g_transport; *(DWORD *)(g_image + 0x977c8) = g_timeLimit;
        *(DWORD *)(g_image + 0x666c8) = 1; *(char ***)(g_image + 0x75378) = g_strings;
        *(HWND *)(g_image + 0x753dc) = g_dwMainWindow;
    }
}
static void Run(Snapshot *s)
{
    int i;
    Initialize(); memset(s, 0, sizeof(*s)); memset(s->dest, 0xcd, sizeof(s->dest));
    switch (g_kind) {
    case 0:
        s->result = g_side ? GetNetworkPlayerData(g_client) :
            ((DWORD (__fastcall *)(int))(g_image + 0x1b00))(g_client);
        break;
    case 1:
        s->result = g_side ? ReceiveNetworkPacket(g_client, g_tag, s->dest, g_capacity) :
            ((int (__fastcall *)(int, DWORD, void *, int))(g_image + 0x1b20))(g_client, g_tag, s->dest, g_capacity);
        break;
    case 2:
        if (g_side) ProcessNetworkPlayers(1, 2, 3, 4, 5);
        else ((void (CALLBACK *)(UINT, UINT, DWORD, DWORD, DWORD))(g_image + 0x30e90))(1, 2, 3, 4, 5);
        break;
    case 3:
        if (g_side) SetRaceTermination();
        else ((void (*)(void))(g_image + 0x30e50))();
        break;
    }
    s->counter = g_side ? g_dwModemTickCounter : *(DWORD *)(g_image + 0x6cf04);
    s->notified = g_side ? g_bPeerConnected : g_image[0x972e0];
    s->raceOver = g_side ? g_bRaceOver : g_image[0x753b4];
    s->receiveHash = Hash(g_side ? g_abRecvFragmentDone : g_image + 0x79408, 8 * 128);
    for (i = 0; i < 6; ++i) s->receiveHash = s->receiveHash * 33 + Hash(Array(i), 32);
}
static void Check(int kind)
{
    Snapshot s[2];
    g_kind = kind;
    g_side = 0; Run(s); g_side = 1; Run(s + 1);
    if (memcmp(s, s + 1, sizeof(*s)) || g_count[0] != g_count[1] ||
        memcmp(g_events[0], g_events[1], g_count[0] * sizeof(Event))) {
        fprintf(stderr, "Network mismatch kind=%d client=%d state=%lu cases=%d serial=%d ipx=%d transport=%d counter=%lu events=%d/%d\n",
                kind, g_client, g_state, g_cases, g_serial, g_ipx, g_transport, g_counter, g_count[0], g_count[1]);
        Fail("Retail and C network behavior differ");
    }
    ++g_cases;
}
int main(int argc, char **argv)
{
    int i, j, tag, mode, mask;
    int sizes[] = {0,1,3,4,31,128,129};
    int capacities[] = {0,1,2,4,127,128,129,256};
    DWORD counters[] = {0xffffffff,0,1,2,0xfffffffe};
    DWORD masks[] = {0,2,0x80,0x55,0xff};
    if (argc != 2) Fail("Usage: NETPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    g_dwMainWindow = (HWND)0x5678;
    if (*(DWORD *)(g_image + 0x6cf04) != g_dwModemTickCounter) Fail("Timer divider seed differs from image");
    for (i = 0; i < 8; ++i) sprintf(g_namesText[i], "Rider%d", i);
    g_strings[0x1a2] = "Disconnected"; g_strings[0x1a4] = "Lost %s";
    Hook(0x3b390, ProcessSerialNetwork); Hook(0x3b6f0, ProcessNetworkTransmit);
    Hook(0x31120, DispatchNetworkMessage); Hook(0x31020, SendSessionDecrement);
    Hook(0x32370, ReleaseClientRacerAssignments); Hook(0x32440, DeactivateNetworkRacer); Hook(0x310e0, RemoveDepartedClient);
    Hook(0x1c030, FormatNumberedPlayerName); Hook(0x2f920, AppendChatLog);
    Hook(0x23240, IsRaceActive); Hook(0x31600, CloseDialogSession);
    HookImport("PostMessageA", Post); *(void **)(g_image + 0xca884) = Post;
    for (g_client = 0; g_client < 8; ++g_client) {
        for (g_state = 0; g_state < 4; ++g_state) {
            Check(0);
            for (tag = 0; tag < 3; ++tag) {
                g_tag = tag == 0 ? 0 : tag == 1 ? 0x100 + g_client : 0x999;
                for (i = 0; i < 7; ++i) for (j = 0; j < 8; ++j) {
                    g_length = sizes[i]; g_capacity = capacities[j]; Check(1);
                }
            }
        }
    }
    for (g_transition = 0; g_transition < 2; ++g_transition) for (g_race = 0; g_race < 2; ++g_race) Check(3);
    g_transition = 0; g_race = 1; g_timeLimit = 30;
    for (g_session = 0; g_session < 2; ++g_session) {
        for (mode = 0; mode < 6; ++mode) {
            g_serial = mode == 1 || mode == 3 || mode == 5;
            g_ipx = mode == 2 || mode == 3;
            g_transport = mode >= 4 ? 0x184 : 0x186;
            for (i = 0; i < 5; ++i) {
                g_counter = counters[i];
                for (mask = 0; mask < 5; ++mask) {
                    g_active = masks[mask]; g_names = masks[(mask + 1) % 5];
                    for (j = 0; j < 5; ++j) {
                        g_timedOut = masks[j];
                        for (g_notified = 0; g_notified < 2; ++g_notified) {
                            for (g_packets = 0; g_packets < 4; ++g_packets) Check(2);
                        }
                    }
                }
            }
        }
    }
    printf("Network: %d paired retail/C cases passed\n", g_cases);
    return 0;
}
