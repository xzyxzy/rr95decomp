#include "RETAIL.H"
#include "../src/RESULT.H"
#include <stdarg.h>

BYTE g_abLocalPlayer[32], g_bIsNetworkHost, g_bHasJoinedNetwork, g_abSessionRoster[0x108];
char g_szLocaleDecimalSep[8], g_szLocaleMeasurement[8];
DWORD g_dwGameMode;
int g_nMaxRacerCount;
char **g_pLocaleStrings;
extern DWORD g_adwRaceResultLocaleIds[3];
extern char g_szEmptyTimeText[];
// DIALDRAW and CHARMENU use pooled literals for these three; the probe keeps image-check copies.
char g_szPaddedTenthsFormat[] = "%02d%c%d", g_szRaceResultEntryFormat[] = "%2d)  $%4d  %*s  %s";
char g_szRaceResultLineFormat[] = "%2d)  %*s  %s";

static BYTE *g_image;
static char *g_strings[512];
static char g_bikers[8][16];
static RaceResult g_initial[RESULT_ROWS];
static const DWORD g_times[] = {0, 1, 9, 10, 599, 600, 601, 9999, 10000, 11000, 0xfffffffeUL, 0xffffffffUL};
static int g_side, g_cases, g_mode = 1, g_serial, g_ipx, g_level, g_max = 16, g_fill;
static int g_name = 1, g_racer, g_position, g_result, g_local, g_windows, g_activeCount = 8;
static DWORD g_time;

typedef struct Event {
    DWORD kind, a, b, c, d, enabled;
    char text[128];
    BYTE packet[64];
} Event;
static Event g_events[2][128];
static int g_counts[2];

typedef struct Snapshot {
    RaceResult rows[RESULT_ROWS];
    MenuControl controls[16];
    char lines[RESULT_ROWS][64];
    BYTE flags[32];
    char output[128];
} Snapshot;

static RaceResult *Rows(void) { return g_side ? g_aRaceResults : (RaceResult *)(g_image + 0x6ab48); }
static MenuControl *Controls(void) { return g_side ? g_resultsControls : (MenuControl *)(g_image + 0x6a010); }
static char (*Lines(void))[64] { return g_side ? g_aszResultRowLines : (char (*)[64])(g_image + 0x96c98); }
static Event *Trace(DWORD kind)
{
    Event *e;
    int i;
    if (g_counts[g_side] >= 128) Fail("Result trace overflow");
    e = &g_events[g_side][g_counts[g_side]++];
    e->kind = kind;
    for (i = 0; i < 16; ++i) if (Controls()[i].bEnabled) e->enabled |= 1UL << i;
    return e;
}
DWORD __fastcall AdvanceLevelOrGetModeScreen(MenuControl *p) { Fail("Unexpected results callback"); return 0; }
void __fastcall RefreshDialogFocus(HWND window)
{
    Trace(1)->a = (DWORD)window;
}
void __fastcall RenderDialogItem(MenuControl *control, MenuControl *focused)
{
    Event *e = Trace(2);
    e->a = control - Controls(); e->b = (DWORD)focused; e->c = control->dwFlags;
    strcpy(e->text, Lines()[e->a]);
}
void __cdecl AppendChatLog(const char *format, ...)
{
    va_list args;
    Event *e = Trace(3);
    va_start(args, format);
    vsprintf(e->text, format, args);
    va_end(args);
}
int GetNetworkClientCount(void) { return g_activeCount; }
static void PacketEvent(DWORD kind, int client, DWORD tag, const void *data, DWORD size, DWORD flags)
{
    Event *e = Trace(kind);
    DWORD defined = size;
    e->a = client; e->b = tag; e->c = size; e->d = flags;
    // Retail sends all 40 bytes, but the name buffer after its terminator is uninitialized stack storage.
    if (tag == 8) defined = 8 + strlen((const char *)data + 8) + 1;
    if (defined > sizeof(e->packet) || defined > size) Fail("Invalid result packet extent");
    memcpy(e->packet, data, defined);
}
void __fastcall BroadcastNetworkMessage(int excluded, DWORD tag, const void *data, DWORD size)
{
    PacketEvent(4, excluded, tag, data, size, 0);
}
int __fastcall ProcessNetworkMessage(int client, const void *data, DWORD tag, DWORD size, DWORD flags)
{
    PacketEvent(5, client, tag, data, size, flags);
    return 123;
}
static void Hook(DWORD rva, void *function)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)function - (DWORD)(g_image + rva + 5);
}
static void Initialize(void)
{
    int i;
    BYTE *flags = g_side ? g_abLocalPlayer : g_image + 0xb8a10;
    BYTE *roster = g_side ? g_abSessionRoster : g_image + 0x97300;
    RaceResult *rows = Rows();
    MenuControl *controls = Controls();

    g_counts[g_side] = 0;
    memset(g_events[g_side], 0, sizeof(g_events[g_side]));
    memcpy(rows, g_initial, sizeof(g_initial));
    memset(controls, 0, sizeof(MenuControl) * 16);
    memset(Lines(), 0xa5, sizeof(g_aszResultRowLines));
    memset(flags, 0, 32);
    flags[0] = 0; flags[1] = 2; flags[2] = (BYTE)g_level; flags[6] = 0xc7;
    strcpy((char *)flags + 12, "LocalAlias");
    memset(roster, 0, 0x108);
    for (i = 0; i < 8; ++i) sprintf((char *)roster + i * 32 + 12, "Peer%d", i);
    for (i = 0; i < RESULT_ROWS; ++i) {
        rows[i].dwTime = i < g_fill ? 1000 + i * 100 : RESULT_UNFINISHED;
        rows[i].nResult = 0; rows[i].bLocal = (char)(i & 1); rows[i].nRacer = (short)(8 + i % 7);
        if (i < g_fill) sprintf(rows[i].szName, "Finisher%d", i);
    }
    for (i = 0; i < 16; ++i) {
        controls[i].hWnd = g_windows ? (HWND)(0x100 + i) : 0;
        controls[i].dwFlags = 0x12340000 + i;
        controls[i].bEnabled = (BYTE)(i & 1);
    }
    if (g_side) {
        g_dwGameMode = g_mode; g_nMaxRacerCount = g_max;
        g_bIsNetworkHost = (BYTE)g_serial; g_bHasJoinedNetwork = (BYTE)g_ipx;
        g_szLocaleDecimalSep[0] = '.';
    } else {
        *(DWORD *)(g_image + 0x753b0) = g_mode;
        *(int *)(g_image + 0x642d4) = g_max;
        g_image[0xc5af9] = (BYTE)g_serial; g_image[0xc5b00] = (BYTE)g_ipx;
        g_image[0x97240] = '.';
        *(char ***)(g_image + 0x75378) = g_strings;
    }
}
static void Run(int kind, Snapshot *snapshot)
{
    const char *name = g_name ? (g_name == 1 ? "VisitingRider" : "") : 0;
    const char *time = g_local ? (g_local == 1 ? "1:02.3" : "DNF") : 0;
    BYTE payload[4] = {1, 2, 3, 4};
    char output[128];
    Initialize(); memset(output, 0xa5, sizeof(output));
    switch (kind) {
    case 0:
        if (g_side) FormatRaceResultEntry(output, g_position, time, name);
        else ((void (__fastcall *)(char *,int,const char *,const char *))(g_image + 0x21000))(output,g_position,time,name);
        break;
    case 1:
        if (g_side) FormatRaceResultLine(output, g_position, time, name);
        else ((void (__fastcall *)(char *,int,const char *,const char *))(g_image + 0x21060))(output,g_position,time,name);
        break;
    case 2:
        if (g_side) AddRaceResult(g_racer,name,g_result,g_position,g_time,(char)g_local);
        else ((void (__fastcall *)(int,const char *,int,int,DWORD,char))(g_image + 0x20e30))
            (g_racer,name,g_result,g_position,g_time,(char)g_local);
        break;
    case 3:
        if (g_side) RecordRaceResult(g_racer,name,g_result,g_time,(char)g_local);
        else ((void (__fastcall *)(int,const char *,int,DWORD,char))(g_image + 0x210a0))
            (g_racer,name,g_result,g_time,(char)g_local);
        break;
    case 4:
        if (g_side) SendRiderStatusMessage(g_racer,name,(BYTE)g_result,(BYTE)g_position,g_time);
        else ((void (__fastcall *)(int,const char *,BYTE,BYTE,DWORD))(g_image + 0x30cf0))
            (g_racer,name,(BYTE)g_result,(BYTE)g_position,g_time);
        break;
    case 5:
        if (g_side) RouteNetworkMessage(g_racer,0x9876,payload,4);
        else ((void (__fastcall *)(int,DWORD,const void *,DWORD))(g_image + 0x30530))(g_racer,0x9876,payload,4);
        break;
    }
    memcpy(snapshot->rows, Rows(), sizeof(snapshot->rows));
    memcpy(snapshot->controls, Controls(), sizeof(snapshot->controls));
    memcpy(snapshot->lines, Lines(), sizeof(snapshot->lines));
    memcpy(snapshot->flags, g_side ? g_abLocalPlayer : g_image + 0xb8a10, 32);
    memcpy(snapshot->output, output, sizeof(output));
}
static void Check(int kind)
{
    Snapshot snapshots[2];
    g_side = 0; Run(kind, snapshots);
    g_side = 1; Run(kind, snapshots + 1);
    if (memcmp(snapshots, snapshots + 1, sizeof(Snapshot)) || g_counts[0] != g_counts[1] ||
        memcmp(g_events[0], g_events[1], sizeof(g_events[0]))) {
        unsigned int i;
        fprintf(stderr,"Result mismatch kind=%d mode=%d serial=%d ipx=%d max=%d fill=%d racer=%d position=%d result=%d time=%lu name=%d local=%d windows=%d\n",
                kind,g_mode,g_serial,g_ipx,g_max,g_fill,g_racer,g_position,g_result,g_time,g_name,g_local,g_windows);
        for (i = 0; i < sizeof(Snapshot); ++i) if (((BYTE *)snapshots)[i] != ((BYTE *)(snapshots + 1))[i]) {
            fprintf(stderr,"snapshot byte %u: %02x != %02x\n",i,((BYTE *)snapshots)[i],((BYTE *)(snapshots + 1))[i]); break;
        }
        for (i = 0; i < sizeof(g_events[0]); ++i) if (((BYTE *)g_events[0])[i] != ((BYTE *)g_events[1])[i]) {
            fprintf(stderr,"event byte %u: %02x != %02x\n",i,((BYTE *)g_events[0])[i],((BYTE *)g_events[1])[i]); break;
        }
        Fail("Race-result retail/C mismatch");
    }
    ++g_cases;
}
int main(int argc, char **argv)
{
    int i, j, net, scenario;
    const char *pszTimeFormat;
    MenuControl control;
    // InitializeRace @ 0x00405632 uses GetNetworkClientCount() + 1 (minimum 2), or the fixed counts 9/16.
    static const int counts[] = {2, 3, 9, 16};
    if (argc != 2) Fail("Usage: RESULTPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    // AddRaceResult @ 0x00420e30 pushes its pooled time format at 0x00420f0b.
    // Check the actual compiled string, not a replacement array in the probe.
    if (((BYTE *)AddRaceResult)[0xdb] != 0x68) Fail("Race-time format instruction changed");
    pszTimeFormat = *(const char **)((BYTE *)AddRaceResult + 0xdc);
    for (i = 0; i < 512; ++i) g_strings[i] = "";
    for (i = 0; i < 8; ++i) { sprintf(g_bikers[i], "Biker%d", i + 1); g_strings[0x166 + i] = g_bikers[i]; }
    g_strings[0xbf] = "Player"; g_strings[0xdb] = "A.K.A."; g_strings[0x8f] = "DNF";
    g_strings[0x1ab] = "%s finished %d"; g_strings[0x1ac] = "%s crashed %d"; g_strings[0x1ad] = "%s busted %d";
    g_pLocaleStrings = g_strings;
    memcpy(g_initial, g_image + 0x6ab48, sizeof(g_initial));
    if (memcmp(g_initial, g_aRaceResults, sizeof(g_initial)) || memcmp(g_image + 0x6cef8,g_adwRaceResultLocaleIds,12) ||
        strcmp((char *)g_image + 0x6afc0,g_szEmptyTimeText) || strcmp((char *)g_image + 0x6b0c4,pszTimeFormat) ||
        strcmp((char *)g_image + 0x6b0cc,g_szPaddedTenthsFormat) || strcmp((char *)g_image + 0x6b0d8,g_szRaceResultEntryFormat) ||
        strcmp((char *)g_image + 0x6b0ec,g_szRaceResultLineFormat)) Fail("Result image constants differ");
    for (i = 0; i < 16; ++i) {
        control = ((MenuControl *)(g_image + 0x6a010))[i]; control.pCallback = g_resultsControls[i].pCallback;
        if (memcmp(&control, g_resultsControls + i, sizeof(control))) Fail("Result controls differ from image");
        if (g_resultsControls[i].pCallback != (void *)AdvanceLevelOrGetModeScreen) Fail("Wrong result callback");
    }
    Hook(0x55e30,sprintf); Hook(0x21cf0,RefreshDialogFocus); Hook(0x1fc90,RenderDialogItem);
    Hook(0x2f920,AppendChatLog); Hook(0x31840,GetNetworkClientCount);
    Hook(0x304e0,BroadcastNetworkMessage); Hook(0x1970,ProcessNetworkMessage);

    for (g_position = 0; g_position < 15; ++g_position)
        for (g_level = 0; g_level < 5; ++g_level)
            for (g_local = 0; g_local < 3; ++g_local) { Check(0); Check(1); }
    g_level = 2;
    for (g_position = 0; g_position < 15; ++g_position)
        for (g_mode = 1; g_mode <= 3; ++g_mode)
            for (net = 0; net < 4; ++net)
                for (g_result = 0; g_result < 3; ++g_result)
                    for (g_name = 0; g_name < 3; ++g_name)
                        for (g_local = -1; g_local <= 1; ++g_local)
                            for (j = 0; j < 12; ++j) {
                                g_serial = net & 1; g_ipx = net >> 1; g_windows = j & 1;
                                g_racer = g_name ? 14 : 0; g_time = j == 10 ? g_times[j] / 10 : g_times[j]; Check(2);
                            }
    for (i = 0; i < 4; ++i)
        for (scenario = 0; scenario < 4; ++scenario)
            for (g_mode = 1; g_mode <= 3; ++g_mode)
                for (net = 0; net < 4; ++net)
                    for (g_result = 0; g_result < 3; ++g_result)
                        for (g_name = 0; g_name < 2; ++g_name)
                            for (g_local = 0; g_local < 2; ++g_local)
                                for (j = 0; j < 12; ++j) {
                                    g_max = counts[i]; g_fill = (g_max - 2) * scenario / 3;
                                    if (g_fill < 0) g_fill = 0;
                                    g_serial = net & 1; g_ipx = net >> 1; g_windows = j & 1;
                                    g_racer = g_name ? 7 : 0; g_time = g_times[j]; Check(3);
                                }
    g_max = 16; g_fill = 0; g_mode = 3;
    for (net = 0; net < 4; ++net)
        for (g_racer = 0; g_racer < 15; ++g_racer)
            for (g_name = 0; g_name < 3; ++g_name)
                for (g_result = 0; g_result < 3; ++g_result)
                    for (j = 0; j < 12; ++j) {
                        g_serial = net & 1; g_ipx = net >> 1; g_time = g_times[j];
                        g_position = j & 1 ? 255 : j;
                        if (g_name || g_racer < g_activeCount) Check(4);
                    }
    for (g_serial = 0; g_serial < 2; ++g_serial)
        for (g_racer = 0; g_racer < 8; ++g_racer) Check(5);
    printf("Race results: %d paired retail/C cases passed (UI, racer-count and enqueue boundaries controlled)\n",g_cases);
    VirtualFree(g_image,0,MEM_RELEASE);
    return 0;
}
