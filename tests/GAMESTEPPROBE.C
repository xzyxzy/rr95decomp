#include "RETAIL.H"
#include "../src/RACEFADE.H"
#include "../src/RACEWIRE.H"

BYTE g_bSuppressFramesCatchUp, g_bRaceOver, g_bRaceMessageIsPinned;
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
struct Racer *g_pPlayerRacer;
int g_nRaceEndDelay, g_nCountdownRemaining;
DWORD g_dwInputMask, g_dwFrameCounter;
IDirectDrawPalette *g_pScreenPalette;
BYTE g_abFullBrightPalette[0x400];
int __fastcall StepRaceFrame(int);

static BYTE *g_retail, g_racer[0x32c];
static int g_side, g_tests, g_case, g_mode, g_count, g_position, g_messageCount;
static int g_hasRiders, g_activeRacers, g_dispatchExit, g_dispatchPause;
static int g_trace[2][256], g_sizes[2];
static MSG g_messages[4];
static void *g_vtable[7];
static IDirectDrawPalette g_palette;

static void Event(int value)
{
    if(g_count>=256) Fail("Game step trace overflow");
    g_trace[g_side][g_count++]=value;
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
    Fail("Game step import missing");
}
static BOOL WINAPI Peek(MSG *p,HWND h,UINT first,UINT last,UINT flags)
{
    if(h || first || last || flags!=PM_REMOVE) Fail("Peek arguments differ");
    Event(10);
    if(g_position==g_messageCount) return 0;
    *p=g_messages[g_position++];return 1;
}
static BOOL WINAPI Translate(const MSG *p)
{
    if(p->message==WM_QUIT) Fail("WM_QUIT was translated");
    Event(20);Event(p->message);return 1;
}
static LONG WINAPI Dispatch(const MSG *p)
{
    Event(30);Event(p->message);
    if(g_side) {
        if(g_dispatchExit) g_bRaceOver=0x80;
        if(g_dispatchPause) g_bSuppressFramesCatchUp=1;
    } else {
        if(g_dispatchExit) g_retail[0x753b4]=0x80;
        if(g_dispatchPause) g_retail[0xc5cd1]=1;
    }
    return 0;
}
char HaveAllClientsFinished(void) { Event(40);return (char)g_hasRiders; }
int CountActiveRacers(void) { Event(50);return g_activeRacers; }
DWORD PollInput(void) { Event(60);return 0xabcd1234UL; }
void __fastcall SendRacerInput(BYTE *p) { if(p!=g_racer) Fail("Leave racer differs");Event(70); }
void ServiceRaceAudio(void) { Event(80); }
void __fastcall ProcessGameFrame(int ticks) { Event(90);Event(ticks); }
static HRESULT WINAPI Palette(IDirectDrawPalette *p,DWORD flags,DWORD first,DWORD count,PALETTEENTRY *entries)
{
    if(p!=&g_palette || flags || first || count!=256 || entries!=(g_side?RACE_FULL_PALETTE:(PALETTEENTRY *)(g_retail+0xb8490))) Fail("Countdown palette differs");
    Event(100);return 0;
}
static void RunCases(void)
{
    static int values[]={-1,0,1,2,20,21,59,60,61,299,300,301,0x7fffffff,(int)0x80000000};
    int ticks,delay,countdown,net,result[2],state[2][6];
    for(g_mode=0;g_mode<16;++g_mode) for(g_case=0;g_case<196;++g_case) for(net=0;net<4;++net) {
        ticks=values[g_case%14];delay=values[g_case/14];countdown=values[(g_case+g_mode)%14];
        for(g_side=0;g_side<2;++g_side) {
            g_count=g_position=0;memset(g_trace[g_side],0,sizeof(g_trace[0]));
            g_messageCount=g_mode&3;memset(g_messages,0,sizeof(g_messages));
            g_messages[0].message=(g_mode&4)?WM_QUIT:WM_KEYDOWN;
            g_messages[1].message=WM_TIMER;g_messages[2].message=WM_KEYUP;
            g_dispatchExit=(g_mode==7);g_dispatchPause=(g_mode==9);
            g_hasRiders=(g_case&1)?0x80:0;g_activeRacers=g_case%3;
            g_bSuppressFramesCatchUp=0x77;g_bRaceOver=(g_mode==15)?0xff:0;g_bRaceMessageIsPinned=0x88;
            g_nRaceEndDelay=delay;g_nCountdownRemaining=countdown;g_dwInputMask=0x56781234;
            g_bIsNetworkHost=(net&1)?0x80:0;g_bHasJoinedNetwork=(net&2)?0x40:0;
            g_dwFrameCounter=values[(g_case+3)%14];g_pPlayerRacer=(struct Racer *)g_racer;
            g_retail[0xc5cd1]=g_bSuppressFramesCatchUp;g_retail[0x753b4]=g_bRaceOver;g_retail[0xc5ba1]=g_bRaceMessageIsPinned;
            *(int *)(g_retail+0x753c4)=delay;*(int *)(g_retail+0x753c0)=countdown;
            *(DWORD *)(g_retail+0xb7ed0)=g_dwInputMask;*(DWORD *)(g_retail+0xb7ecc)=g_dwFrameCounter;
            g_retail[0xc5af9]=g_bIsNetworkHost;g_retail[0xc5b00]=g_bHasJoinedNetwork;
            *(BYTE **)(g_retail+0x642d8)=(BYTE *)g_pPlayerRacer;*(IDirectDrawPalette **)(g_retail+0x75424)=g_pScreenPalette;
            result[g_side]=g_side?StepRaceFrame(ticks):((int (__fastcall *)(int))(g_retail+0x42e10))(ticks);
            state[g_side][0]=g_side?g_bSuppressFramesCatchUp:g_retail[0xc5cd1];
            state[g_side][1]=g_side?g_bRaceOver:g_retail[0x753b4];
            state[g_side][2]=g_side?g_bRaceMessageIsPinned:g_retail[0xc5ba1];
            state[g_side][3]=g_side?g_nRaceEndDelay:*(int *)(g_retail+0x753c4);
            state[g_side][4]=g_side?g_nCountdownRemaining:*(int *)(g_retail+0x753c0);
            state[g_side][5]=g_side?g_dwInputMask:*(DWORD *)(g_retail+0xb7ed0);
            g_sizes[g_side]=g_count;
        }
        if(result[0]!=result[1] || memcmp(state[0],state[1],sizeof(state[0])) || g_sizes[0]!=g_sizes[1] || memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))) {
            fprintf(stderr,"Game step mode=%d case=%d net=%d return=%d/%d\n",g_mode,g_case,net,result[0],result[1]);
            Fail("Game step differs");
        }
        ++g_tests;
    }
}
int main(int argc,char **argv)
{
    if(argc!=2) Fail("Usage: GAMESTEPPROBE retail.exe");g_retail=MapRetail(argv[1]);
    g_vtable[6]=Palette;g_palette.lpVtbl=(IDirectDrawPaletteVtbl *)g_vtable;g_pScreenPalette=&g_palette;
    Patch(0x0042fbd0,HaveAllClientsFinished);Patch(0x00431870,CountActiveRacers);Patch(0x0044f800,PollInput);
    Patch(0x004403a0,SendRacerInput);Patch(0x00434980,ServiceRaceAudio);Patch(0x0044b2e0,ProcessGameFrame);
    Import("PeekMessageA",Peek);Import("TranslateMessage",Translate);Import("DispatchMessageA",Dispatch);
    RunCases();printf("Game main iteration: %d paired retail/C cases passed\n",g_tests);return 0;
}
