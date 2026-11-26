#include "RETAIL.H"
#include "../src/TAPICALL.H"

DWORD g_dwLineDeviceCount;
int g_nAwaitedLineRequest, g_nLineRequestResult, g_nLineReplyReceived, g_nCallState, g_nCallStateChanged, g_nCallConnected;
HWND g_hNetworkDialog;
HCALL g_hCall;
HLINE g_hLine;
BYTE g_bRaceChallengeInProgress, g_dwSessionCounter;
char g_szDataModemClass[] = "comm/datamodem";
static char g_text[512][32], *g_strings[512];
char **g_pLocaleStrings = g_strings;
static BYTE *g_retail;
static DWORD g_id[1024];
static int g_side, g_kind, g_case, g_scenario, g_count, g_allocs, g_queries;
static int g_events[512];
static struct Result {
    int count, events[512], completion, result, state, changed, connected;
    DWORD devices, call, line;
    BYTE challenge, session;
} g_result[2];
#define ACTIVE(t,s,a) (*(t *)(g_side ? (void *)&(s) : (void *)(g_retail + (a) - 0x400000)))

static void Event(int value)
{
    if (g_count == 512) Fail("TAPI callback trace overflow");
    g_events[g_count++] = value;
}
static int Text(const char *text)
{
    unsigned hash = 0;
    while (*text) hash = hash * 33 + (BYTE)*text++;
    return hash;
}
static void Patch(DWORD address, void *function)
{
    BYTE *p = g_retail + address - 0x400000;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)function - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void Import(const char *name, void *function, int self)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(g_retail + ((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll = (IMAGE_IMPORT_DESCRIPTOR *)(g_retail + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; dll->Name; ++dll) {
        DWORD *names = (DWORD *)(g_retail + (DWORD)dll->OriginalFirstThunk);
        DWORD *slots = (DWORD *)(g_retail + (DWORD)dll->FirstThunk);
        for (; *names; ++names, ++slots) {
            if (!(*names & IMAGE_ORDINAL_FLAG) && !strcmp((char *)(g_retail + *names + 2), name)) {
                *slots = (DWORD)function;
                if (self) HookImport(name, function);
                return;
            }
        }
    }
    Fail("TAPI callback import absent");
}
int TeardownTelephonyLine(void)
{
    Event(1);
    if (g_case & 256) {
        ACTIVE(HCALL, g_hCall, 0x004666e8) = 0;
        ACTIVE(HLINE, g_hLine, 0x004666ec) = 0;
        ACTIVE(int, g_nCallConnected, 0x00467300) = 0;
    }
    return 1;
}
int ShutdownTelephonyLine(void) { Event(2); return 1; }
void SetRaceTermination(void) { Event(3); }
void __fastcall EndMessageDialog(int result) { Event(4); Event(result); }
void __cdecl ShowErrorMessage(const char *caption, const char *format, ...)
{ Event(5); Event(Text(caption)); Event(Text(format)); }
int __fastcall CreateSerialConnection(HANDLE port)
{ Event(6); Event((int)port); return g_scenario != 7 && g_scenario != 8; }
DWORD *__fastcall AllocOrClearLocalBuffer(DWORD *old, DWORD size, const char *context)
{
    Event(7); Event(old != 0); Event(size); Event(Text(context));
    if (++g_allocs > 8 || size > sizeof(g_id)) Fail("Unbounded TAPI allocation retry");
    if (g_scenario == 1 || (g_scenario == 2 && old)) return 0;
    memset(g_id, 0, sizeof(g_id));
    g_id[0] = size;
    return g_id;
}
int __fastcall HandleLineError(LONG result)
{ Event(8); Event(result); return !(result && g_scenario == 3); }
LONG WINAPI lineAnswer(HCALL call, LPCSTR info, DWORD size)
{
    Event(9); Event((int)call); Event((int)info); Event(size);
    return g_scenario == 9 ? LINEERR_OPERATIONFAILED : g_scenario == 10 ? 7 : 0;
}
LONG WINAPI lineGetID(HLINE line, DWORD address, HCALL call, DWORD select, LPVARSTRING id, LPCSTR cls)
{
    Event(10); Event((int)line); Event(address); Event((int)call); Event(select); Event(id->dwTotalSize); Event(Text(cls));
    if (++g_queries > 8) Fail("Unbounded TAPI lineGetID retry");
    id->dwStringOffset = 64;
    *(HANDLE *)((BYTE *)id + 64) = g_scenario == 8 ? 0 : (HANDLE)0x7654;
    id->dwNeededSize = (g_scenario == 2 || g_scenario == 4) && g_queries == 1 ? 0x818 : id->dwTotalSize;
    if (g_scenario == 3 || (g_scenario == 5 && g_queries < 3)) return LINEERR_OPERATIONFAILED;
    return 0;
}
static HLOCAL WINAPI Free(HLOCAL block)
{
    if (block != g_id) Fail("TAPI callback freed an unexpected buffer");
    Event(11);
    return 0;
}
static BOOL WINAPI Close(HANDLE handle) { Event(12); Event((int)handle); return TRUE; }
static BOOL WINAPI Post(HWND window, UINT message, WPARAM w, LPARAM l)
{ Event(13); Event((int)window); Event(message); Event(w); Event(l); return TRUE; }
static DWORD Random(DWORD *seed)
{ *seed = *seed * 1664525 + 1013904223; return *seed; }

static void Run(void)
{
    static const DWORD states[] = {1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x4000, 0x8000, 0, 0xffffffff};
    static const DWORD devices[] = {8, 0x80, 0x100, 0x40000, 0x400000, 0, 1, 0xffffffff};
    static const DWORD modes[] = {1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x400, 0x800, 0x1000, 0, 3, 0xffffffff};
    static const DWORD messages[] = {LINE_CALLSTATE, LINE_CLOSE, LINE_LINEDEVSTATE, LINE_REPLY, LINE_CREATE, 0, 0xffffffff};
    static const DWORD nested[] = {0, 8, 0x13, 1, 0xffffffff};
    DWORD seed = (DWORD)g_case * 0x9e3779b9 + g_kind * 97 + 1;
    DWORD state = states[Random(&seed) % 13], mode = modes[Random(&seed) % 16];
    DWORD privilege = Random(&seed) % 5, instance = 0x12345678, request = Random(&seed) % 5;
    DWORD device = devices[Random(&seed) % 8], param2 = nested[Random(&seed) % 5];
    DWORD param3 = g_case & 1 ? devices[Random(&seed) % 8] : Random(&seed);
    DWORD message = messages[Random(&seed) % 7];
    HCALL call = (HCALL)(g_case & 16 ? 0x100 : 0x200);
    struct Result *result = &g_result[g_side];
    g_scenario = Random(&seed) % 12;
    g_count = g_allocs = g_queries = 0;
    memset(g_events, 0, sizeof(g_events));
    memset(result, 0, sizeof(*result));
    ACTIVE(HCALL, g_hCall, 0x004666e8) = (HCALL)0x100;
    ACTIVE(HLINE, g_hLine, 0x004666ec) = (HLINE)0x300;
    ACTIVE(HWND, g_hNetworkDialog, 0x004666d4) = g_case & 32 ? (HWND)0x400 : 0;
    ACTIVE(DWORD, g_dwLineDeviceCount, 0x004666d0) = g_case & 64 ? 2 : 0xffffffff;
    ACTIVE(int, g_nAwaitedLineRequest, 0x00482128) = 2;
    ACTIVE(int, g_nLineRequestResult, 0x00482304) = -55;
    ACTIVE(int, g_nLineReplyReceived, 0x0048230c) = 0;
    ACTIVE(int, g_nCallState, 0x004666f8) = -1;
    ACTIVE(int, g_nCallStateChanged, 0x00482308) = 0;
    ACTIVE(int, g_nCallConnected, 0x00467300) = g_case & 128 ? 1 : 0;
    ACTIVE(BYTE, g_bRaceChallengeInProgress, 0x004c5d70) = 0;
    ACTIVE(BYTE, g_dwSessionCounter, 0x00475428) = 0;
    switch (g_kind) {
    case 0:
        if (g_side) SetNetworkCompleteFlag(0x5678,0,instance,request,mode,param3);
        else ((void (__fastcall *)(DWORD,DWORD,DWORD,DWORD,DWORD,DWORD))(g_retail+0x11280))(0x5678,0,instance,request,mode,param3);
        break;
    case 1:
        if (g_side) CloseNetworkConnection(0x5678,0,instance,device,param2,param3);
        else ((void (__fastcall *)(DWORD,DWORD,DWORD,DWORD,DWORD,DWORD))(g_retail+0x112b0))(0x5678,0,instance,device,param2,param3);
        break;
    case 2:
        if (g_side) ProcessNetworkCallback(0x5678,0,instance,device,param2,param3);
        else ((void (__fastcall *)(DWORD,DWORD,DWORD,DWORD,DWORD,DWORD))(g_retail+0x112d0))(0x5678,0,instance,device,param2,param3);
        break;
    case 3:
        if (g_side) UpdateNetworkProgress(0x5678,0,instance,param3,param2,mode);
        else ((void (__fastcall *)(DWORD,DWORD,DWORD,DWORD,DWORD,DWORD))(g_retail+0x11380))(0x5678,0,instance,param3,param2,mode);
        break;
    case 4:
        if (g_side) HandleNetworkEvent(call,0,instance,state,mode,privilege);
        else ((void (__fastcall *)(HCALL,DWORD,DWORD,DWORD,DWORD,DWORD))(g_retail+0x113c0))(call,0,instance,state,mode,privilege);
        break;
    case 5:
        if (message==LINE_LINEDEVSTATE) { state=device; mode=param2; privilege=param3; }
        if (g_side) TapiLineCallback((DWORD)call,message,instance,state,mode,privilege);
        else ((LINECALLBACK)(g_retail+0x11150))((DWORD)call,message,instance,state,mode,privilege);
        break;
    }
    result->count = g_count;
    memcpy(result->events, g_events, sizeof(g_events));
    result->completion = ACTIVE(int,g_nLineReplyReceived,0x0048230c);
    result->result = ACTIVE(int,g_nLineRequestResult,0x00482304);
    result->state = ACTIVE(int,g_nCallState,0x004666f8);
    result->changed = ACTIVE(int,g_nCallStateChanged,0x00482308);
    result->connected = ACTIVE(int,g_nCallConnected,0x00467300);
    result->devices = ACTIVE(DWORD,g_dwLineDeviceCount,0x004666d0);
    result->call = (DWORD)ACTIVE(HCALL,g_hCall,0x004666e8);
    result->line = (DWORD)ACTIVE(HLINE,g_hLine,0x004666ec);
    result->challenge = ACTIVE(BYTE,g_bRaceChallengeInProgress,0x004c5d70);
    result->session = ACTIVE(BYTE,g_dwSessionCounter,0x00475428);
}
int main(int argc, char **argv)
{
    int i;
    if (argc != 2) Fail("Usage: TAPICALLPROBE retail.exe");
    g_retail = MapRetail(argv[1]);
    for (i=0;i<512;++i) { sprintf(g_text[i],"locale-%d",i); g_strings[i]=g_text[i]; }
    *(char ***)(g_retail+0x75378)=g_strings;
    Patch(0x004102b0,TeardownTelephonyLine); Patch(0x00410230,ShutdownTelephonyLine);
    Patch(0x00430e50,SetRaceTermination); Patch(0x004435f0,EndMessageDialog);
    Patch(0x00443120,ShowErrorMessage); Patch(0x004339e0,CreateSerialConnection);
    Patch(0x00411670,AllocOrClearLocalBuffer); Patch(0x00411920,HandleLineError);
    Import("lineAnswer",lineAnswer,0); Import("lineGetID",lineGetID,0);
    Import("LocalFree",Free,1); Import("CloseHandle",Close,1); Import("PostMessageA",Post,1);
    for (g_kind=0;g_kind<6;++g_kind) for (g_case=0;g_case<16384;++g_case) {
        for (g_side=0;g_side<2;++g_side) Run();
        if (memcmp(&g_result[0],&g_result[1],sizeof(g_result[0]))) {
            fprintf(stderr,"TAPI callback mismatch kind=%d case=%d scenario=%d counts=%d/%d\n",g_kind,g_case,g_scenario,g_result[0].count,g_result[1].count);
            for (i=0;i<g_result[0].count || i<g_result[1].count;++i)
                if(g_result[0].events[i]!=g_result[1].events[i]) fprintf(stderr," event %d: %x/%x\n",i,g_result[0].events[i],g_result[1].events[i]);
            return 1;
        }
    }
    puts("PASS: 98304 paired TAPI callback cases; dispatch, reinit, privileges, COM handoff, retries and disconnect reasons");
    return 0;
}
