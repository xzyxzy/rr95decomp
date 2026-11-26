#include "RETAIL.H"
#include "../src/RESTROOM.H"

DWORD g_dwGameMode;
BYTE g_bUnsavedChanges, g_abLocalPlayer[32], g_bHasJoinedNetwork, g_bIsNetworkHost;
int g_nDialogExtent;
MenuControl g_jukeboxControls[9];

static BYTE *g_retail;
static int g_side, g_case, g_kind, g_count, g_focus;
static int g_events[64];
static MenuControl g_control;
static char g_name[20];
static struct Result {
    int events[64], count, result, dirty, width, videos, apply;
} g_results[2];

static void Event(int n) { if (g_count == 64) Fail("Restroom trace overflow"); g_events[g_count++] = n; }
static void Patch(DWORD address, void *function)
{
    BYTE *p = g_retail + address - 0x400000;
    p[0] = 0xe9; *(DWORD *)(p + 1) = (DWORD)function - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void Import(const char *name, void *function)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(g_retail + ((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll = (IMAGE_IMPORT_DESCRIPTOR *)(g_retail + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; dll->Name; ++dll) {
        DWORD *names = (DWORD *)(g_retail + (DWORD)dll->OriginalFirstThunk);
        DWORD *slots = (DWORD *)(g_retail + (DWORD)dll->FirstThunk);
        for (; *names; ++names, ++slots) if (!(*names & IMAGE_ORDINAL_FLAG) && !strcmp((char *)(g_retail + *names + 2), name)) {
            *slots = (DWORD)function; HookImport(name, function); return;
        }
    }
    Fail("Restroom import absent");
}
void __fastcall ChangeGameMode(int mode) { Event(1); Event(mode); }
void __fastcall SelectPlayerLevel(int level) { Event(2); Event(level); }
static void __fastcall Apply(int selection) { Event(3); Event(selection); }
char ConfirmSaveBeforeLeaving(void) { Event(4); return (char)(g_case & 1); }
void ResetDialogFocus(void) { Event(5); }
void __fastcall ArrangeDialogControls(int count, MenuControl *controls, int focus)
{
    MenuControl *expected;
    if (g_kind == 1) expected = g_side ? g_popupGameMode : (MenuControl *)(g_retail + 0x735c0);
    else if (g_kind == 2) expected = g_side ? g_popupPlayerLevel : (MenuControl *)(g_retail + 0x736a0);
    else expected = g_side ? g_popupPlayerName : (MenuControl *)(g_retail + 0x737f0);
    if (controls != expected) Fail("Restroom popup base differs");
    Event(6); Event(count); Event(focus);
    if (g_kind == 4) Event(controls[1].nW);
}
void __fastcall InitializeTextInput(MenuControl *control, char *destination, int capacity)
{
    MenuControl *expected = g_side ? g_popupPlayerName + 1 : (MenuControl *)(g_retail + 0x73828);
    char *name = g_side ? (char *)g_abLocalPlayer + 12 : (char *)(g_retail + 0xb8a1c);
    if (control != expected || destination != name) Fail("Name popup arguments differ");
    Event(7); Event(capacity);
}
void __fastcall CreateRiderDataPacket(int slot, int flags) { Event(8); Event(slot); Event(flags); }
static LONG WINAPI OpenKey(HKEY key, LPCSTR name, DWORD options, REGSAM access, PHKEY out)
{
    if (key != HKEY_LOCAL_MACHINE || strcmp(name, "SOFTWARE\\Electronic Arts\\RoadRash 95") || options || access != KEY_ALL_ACCESS)
        Fail("Name registry open differs");
    Event(9); *out = (HKEY)0x1234; return (g_case & 4) ? ERROR_ACCESS_DENIED : 0;
}
static LONG WINAPI SetValue(HKEY key, LPCSTR name, DWORD reserved, DWORD type, const BYTE *bytes, DWORD size)
{
    if (key != (HKEY)0x1234 || strcmp(name, "Name") || reserved || type != REG_SZ ||
        size != strlen(g_name) + 1 || memcmp(bytes, g_name, size)) Fail("Name registry value differs");
    Event(10); Event(size); return ERROR_ACCESS_DENIED;
}
static LONG WINAPI CloseKey(HKEY key) { if (key != (HKEY)0x1234) Fail("Name key differs"); Event(11); return 0; }

DWORD __fastcall RestroomLoadGame(MenuControl *c) { return 0; }
DWORD __fastcall SaveCurrentGame(MenuControl *c) { return 0; }
DWORD __fastcall SaveGameToFile(MenuControl *c) { return 0; }
DWORD __fastcall ConfirmAndStartRace(MenuControl *c) { return 0; }
DWORD __fastcall RestroomOpenSoundMixDialog(MenuControl *c) { return 0; }
DWORD __fastcall InitControlConfigDialog(MenuControl *c) { return 0; }
DWORD __fastcall RestroomDone(MenuControl *c) { return 0; }
DWORD __fastcall RestroomGoHome(MenuControl *c) { return 0; }

static struct Callback { DWORD address; void *function; } g_callbacks[] = {
    {0x445440, PopupItemActivate}, {0x4454c0, WriteRiderRegistry},
    {0x445150, RestroomLoadGame}, {0x445370, SaveCurrentGame}, {0x445310, SaveGameToFile},
    {0x445460, RestroomOpenGameModePopup}, {0x445490, RestroomOpenPlayerLevelPopup},
    {0x445560, RestroomOpenPlayerNamePopup}, {0x445390, ConfirmAndStartRace},
    {0x445590, RestroomEnterJukebox}, {0x401df0, RestroomOpenSoundMixDialog},
    {0x40fd90, InitControlConfigDialog}, {0x4453c0, RestroomDone}, {0x41f4f0, RestroomGoHome}
};
static void Table(DWORD address, MenuControl *controls, int count)
{
    int i, j;
    for (i = 0; i < count; ++i) {
        MenuControl expected = ((MenuControl *)(g_retail + address - 0x400000))[i];
        if (expected.pCallback) {
            for (j = 0; j < sizeof(g_callbacks) / sizeof(g_callbacks[0]); ++j)
                if (expected.pCallback == g_retail + g_callbacks[j].address - 0x400000) break;
            if (j == sizeof(g_callbacks) / sizeof(g_callbacks[0])) Fail("Unbound Restroom callback");
            expected.pCallback = g_callbacks[j].function;
        }
        if (memcmp(&expected, controls + i, sizeof(expected))) { fprintf(stderr, "table %lx row %d\n", address, i); Fail("Restroom image table differs"); }
    }
}
static void Reset(void)
{
    int i;
    g_count = 0; memset(g_events, 0, sizeof(g_events));
    memset(&g_control, 0, sizeof(g_control));
    g_control.nNextScreen = g_case % 36;
    g_control.dwDrawFlags = (g_case & 1) ? VK_RETURN : VK_ESCAPE;
    g_dwGameMode = g_case % 4;
    g_bHasJoinedNetwork = (BYTE)((g_case >> 1) & 1);
    g_bIsNetworkHost = (BYTE)((g_case >> 2) & 1);
    g_bUnsavedChanges = (BYTE)(g_case % 3);
    g_nDialogExtent = (g_case % 400) - 20;
    g_popupPlayerName[1].nW = -100;
    g_jukeboxControls[6].bEnabled = 17;
    for (i = 0; i < 32; ++i) g_abLocalPlayer[i] = (BYTE)(g_case + i);
    for (i = 0; i < g_case % 20; ++i) g_name[i] = (char)('A' + i);
    g_name[i] = 0;
    strcpy((char *)g_abLocalPlayer + 12, g_name);
    memcpy(g_retail + 0xb8a10, g_abLocalPlayer, 32);
    *(DWORD *)(g_retail + 0x753b0) = g_dwGameMode;
    g_retail[0x753ac] = g_bUnsavedChanges;
    g_retail[0xc5b00] = g_bHasJoinedNetwork; g_retail[0xc5af9] = g_bIsNetworkHost;
    *(int *)(g_retail + 0xc5b04) = g_nDialogExtent;
    *(int *)(g_retail + 0x7383c) = -100;
    g_retail[0x741c0] = 17;
    g_pfnPopupApply = Apply;
    *(void **)(g_retail + 0x9e0a8) = Apply;
}
int main(int argc, char **argv)
{
    static DWORD addresses[] = {0x445440,0x445460,0x445490,0x4454c0,0x445560,0x445590};
    static DWORD (__fastcall *functions[])(MenuControl *) = {PopupItemActivate,RestroomOpenGameModePopup,RestroomOpenPlayerLevelPopup,WriteRiderRegistry,RestroomOpenPlayerNamePopup,RestroomEnterJukebox};
    int tests = 0;
    if (argc != 2) Fail("usage: RESTPROBE retail");
    g_retail = MapRetail(argv[1]);
    Table(0x4735c0,g_popupGameMode,4); Table(0x4736a0,g_popupPlayerLevel,6);
    Table(0x4737f0,g_popupPlayerName,2); Table(0x473860,g_restroomControls,13);
    Patch(0x445090,ChangeGameMode); Patch(0x4453f0,SelectPlayerLevel); Patch(0x4450e0,ConfirmSaveBeforeLeaving);
    Patch(0x4224b0,ArrangeDialogControls); Patch(0x4225e0,ResetDialogFocus);
    Patch(0x415d10,InitializeTextInput); Patch(0x4306e0,CreateRiderDataPacket);
    Import("RegOpenKeyExA",OpenKey); Import("RegSetValueExA",SetValue); Import("RegCloseKey",CloseKey);
    for (g_kind=0;g_kind<6;++g_kind) for(g_case=0;g_case<4096;++g_case) {
        for(g_side=0;g_side<2;++g_side) {
            DWORD result; void *apply;
            Reset();
            result = g_side ? functions[g_kind](&g_control) : ((DWORD (__fastcall *)(MenuControl *))(g_retail+addresses[g_kind]-0x400000))(&g_control);
            memcpy(g_results[g_side].events,g_events,sizeof(g_events));
            g_results[g_side].count=g_count; g_results[g_side].result=result;
            g_results[g_side].dirty=g_side?g_bUnsavedChanges:g_retail[0x753ac];
            g_results[g_side].width=g_side?g_popupPlayerName[1].nW:*(int *)(g_retail+0x7383c);
            g_results[g_side].videos=g_side?g_jukeboxControls[6].bEnabled:g_retail[0x741c0];
            apply=g_side?(void *)g_pfnPopupApply:*(void **)(g_retail+0x9e0a8);
            if(apply==g_retail+0x45090)apply=ChangeGameMode;
            if(apply==g_retail+0x453f0)apply=SelectPlayerLevel;
            g_results[g_side].apply=(int)apply;
        }
        if(memcmp(g_results,g_results+1,sizeof(g_results[0]))) {
            fprintf(stderr,"kind=%d case=%d count=%d/%d\n",g_kind,g_case,g_results[0].count,g_results[1].count);
            Fail("Restroom paired result differs");
        }
        ++tests;
    }
    printf("PASS: %d paired Restroom callback cases and 25 original menu records; registry writes intercepted\n",tests);
    return 0;
}
