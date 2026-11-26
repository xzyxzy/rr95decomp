#include "RETAIL.H"
#include "../src/LOBBY.H"
#include <stdarg.h>

typedef void (__fastcall *SelectionCallback)(int);
typedef DWORD (__fastcall *LobbyCallback)(DWORD *);
ChatRegistryState g_QuickChatRegistryState;
void (__fastcall *g_pfnLobbyPopupApplySelection)(int);
DWORD g_dwNetPublishBits;
BYTE g_bRaceChallengeInProgress, g_bIsNetworkHost, g_bHasJoinedNetwork, g_dwSessionCounter;
BYTE g_abLocalPlayer[32];
int g_nNetworkTransport, g_nNetworkBikerMode, g_nNetworkTrafficEnabled;
HWND g_dwMainWindow;
RosterPacket g_SelectedHostEntry;
extern MenuControl g_manoControls[6];
static char *g_strings[512], g_peer[] = "serial peer";
char **g_pLocaleStrings = g_strings;
static BYTE *g_retail;
static int g_side, g_kind, g_case, g_count, g_events[256], g_addresses;
static struct Result {
    int events[256], count, result, transport, mode, bikes;
    DWORD selector, callback, state;
    BYTE challenge, host, join, counter, flags[32], profiles[8][60];
    int labels[8];
} g_results[2];
#define ACTIVE(t,s,a) (*(t *)(g_side ? (void *)&(s) : (void *)(g_retail+(a)-0x00400000)))

static void Event(int value)
{
    if (g_count == 256) Fail("lobby trace overflow");
    g_events[g_count++] = value;
}
static void Patch(DWORD address, void *function)
{
    BYTE *p = g_retail + address - 0x00400000;
    p[0] = 0xe9; *(DWORD *)(p+1) = (DWORD)function - (DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void Import(const char *name, void *function)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(g_retail + ((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll = (IMAGE_IMPORT_DESCRIPTOR *)(g_retail + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; dll->Name; ++dll) {
        DWORD *names = (DWORD *)(g_retail + (DWORD)dll->OriginalFirstThunk), *slots = (DWORD *)(g_retail + (DWORD)dll->FirstThunk);
        for (; *names; ++names, ++slots) if (!(*names & IMAGE_ORDINAL_FLAG) && !strcmp((char *)(g_retail + *names + 2), name)) {
            *slots = (DWORD)function; HookImport(name, function); return;
        }
    }
    Fail("lobby import absent");
}
void __fastcall SelectPlayerLevel(int level) { Event(1); Event(level); }
int __fastcall ExecuteDialogCallback(MenuControl *control) { Fail("unexpected dispatcher call"); return 0; }
void __fastcall StagePendingScreen(int selector, int screen) { Event(2); Event(selector); Event(screen); }
void __fastcall InitializeRiderDataSlot(int slot) { Event(3); Event(slot); }
int __fastcall InitializeDialogState(MenuControl *control) { Event(4); Event((int)control); return 77; }
void __fastcall CloseDialogSession(int reset) { Event(5); Event(reset); }
void PushDialogCursor(void) { Event(6); }
void PopDialogCursor(void) { Event(7); }
char InitializeNetworkLayer(void) { Event(8); return (char)((g_case / 8) % 3); }
int ShowNetworkSetupDialog(void) { Event(9); return (g_case / 8) % 3; }
DWORD InitiateNetworkConnection(void)
{
    static DWORD results[] = {0, 1, 2, 0x100};
    Event(10); return results[(g_case / 8) % 4];
}
int __fastcall ResetAllNetworkClients(const DWORD *id, int server)
{
    if (memcmp(id, "IDLE", 4)) Fail("lobby connection id differs");
    Event(11); Event(server); return -1;
}
void __fastcall DecrementSessionCounter(int client, const void *packet) { Event(12); Event(client); Event((int)packet); }
void __fastcall CloseNetworkSocket(int client) { Event(13); Event(client); }
void __fastcall ResetClientConnection(int client) { Event(14); Event(client); }
char __fastcall InitializeNetworkClient(int client, const union PeerAddress *address)
{
    if ((const BYTE *)address != (g_side ? (BYTE *)&g_SelectedHostEntry : g_retail + 0xc5ac0)) Fail("join peer address differs");
    Event(15); Event(client); return 0;
}
void __fastcall GetLocalAddress(void *address, char refresh)
{
    BYTE *bytes = (BYTE *)address;
    int i;
    Event(16); Event(refresh);
    for (i = 0; i < 16; ++i) bytes[i] = (BYTE)(g_case + i);
    if (refresh) {
        WORD *ports = g_side ? g_SelectedHostEntry.awPorts : (WORD *)(g_retail + 0xc5ad5);
        *(WORD *)(bytes + 2) = g_addresses < g_case % 4 ? ports[(g_case + g_addresses) % 8] : 40000;
        if (++g_addresses > 4) Fail("join port search failed to terminate");
    }
}
void __fastcall EncodeHexString(char *out, const BYTE *bytes, int count)
{
    static const char hex[] = "0123456789ABCDEF";
    int i;
    Event(17); Event(count);
    for (i = 0; i < count; ++i) { Event(bytes[i]); out[i*2] = hex[bytes[i] >> 4]; out[i*2+1] = hex[bytes[i] & 15]; }
    out[count*2] = 0;
}
static void JoinPacket(const void *data, DWORD size, int serial)
{
    const BYTE *bytes = (const BYTE *)data;
    int i;
    if (size != 0x13 || bytes[16]) Fail("join packet initialization differs");
    if (!serial) for (i = 0; i < 16; ++i) Event(bytes[i]);
    // The original leaves bytes 17..18, and the TAPI address prefix, uninitialized.
}
void __fastcall RouteNetworkMessage(int client, DWORD tag, const void *data, DWORD size)
{
    Event(18); Event(client); Event(tag); JoinPacket(data, size, 1);
}
char __fastcall SendNetworkDatagram(void *peer, int tag, const char *data, int size)
{
    if (peer != (g_side ? (void *)&g_SelectedHostEntry : (void *)(g_retail + 0xc5ac0))) Fail("join datagram peer differs");
    Event(19); Event(tag); Event(ACTIVE(BYTE, g_dwSessionCounter, 0x00475428));
    JoinPacket(data, size, 0); return 0;
}
char *GetSelectedPhonebookName(void) { Event(20); return g_peer; }
int __cdecl ShowMessageDialog(BYTE cancelable, const char *format, ...)
{
    int id = atoi(format);
    va_list args;
    Event(21); Event(cancelable); Event(id);
    if (id != 0x136) {
        const char *peer;
        va_start(args, format); peer = va_arg(args, const char *); va_end(args);
        if (id == 0x137 || ACTIVE(int, g_nNetworkTransport, 0x0046c4cc) == NETWORK_TRANSPORT_TAPI) {
            if (peer != g_peer) Fail("serial peer label differs");
        } else if (peer != (g_side ? g_SelectedHostEntry.szName : (char *)(g_retail + 0xc5ae5))) Fail("socket peer label differs");
    }
    return g_case % 8 - 1;
}
void __cdecl ShowErrorMessage(const char *caption, const char *format, ...)
{
    int id = atoi(format), i;
    va_list args;
    Event(22); Event(caption ? atoi(caption) : -1); Event(id);
    if (id == 0x1a6) {
        va_start(args, format);
        for (i = 0; i < 2; ++i) {
            const char *text = va_arg(args, const char *);
            while (*text) Event(*text++);
        }
        va_end(args);
    }
}
BOOL CALLBACK RosterDialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    Fail("native roster dialog was not intercepted"); return 0;
}
static int WINAPI Dialog(HINSTANCE instance, LPCSTR resource, HWND owner, DLGPROC callback, LPARAM transport)
{
    if (instance || resource != MAKEINTRESOURCE(ROSTER_DIALOG) || owner != g_dwMainWindow ||
        callback != (g_side ? (DLGPROC)RosterDialogProc : (DLGPROC)(g_retail + 0x16820))) Fail("roster dialog arguments differ");
    Event(23); Event(transport); return g_case % 8 - 1;
}
static HCURSOR WINAPI Cursor(HINSTANCE instance, LPCSTR resource)
{
    if (instance || resource != IDC_WAIT) Fail("join wait cursor differs");
    Event(24); return (HCURSOR)0x7788;
}
static HCURSOR WINAPI Set(HCURSOR cursor) { Event(25); Event((int)cursor); return 0; }
static struct Binding { DWORD address; void *function; } g_bindings[] = {
    {0x0042fc40,LobbyOpenHostLevelPopup},{0x0042fc70,LobbyOpenHostCarsPopup},{0x0042fca0,LobbyOpenHostTransportPopup},
    {0x0042fce0,SelectHostTransport},{0x0042fd10,LobbyEnterCharacterScreen},{0x0042fd30,StartHostSession},
    {0x0042fdb0,HandleDialogFlow},{0x0042fea0,LobbyOpenHostAiBikersPopup},{0x0042fed0,SelectHostAiBikers},
    {0x0042fee0,SelectHostCars},{0x0042fef0,LobbyOpenJoinTransportPopup},{0x0042ff30,OpenDialogWindow},
    {0x00430080,ShowRosterDialog},{0x00430350,LobbyEnterChatMessages},{0x004453f0,SelectPlayerLevel},
    {0x0042fc00,ExecuteDialogCallback},{0x00431600,CloseDialogSession}
};
static DWORD Normalize(void *function)
{
    int i;
    if (!function) return 0;
    for (i = 0; i < sizeof(g_bindings)/sizeof(g_bindings[0]); ++i)
        if (function == g_bindings[i].function || function == g_retail + g_bindings[i].address - 0x00400000) return g_bindings[i].address;
    Fail("unbound lobby callback"); return 0;
}
static struct Table { DWORD address; MenuControl *controls; int count; } g_tables[] = {
    {0x0046c4d8,g_popupHostAiBikers,3},{0x0046c580,g_popupHostTransport,4},{0x0046c660,g_popupHostCars,3},
    {0x0046c708,g_popupHostLevel,6},{0x0046c858,g_popupJoinTransport,4},{0x0046c938,g_manoControls,6}
};
void __fastcall ArrangeDialogControls(int count, MenuControl *controls, int selected)
{
    int i;
    for (i = 0; i < 6; ++i) if (controls == (g_side ? g_tables[i].controls : (MenuControl *)(g_retail + g_tables[i].address - 0x00400000))) break;
    if (i == 6 || count != g_tables[i].count) Fail("lobby popup table differs");
    Event(26); Event(i); Event(count); Event(selected);
    Event(Normalize((void *)ACTIVE(SelectionCallback, g_pfnLobbyPopupApplySelection, 0x0049762c)));
    Event(Normalize((void *)ACTIVE(LobbyCallback, g_QuickChatRegistryState.pfnCallback, 0x004975e8)));
}
static void Reset(void)
{
    int i, j;
    g_count = g_addresses = 0; memset(g_events, 0, sizeof(g_events));
    g_nNetworkTransport = NETWORK_TRANSPORT_TAPI + g_case % 3; g_nNetworkBikerMode = g_case % 3; g_nNetworkTrafficEnabled = g_case % 4;
    g_dwNetPublishBits = 0x55667788; g_bRaceChallengeInProgress = (BYTE)(g_case % 3);
    g_bIsNetworkHost = (BYTE)((g_case / 4) % 3); g_bHasJoinedNetwork = (BYTE)((g_case / 16) % 3); g_dwSessionCounter = 99;
    for (i = 0; i < 32; ++i) g_abLocalPlayer[i] = (BYTE)(g_case + i);
    for (i = 0; i < 8; ++i) {
        for (j = 0; j < 59; ++j) g_QuickChatRegistryState.abChatMessages[i][j] = (BYTE)('a' + (i+j)%26);
        g_QuickChatRegistryState.abChatMessages[i][59] = 0;
        g_SelectedHostEntry.awPorts[i] = (WORD)(10000+i);
        g_strings[0xa0+i] = 0;
    }
    g_pfnLobbyPopupApplySelection = SelectPlayerLevel; g_QuickChatRegistryState.pfnCallback = LobbyEnterCharacterScreen;
    g_dwMainWindow = (HWND)0x1234;
    memcpy(g_retail+0x97408, &g_QuickChatRegistryState, sizeof(g_QuickChatRegistryState));
    memcpy(g_retail+0xb8a10, g_abLocalPlayer, 32); memcpy(g_retail+0xc5ac0, &g_SelectedHostEntry, sizeof(g_SelectedHostEntry));
    *(DWORD *)(g_retail+0x6c4cc)=g_nNetworkTransport; *(DWORD *)(g_retail+0xb88f8)=g_nNetworkBikerMode; *(DWORD *)(g_retail+0xb8484)=g_nNetworkTrafficEnabled;
    *(DWORD *)(g_retail+0xc5afc)=g_dwNetPublishBits; g_retail[0xc5af9]=g_bIsNetworkHost; g_retail[0xc5b00]=g_bHasJoinedNetwork;
    g_retail[0x75428]=g_dwSessionCounter; g_retail[0xc5d70]=g_bRaceChallengeInProgress;
    *(void **)(g_retail+0x9762c)=g_retail+0x453f0; *(void **)(g_retail+0x975e8)=g_retail+0x2fd10;
    *(void **)(g_retail+0x75378)=g_strings; *(HWND *)(g_retail+0x753dc)=g_dwMainWindow;
}
static void Capture(int result)
{
    struct Result *out = g_results + g_side;
    int i;
    BYTE *profiles = g_side ? (BYTE *)g_QuickChatRegistryState.abChatMessages : g_retail+0x97408;
    memset(out, 0, sizeof(*out)); memcpy(out->events, g_events, sizeof(g_events)); out->count=g_count; out->result=result;
    out->transport=ACTIVE(int,g_nNetworkTransport,0x0046c4cc); out->mode=ACTIVE(int,g_nNetworkBikerMode,0x004b88f8); out->bikes=ACTIVE(int,g_nNetworkTrafficEnabled,0x004b8484);
    out->state=ACTIVE(DWORD,g_dwNetPublishBits,0x004c5afc); out->challenge=ACTIVE(BYTE,g_bRaceChallengeInProgress,0x004c5d70);
    out->host=ACTIVE(BYTE,g_bIsNetworkHost,0x004c5af9); out->join=ACTIVE(BYTE,g_bHasJoinedNetwork,0x004c5b00); out->counter=ACTIVE(BYTE,g_dwSessionCounter,0x00475428);
    out->selector=Normalize((void *)ACTIVE(SelectionCallback,g_pfnLobbyPopupApplySelection,0x0049762c));
    out->callback=Normalize((void *)ACTIVE(LobbyCallback,g_QuickChatRegistryState.pfnCallback,0x004975e8));
    memcpy(out->flags,g_side?g_abLocalPlayer:g_retail+0xb8a10,32); memcpy(out->profiles,profiles,480);
    for(i=0;i<8;++i)out->labels[i]=g_strings[0xa0+i]?(BYTE *)g_strings[0xa0+i]-profiles:-1;
}
static int Invoke(void)
{
    void *fn = g_side ? g_bindings[g_kind].function : g_retail+g_bindings[g_kind].address-0x00400000;
    if(g_kind==3 || g_kind==8 || g_kind==9 || g_kind==11){((void (__fastcall *)(int))fn)(g_case%5-1);return 0;}
    if(g_kind==5)return ((char (__cdecl *)(void))fn)();
    if(g_kind==6 || g_kind==12)return ((DWORD (__fastcall *)(int))fn)(NETWORK_TRANSPORT_TAPI+g_case%3);
    return ((DWORD (__fastcall *)(DWORD *))fn)(0);
}
int main(int argc, char **argv)
{
    static char formats[512][12];
    int i,j,tests=0;
    if(argc!=2)Fail("usage: LOBBYPROBE retail"); g_retail=MapRetail(argv[1]);
    for(i=0;i<512;++i){sprintf(formats[i],"%d",i);g_strings[i]=formats[i];}
    for(i=0;i<6;++i)for(j=0;j<g_tables[i].count;++j){
        MenuControl expected=((MenuControl *)(g_retail+g_tables[i].address-0x00400000))[j],actual=g_tables[i].controls[j];
        expected.pCallback=(void *)Normalize(expected.pCallback);actual.pCallback=(void *)Normalize(actual.pCallback);
        if(memcmp(&expected,&actual,sizeof(actual)))Fail("lobby image control differs");
    }
    Patch(0x0041f6b0,StagePendingScreen);Patch(0x0042fd70,InitializeRiderDataSlot);Patch(0x00430140,InitializeDialogState);Patch(0x00431600,CloseDialogSession);
    Patch(0x0043b2b0,ResetAllNetworkClients);Patch(0x00431740,DecrementSessionCounter);Patch(0x00441e70,CloseNetworkSocket);Patch(0x0043b280,ResetClientConnection);
    Patch(0x00442070,InitializeNetworkClient);Patch(0x004421e0,GetLocalAddress);Patch(0x00430530,RouteNetworkMessage);Patch(0x00441b40,SendNetworkDatagram);
    Patch(0x00411c50,GetSelectedPhonebookName);Patch(0x00443410,ShowMessageDialog);Patch(0x00443120,ShowErrorMessage);Patch(0x004224b0,ArrangeDialogControls);
    Patch(0x00410420,InitiateNetworkConnection);Patch(0x00410a40,ShowNetworkSetupDialog);
    Import("DialogBoxParamA",Dialog);Import("LoadCursorA",Cursor);Import("SetCursor",Set);
    Patch(0x0041f490,PushDialogCursor);Patch(0x0041f4c0,PopDialogCursor);Patch(0x004426c0,InitializeNetworkLayer);Patch(0x00441ad0,EncodeHexString);
    for(g_kind=0;g_kind<14;++g_kind)for(g_case=0;g_case<4096;++g_case){
        for(g_side=0;g_side<2;++g_side){Reset();Capture(Invoke());}
        if(memcmp(g_results,g_results+1,sizeof(g_results[0]))){
            fprintf(stderr,"kind=%d case=%d count=%d/%d result=%d/%d\n",g_kind,g_case,g_results[0].count,g_results[1].count,g_results[0].result,g_results[1].result);
            for(i=0;i<g_results[0].count||i<g_results[1].count;++i)fprintf(stderr,"%d: %d / %d\n",i,g_results[0].events[i],g_results[1].events[i]);
            Fail("lobby paired state differs");
        }
        ++tests;
    }
    printf("PASS: %d paired lobby cases and 26 image controls; socket, TAPI, dialog and cursor effects intercepted\n",tests);
    return 0;
}
