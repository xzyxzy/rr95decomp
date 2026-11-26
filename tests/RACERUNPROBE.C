#include "RETAIL.H"
#include "../src/RACEFADE.H"
#include "../src/RACEWIRE.H"

DWORD g_dwSavedNetworkTimeout, g_dwNetRemoteFrame;
LARGE_INTEGER g_liPerfFrequency;
DWORD g_dwFrameCounter, g_dwRaceLoopActive;
BYTE g_bSuppressFramesCatchUp, g_bLinkLatencyFrames, g_abLocalPlayer[32], g_bHasJoinedNetwork, g_bIsNetworkHost;
LARGE_INTEGER g_liRaceClockOrigin;
int g_nRaceTickCount, g_nNetworkTransport;
char g_szHudRaceMessage[256];
BYTE g_abHalfBrightPalette[0x400];
IDirectDrawPalette *g_pScreenPalette;
PALETTEENTRY g_aBlackPalette[256];
BYTE g_bSkipRaceFades;
void RunGameLoop(void);

static BYTE *g_retail;
static int g_side, g_case, g_tests, g_count, g_message, g_frame, g_qpcCalls, g_started;
static int g_trace[2][4096], g_sizes[2], g_state[2][5];
static __int64 g_counter, g_increment, g_frequency;
static void *g_vtable[7];
static IDirectDrawPalette g_palette;
static void Event(int n)
{
    if(g_count==4096) Fail("Outer race loop failed to terminate");
    g_trace[g_side][g_count++]=n;
}
static void Patch(DWORD a,void *f)
{
    BYTE *p=g_retail+a-0x400000;p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)f-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
static void Import(const char *name,void *f)
{
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(g_retail+((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *d=(IMAGE_IMPORT_DESCRIPTOR *)(g_retail+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    DWORD *names,*slots;
    for(;d->Name;++d) {
        names=(DWORD *)(g_retail+(DWORD)d->OriginalFirstThunk);slots=(DWORD *)(g_retail+(DWORD)d->FirstThunk);
        for(;*names;++names,++slots) if(!(*names&IMAGE_ORDINAL_FLAG) && !strcmp((char *)(g_retail+*names+2),name)) {
            *slots=(DWORD)f;HookImport(name,f);return;
        }
    }
    Fail("Outer-loop import missing");
}
static DWORD RaceActive(void) { return g_side?g_dwRaceLoopActive:*(DWORD *)(g_retail+0x66680); }
static void RequireActive(void) { if(RaceActive()!=1) Fail("Callback ran outside the live race"); }
void LoadDashBackground(void) { RequireActive();Event(10); }
void InitializeGameTimer(void) { RequireActive();Event(20); }
void __fastcall ProcessGameFrame(int ticks)
{
    RequireActive();Event(30);Event(ticks);
    if((g_side?g_szHudRaceMessage[0]:g_retail[0xc5bd0])!=0) Fail("Race message not cleared before initial ticks");
}
void RenderGameScreen(void) { RequireActive();Event(40); }
void InitializeRaceAudio(void) { RequireActive();Event(50); }
void __fastcall ClearRiderSlot(int slot) { Event(60);Event(slot); }
static VOID WINAPI Quit(int code) { Event(70);Event(code); }
static BOOL WINAPI Message(MSG *p,HWND h,UINT first,UINT last)
{
    if(h || first || last) Fail("GetMessage arguments differ");Event(80);
    memset(p,0,sizeof(*p));p->lParam=(LONG)0xfffffe00UL;
    switch(g_message++) {
    case 0:p->message=WM_KEYDOWN;p->wParam=8;return 1;
    case 1:p->message=WM_QUIT;p->wParam=7;return 0;
    case 2:p->message=WM_USER;p->wParam=5;return -1;
    default:p->message=WM_QUIT;p->wParam=8;return 0;
    }
}
static BOOL WINAPI Translate(const MSG *p) { Event(90);Event(p->message);return 1; }
static LONG WINAPI Dispatch(const MSG *p) { Event(100);Event(p->message);return 0; }
static LONG WINAPI Flush(HKEY key) { Event(110);Event((DWORD)key);return ERROR_ACCESS_DENIED; }
static BOOL WINAPI Counter(LARGE_INTEGER *p)
{
    if(++g_qpcCalls>500) Fail("Outer loop did not leave performance-counter wait");
    if(g_started) g_counter+=g_increment;
    else g_counter+=g_frequency/20;
    p->QuadPart=g_counter;Event(120);Event(p->LowPart);Event(p->HighPart);return 1;
}
void __fastcall SetNetworkTimeout(DWORD rate) { Event(130);Event(rate); }
void StartPerformanceTimer(void)
{
    Event(140);g_started=1;
    if(g_side) { g_liRaceClockOrigin.QuadPart=g_counter;g_nRaceTickCount=1; }
    else { *(__int64 *)(g_retail+0x82b60)=g_counter;*(int *)(g_retail+0x82b6c)=1; }
}
int __fastcall StepRaceFrame(int ticks)
{
    int skip;
    RequireActive();Event(150);Event(ticks);++g_frame;
    skip=(g_case>>3)&1 ? ((g_frame%3)!=0) : 0;
    if(g_side) { g_bSuppressFramesCatchUp=(BYTE)skip;g_dwFrameCounter+=ticks;g_dwNetRemoteFrame+=(g_case%3)*2; }
    else { g_retail[0xc5cd1]=(BYTE)skip;*(DWORD *)(g_retail+0xb7ecc)+=ticks;*(DWORD *)(g_retail+0xc3990)+=(g_case%3)*2; }
    return g_frame==6 ? 0x80 : 0;
}
void AnnounceRaceExit(void)
{
    Event(160);
    if(g_side) g_nNetworkTransport=(g_case&4)?388:387;
    else *(int *)(g_retail+0x6c4cc)=(g_case&4)?388:387;
}
void CALLBACK AnimatePaletteFade(UINT a,UINT b,DWORD c,DWORD d,DWORD e) { Fail("Fade callback should be intercepted"); }
void CALLBACK AnimatePaletteFadeOut(UINT a,UINT b,DWORD c,DWORD d,DWORD e) { Fail("Fade callback should be intercepted"); }
void __fastcall RunPaletteFade(LPTIMECALLBACK f)
{
    if(f==(g_side?AnimatePaletteFade:(LPTIMECALLBACK)(g_retail+0x15d90))) Event(170);
    else if(f==(g_side?AnimatePaletteFadeOut:(LPTIMECALLBACK)(g_retail+0x15e90))) Event(180);
    else Fail("Wrong fade callback");
}
static HRESULT WINAPI Palette(IDirectDrawPalette *p,DWORD flags,DWORD first,DWORD count,PALETTEENTRY *entries)
{
    if(p!=&g_palette || flags || first || count!=256) Fail("Outer palette arguments differ");
    if(entries==(g_side?RACE_DIM_PALETTE:(PALETTEENTRY *)(g_retail+0xb8030))) Event(190);
    else if(entries==(g_side?g_aBlackPalette:(PALETTEENTRY *)(g_retail+0x82760))) {
        BYTE blank[1024];memset(blank,0,sizeof(blank));if(memcmp(entries,blank,sizeof(blank))) Fail("Exit palette is not black");Event(200);
    } else Fail("Unexpected palette pointer");
    return 0;
}
static void Cases(void)
{
    int i;
    for(g_case=0;g_case<1024;++g_case) {
        for(g_side=0;g_side<2;++g_side) {
            g_count=g_message=g_frame=g_qpcCalls=g_started=0;memset(g_trace[g_side],0,sizeof(g_trace[0]));
            g_bHasJoinedNetwork=(BYTE)(g_case&1);g_bIsNetworkHost=(BYTE)(g_case&2);
            g_frequency=g_bIsNetworkHost?60000:((g_case&16)?((__int64)1<<33)+60000:60000);
            g_liPerfFrequency.QuadPart=g_frequency;
            g_counter=0xfffffe00UL;g_increment=g_frequency/60*(1+g_case%50)/3;
            g_dwSavedNetworkTimeout=g_case+1;g_bSuppressFramesCatchUp=(BYTE)(g_case&8);g_bSkipRaceFades=(BYTE)((g_case>>5)&1);
            g_bLinkLatencyFrames=(BYTE)(g_case%5);g_abLocalPlayer[0]=(BYTE)(g_case%256);
            g_dwRaceLoopActive=0;g_dwFrameCounter=300;g_dwNetRemoteFrame=300+(g_case%3-1)*5;g_nNetworkTransport=123;
            memset(g_szHudRaceMessage,0x5a,sizeof(g_szHudRaceMessage));
            *(__int64 *)(g_retail+0x753e8)=g_liPerfFrequency.QuadPart;
            *(DWORD *)(g_retail+0x82758)=g_dwSavedNetworkTimeout;g_retail[0x82b68]=g_bSkipRaceFades;g_retail[0xc5cd1]=g_bSuppressFramesCatchUp;
            g_retail[0xc5b00]=g_bHasJoinedNetwork;g_retail[0xc5af9]=g_bIsNetworkHost;g_retail[0x6ddd8]=g_bLinkLatencyFrames;
            g_retail[0xb8a10]=g_abLocalPlayer[0];*(DWORD *)(g_retail+0x66680)=g_dwRaceLoopActive;
            *(DWORD *)(g_retail+0xb7ecc)=g_dwFrameCounter;*(DWORD *)(g_retail+0xc3990)=g_dwNetRemoteFrame;
            *(int *)(g_retail+0x6c4cc)=g_nNetworkTransport;*(IDirectDrawPalette **)(g_retail+0x75424)=g_pScreenPalette;
            memcpy(g_retail+0xc5bd0,g_szHudRaceMessage,sizeof(g_szHudRaceMessage));
            if(g_side) RunGameLoop();else ((void (*)(void))(g_retail+0x163d0))();
            g_sizes[g_side]=g_count;g_state[g_side][0]=RaceActive();
            g_state[g_side][1]=g_side?g_nRaceTickCount:*(int *)(g_retail+0x82b6c);
            g_state[g_side][2]=g_side?g_bSkipRaceFades:g_retail[0x82b68];
            g_state[g_side][3]=g_side?g_bSuppressFramesCatchUp:g_retail[0xc5cd1];
            g_state[g_side][4]=g_side?g_nNetworkTransport:*(int *)(g_retail+0x6c4cc);
        }
        if(g_sizes[0]!=g_sizes[1] || memcmp(g_state[0],g_state[1],sizeof(g_state[0])) || memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))) {
            fprintf(stderr,"Outer loop case=%d counts=%d/%d\n",g_case,g_sizes[0],g_sizes[1]);
            for(i=0;i<g_sizes[0] || i<g_sizes[1];++i) fprintf(stderr,"event %d: %d/%d%s\n",i,g_trace[0][i],g_trace[1][i],g_trace[0][i]==g_trace[1][i]?"":" DIFFERENT");
            Fail("Outer race loop differs");
        }
        ++g_tests;
    }
}
int main(int argc,char **argv)
{
    if(argc!=2) Fail("Usage: RACERUNPROBE retail.exe");g_retail=MapRetail(argv[1]);
    g_vtable[6]=Palette;g_palette.lpVtbl=(IDirectDrawPaletteVtbl *)g_vtable;g_pScreenPalette=&g_palette;
    Patch(0x00416310,LoadDashBackground);Patch(0x00442dd0,InitializeGameTimer);Patch(0x0044b2e0,ProcessGameFrame);
    Patch(0x004439f0,RenderGameScreen);Patch(0x00435da0,InitializeRaceAudio);Patch(0x004309f0,ClearRiderSlot);
    Patch(0x0043b270,SetNetworkTimeout);Patch(0x004163b0,StartPerformanceTimer);Patch(0x00442e10,StepRaceFrame);
    Patch(0x00430e00,AnnounceRaceExit);Patch(0x00415f70,RunPaletteFade);
    Import("GetMessageA",Message);Import("PostQuitMessage",Quit);Import("TranslateMessage",Translate);
    Import("DispatchMessageA",Dispatch);Import("RegFlushKey",Flush);Import("QueryPerformanceCounter",Counter);
    Cases();printf("Outer race loop: %d paired retail/C cases passed\n",g_tests);return 0;
}
