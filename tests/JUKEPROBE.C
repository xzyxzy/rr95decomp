#include "RETAIL.H"
#include "../src/JUKEBOX.H"
#include "../src/GRAPHICSUI.H"
#include "../src/UIRENDER.H"

UINT g_auMusicMessageIds[10];
DWORD g_dwMusicThreadId;
int g_nSelectedMusicGroup, g_dwCurrentSongIndex, g_dwVideoMode;
BYTE g_bHiRes, g_bInset, g_bHiResBikers;
void (__fastcall *g_pfnPopupApply)(int);
IDirectDrawSurface *g_pBackBuffer;
char g_szBikersPath[] = "Data/Bikers/", g_szBikerFileExt[] = ".DAT";
static char *g_strings[512];
char **g_pLocaleStrings = g_strings;
static BYTE *g_retail;
static int g_side, g_kind, g_case, g_count, g_events[128];
static MenuControl g_control;
static char g_art[] = "restroom-art", g_asset[] = "HiBob.DAT";
static struct Result {
    int events[128], count, result, group, track, video, hi, inset, bikers, enabled, apply;
    char first[32], second[32];
} g_result[2];

static void Event(int value) { if (g_count == 128) Fail("menu trace overflow"); g_events[g_count++] = value; }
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
    Fail("menu import absent");
}
DWORD __fastcall PopupItemActivate(MenuControl *control) { Fail("unexpected popup dispatch"); return 0; }
void ResetDialogFocus(void) { Event(1); }
void RefreshDialogMessage(void) { Event(2); }
int __stdcall HandleMusicChangeMessage(int message, WPARAM group, LPARAM track)
{
    Event(3); Event(message); Event(group); Event(track);
    if (g_side) { g_nSelectedMusicGroup = group; g_dwCurrentSongIndex = track; }
    else { *(int *)(g_retail+0x75370)=group; *(int *)(g_retail+0x75374)=track; }
    return 0;
}
static BOOL WINAPI PostMusic(DWORD thread, UINT message, WPARAM w, LPARAM l)
{ Event(4); Event(thread); Event(message); Event(w); Event(l); return FALSE; }
DWORD __fastcall PlayVideoClip(const char *name, int variants, DWORD flags)
{
    if (strcmp(name, g_control.nNextScreen ? "Duel" : "Jessie")) Fail("video name differs");
    Event(5); Event(variants); Event(flags); Event(g_side ? g_dwVideoMode : *(int *)(g_retail+0x7538c));
    if (g_side) g_dwVideoMode = 19; else *(int *)(g_retail+0x7538c)=19;
    return 7;
}
char *__fastcall GetScreenArtName(int oldScreen, int screen, int text)
{ Event(6); Event(oldScreen); Event(screen); Event(text); return g_art; }
void __fastcall RestoreBackBuffer(const char *name, IDirectDrawSurface *surface)
{
    if (name != g_art || surface != (void *)0x12345678) Fail("video backdrop differs");
    Event(7); Event(g_side ? g_dwVideoMode : *(int *)(g_retail+0x7538c));
}
char *__fastcall BuildAssetPath(const char *directory, const char *name, const char *extension)
{
    if (strcmp(directory,"Data/Bikers/") || strcmp(name,"HiBob") || strcmp(extension,".DAT")) Fail("biker asset differs");
    Event(8); return g_case & 1 ? g_asset : 0;
}
static struct Table { DWORD address; MenuControl *controls; int count; } g_tables[] = {
    {0x473b38,g_popupSongsHammerbox,3}, {0x473be0,g_popupSongsMonsterMagnet,2},
    {0x473c50,g_popupSongsPaw,4}, {0x473d30,g_popupSongsSoundgarden,5},
    {0x473e48,g_popupSongsSwervedriver,3}, {0x473ef0,g_popupSongsTherapy,3},
    {0x473fa0,g_popupVideos,3}, {0x474048,g_jukeboxControls,9},
    {0x474240,g_popupRaceResolution,4}, {0x474320,g_popupBikerResolution,3},
    {0x4743c8,g_popupVideoMode,4}, {0x4744a8,g_graphicsControls,8}
};
void __fastcall ArrangeDialogControls(int count, MenuControl *controls, int focus)
{
    int i;
    for(i=0;i<sizeof(g_tables)/sizeof(g_tables[0]);++i)
        if (controls == (g_side ? g_tables[i].controls : (MenuControl *)(g_retail+g_tables[i].address-0x400000))) break;
    if(i == sizeof(g_tables)/sizeof(g_tables[0])) Fail("unknown popup table");
    Event(9); Event(i); Event(count); Event(focus);
}
static LONG WINAPI OpenKey(HKEY key, LPCSTR name, DWORD options, REGSAM access, PHKEY out)
{
    if(key!=HKEY_LOCAL_MACHINE || strcmp(name,"SOFTWARE\\Electronic Arts\\RoadRash 95") || options || access!=KEY_ALL_ACCESS) Fail("graphics registry key differs");
    Event(10); *out=(HKEY)0x1234; return g_case & 4 ? ERROR_ACCESS_DENIED : 0;
}
static LONG WINAPI SetValue(HKEY key, LPCSTR name, DWORD reserved, DWORD type, const BYTE *bytes, DWORD size)
{
    int id;
    if(key!=(HKEY)0x1234 || reserved || type!=REG_BINARY) Fail("graphics registry value differs");
    if(!strcmp(name,"HiRes")) id=1;
    else if(!strcmp(name,"Inset")) id=2;
    else if(!strcmp(name,"HiResBikers")) id=3;
    else if(!strcmp(name,"VideoMode")) id=4;
    else { Fail("unknown graphics value"); return 0; }
    if(size!=(DWORD)(id==4?4:1)) Fail("graphics value width differs");
    Event(11); Event(id); Event(size); Event(size==4?*(DWORD *)bytes:*bytes);
    return ERROR_ACCESS_DENIED;
}
static LONG WINAPI CloseKey(HKEY key) { if(key!=(HKEY)0x1234)Fail("graphics key differs"); Event(12); return 0; }
static struct Callback { DWORD address; void *function; } g_callbacks[] = {
    {0x445440,PopupItemActivate}, {0x4455b0,ApplyJukeboxSong}, {0x445600,SelectMusicGroup},
    {0x4456d0,PlayJukeboxVideo}, {0x445730,OpenVideosPopup}, {0x4457b0,OpenGraphicsResolutionPopup},
    {0x4458a0,OpenBikerResolutionPopup}, {0x445960,OpenVideoModePopup}
};
static void Tables(void)
{
    int i,j,k;
    for(i=0;i<sizeof(g_tables)/sizeof(g_tables[0]);++i) for(j=0;j<g_tables[i].count;++j) {
        MenuControl expected=((MenuControl *)(g_retail+g_tables[i].address-0x400000))[j];
        if(expected.pCallback) {
            for(k=0;k<sizeof(g_callbacks)/sizeof(g_callbacks[0]);++k)
                if(expected.pCallback==g_retail+g_callbacks[k].address-0x400000)break;
            if(k==sizeof(g_callbacks)/sizeof(g_callbacks[0]))Fail("unbound jukebox/graphics callback");
            expected.pCallback=g_callbacks[k].function;
        }
        if(memcmp(&expected,g_tables[i].controls+j,sizeof(expected)))Fail("jukebox/graphics table differs");
    }
}
static void Reset(void)
{
    memset(g_events,0,sizeof(g_events)); g_count=0;
    memset(&g_control,0,sizeof(g_control));
    g_control.nNextScreen=g_kind==2?(g_case&1):(g_case%7?0xe1+g_case%6:0);
    g_control.dwCtrlId=g_kind==1?0xe1+g_case%6:0xf1+g_case%14;
    g_nSelectedMusicGroup=(g_case/6)%8; g_dwCurrentSongIndex=(g_case/48)%16;
    g_dwVideoMode=g_case%3; g_bHiRes=(BYTE)(g_case%2); g_bInset=(BYTE)((g_case/2)%2); g_bHiResBikers=(BYTE)((g_case/4)%3);
    g_dwMusicThreadId=12345; g_auMusicMessageIds[2]=54321;
    g_pBackBuffer=(IDirectDrawSurface *)0x12345678;
    g_popupBikerResolution[2].bEnabled=17; g_pfnPopupApply=0;
    memset(g_szDuelVideoLabel,0x11,32); memset(g_szJessieVideoLabel,0x22,32);
    memcpy(g_retail+0x9e018,g_szDuelVideoLabel,32); memcpy(g_retail+0x9e088,g_szJessieVideoLabel,32);
    *(int *)(g_retail+0x75370)=g_nSelectedMusicGroup; *(int *)(g_retail+0x75374)=g_dwCurrentSongIndex;
    *(int *)(g_retail+0x7538c)=g_dwVideoMode;
    g_retail[0x75380]=g_bHiRes; g_retail[0x75390]=g_bInset; g_retail[0x75384]=g_bHiResBikers;
    *(DWORD *)(g_retail+0x753f4)=g_dwMusicThreadId; *(UINT *)(g_retail+0xc8008)=g_auMusicMessageIds[2];
    *(void **)(g_retail+0x753f8)=g_pBackBuffer;
    *(void **)(g_retail+0x75378)=g_pLocaleStrings;
    *(void **)(g_retail+0x9e0a8)=0; g_retail[0x743b8]=17;
    g_strings[0xa0]=g_strings[0xa1]="unchanged";
}
static void Capture(int result)
{
    struct Result *out=&g_result[g_side];
    void *apply=g_side?(void *)g_pfnPopupApply:*(void **)(g_retail+0x9e0a8);
    memcpy(out->events,g_events,sizeof(g_events)); out->count=g_count; out->result=result;
    out->group=g_side?g_nSelectedMusicGroup:*(int *)(g_retail+0x75370);
    out->track=g_side?g_dwCurrentSongIndex:*(int *)(g_retail+0x75374);
    out->video=g_side?g_dwVideoMode:*(int *)(g_retail+0x7538c);
    out->hi=g_side?g_bHiRes:g_retail[0x75380]; out->inset=g_side?g_bInset:g_retail[0x75390];
    out->bikers=g_side?g_bHiResBikers:g_retail[0x75384]; out->enabled=g_side?g_popupBikerResolution[2].bEnabled:g_retail[0x743b8];
    if(apply==g_retail+0x457f0)apply=SetResolutionMode;
    if(apply==g_retail+0x45900)apply=SetHiResBikers;
    if(apply==g_retail+0x45990)apply=SaveVideoMode;
    out->apply=(int)apply;
    memcpy(out->first,g_side?g_szJessieVideoLabel:(char *)(g_retail+0x9e088),32);
    memcpy(out->second,g_side?g_szDuelVideoLabel:(char *)(g_retail+0x9e018),32);
    if(g_kind==3) {
        if(g_strings[0xa0]!=(g_side?g_szJessieVideoLabel:(char *)(g_retail+0x9e088)) ||
           g_strings[0xa1]!=(g_side?g_szDuelVideoLabel:(char *)(g_retail+0x9e018)))Fail("video label pointers differ");
    }
}
int main(int argc,char **argv)
{
    static DWORD addresses[]={0x4455b0,0x445600,0x4456d0,0x445730,0x4457b0,0x4457f0,0x4458a0,0x445900,0x445960,0x445990};
    static DWORD (__fastcall *callbacks[])(MenuControl *)={ApplyJukeboxSong,SelectMusicGroup,PlayJukeboxVideo,OpenVideosPopup,OpenGraphicsResolutionPopup,0,OpenBikerResolutionPopup,0,OpenVideoModePopup,0};
    int i,tests=0;
    if(argc!=2)Fail("usage: JUKEPROBE retail");
    g_retail=MapRetail(argv[1]); Tables();
    for(i=0;i<512;++i)g_strings[i]="";
    g_strings[0xe3]="Paw";g_strings[0xf5]="Jessie";g_strings[0xe5]="Swervedriver";g_strings[0xfc]="Duel";
    Patch(0x424080,HandleMusicChangeMessage);Patch(0x4225e0,ResetDialogFocus);Patch(0x4224b0,ArrangeDialogControls);
    Patch(0x4023e0,PlayVideoClip);Patch(0x41d970,GetScreenArtName);Patch(0x41e540,RestoreBackBuffer);Patch(0x41f750,RefreshDialogMessage);
    Patch(0x443380,BuildAssetPath);
    Import("PostThreadMessageA",PostMusic);Import("RegOpenKeyExA",OpenKey);Import("RegSetValueExA",SetValue);Import("RegCloseKey",CloseKey);
    for(g_kind=0;g_kind<10;++g_kind)for(g_case=0;g_case<4096;++g_case) {
        for(g_side=0;g_side<2;++g_side) {
            int result=0,mode=g_case-4;
            Reset();
            if(callbacks[g_kind])result=g_side?callbacks[g_kind](&g_control):((DWORD (__fastcall *)(MenuControl *))(g_retail+addresses[g_kind]-0x400000))(&g_control);
            else if(!g_side)((void (__fastcall *)(int))(g_retail+addresses[g_kind]-0x400000))(mode);
            else if(g_kind==5)SetResolutionMode(mode);
            else if(g_kind==7)SetHiResBikers(mode);
            else SaveVideoMode(mode);
            Capture(result);
        }
        if(memcmp(g_result,g_result+1,sizeof(g_result[0]))) {
            fprintf(stderr,"kind=%d case=%d events=%d/%d\n",g_kind,g_case,g_result[0].count,g_result[1].count);
            for(i=0;i<g_result[0].count || i<g_result[1].count;++i)fprintf(stderr,"%d: %d / %d\n",i,g_result[0].events[i],g_result[1].events[i]);
            Fail("jukebox/graphics paired state differs");
        }
        ++tests;
    }
    printf("PASS: %d paired jukebox/graphics cases and 51 image controls; registry, playback and worker boundaries intercepted\n",tests);
    return 0;
}
