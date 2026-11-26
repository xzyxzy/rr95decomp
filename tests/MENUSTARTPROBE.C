#include "RETAIL.H"
#include "../src/MENUINPUT.H"

DWORD g_dwGameMode;
BYTE g_abLocalPlayer[32];
char g_abRaceSelection[2];
#include "../src/RACESELECT.H"
void *g_pBackBuffer;
BYTE g_bUnsavedChanges;
HWND g_dwMainWindow;
HRGN g_hSplashScrollTextClipRegion;
char *g_szSplashScrollStringBuffer, **g_pSplashScrollStringTable;
DWORD __fastcall AdvanceLevelOrGetModeScreen(MenuControl *);
DWORD __fastcall CloseSplashScreen(MenuControl *);
void __fastcall ChangeGameMode(int);
int __fastcall OnThrashModeSelected(MenuControl *);
int __fastcall OnBigGameModeSelected(MenuControl *);
int __fastcall OnCourseSelected(MenuControl *);
// MENU.obj's character-selection functions need these; no case reaches them.
BYTE g_bHasJoinedNetwork, g_bIsNetworkHost, g_abBikeTypeTable[1];
WORD g_awStartingCash[9];
int g_dwPendingNextScreen;
char g_szDebugMsgBuffer[80], g_szEgoDebugFormat[1], g_szLevelBikeDebugFormat[1];
MenuControl g_schmoozeControls[1];
char __fastcall CharacterToRacerIndex(char n) { (void)n;Fail("Unexpected character lookup");return 0; }
void __fastcall CloseDialogSession(int n) { (void)n;Fail("Unexpected dialog close"); }



static BYTE *g_retail;
static int g_side, g_variant;
static MenuControl g_control;
static DWORD g_trace[2][16][5], g_count[2], g_state[2][16];
static char g_art[]="Postcard/City";

#define ACTIVE(t,s,a) (*(t *)(g_side ? (void *)&(s) : (void *)(g_retail+(a)-0x400000)))
static DWORD *Log(DWORD event)
{
    DWORD *p=g_trace[g_side][g_count[g_side]++];
    p[0]=event;return p;
}
void InitializeRacerSpecs(void)
{
    DWORD *p=Log(1);
    BYTE *flags=g_side?g_abLocalPlayer:g_retail+0xb8a10;
    p[1]=ACTIVE(DWORD,g_dwGameMode,0x4753b0);
    p[2]=flags[1]|(flags[2]<<8)|(flags[3]<<16);
    p[3]=(BYTE)ACTIVE(char,g_bSelectedRacerIndex,0x467a6c);
    if(g_variant&1) flags[4]=0x91;
}
void __fastcall SetGameMode(int mode)
{
    DWORD *p=Log(2);p[1]=mode;
    ACTIVE(DWORD,g_dwGameMode,0x4753b0)=mode;
    if(g_variant&2) g_control.nNextScreen=-12345;
}
void __fastcall CreateRiderDataPacket(int recipient,DWORD client)
{
    DWORD *p=Log(3);p[1]=recipient;p[2]=client;
    p[3]=(g_side?g_abLocalPlayer:g_retail+0xb8a10)[5];
}
void __fastcall ResetRaceResults(int course)
{
    Log(4)[1]=course;
    if(g_variant&4) ACTIVE(DWORD,g_dwGameMode,0x4753b0)=1;
}
int __fastcall PlayVideoClip(const char *s,int mode,int flags)
{
    DWORD *p=Log(5);if(strcmp(s,"Start")) Fail("Wrong video name");
    p[1]=mode;p[2]=flags;
    if(g_variant&8) ACTIVE(DWORD,g_dwGameMode,0x4753b0)=2;
    return 97;
}
char *__fastcall GetSceneName(int screen,const MenuControl *control)
{
    DWORD *p=Log(6);p[1]=screen;p[2]=control==&g_control;
    ACTIVE(void *,g_pBackBuffer,0x4753f8)=(void *)0x5678;
    return g_art;
}
void __fastcall RestoreBackBuffer(const char *s,void *surface)
{
    DWORD *p=Log(7);p[1]=s==g_art;p[2]=(DWORD)surface;
}
int __fastcall InitializeDialogState(MenuControl *control)
{
    DWORD *p=Log(8);p[1]=control==&g_control;
    ACTIVE(DWORD,g_dwGameMode,0x4753b0)=17;
    return 99;
}
static BOOL WINAPI TestKillTimer(HWND h,UINT timer)
{
    DWORD *p=Log(9);p[1]=(DWORD)h;p[2]=timer;return 1;
}
static BOOL WINAPI TestDeleteObject(HGDIOBJ h)
{
    Log(10)[1]=(DWORD)h;return 1;
}
void __cdecl free(void *p)
{
    if(g_retail) Log(11)[1]=(DWORD)p;
}
static int WINAPI TestShowCursor(BOOL show)
{
    Log(12)[1]=show;return 42;
}
static void Patch(DWORD address,void *pfn)
{
    BYTE *p=g_retail+address-0x400000;
    p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)pfn-(DWORD)(p+5);
    FlushInstructionCache(GetCurrentProcess(),p,5);
}
int main(int argc,char **argv)
{
    int kind,mode,prior,variant,i,result;
    unsigned long cases=0;
    if(argc!=2) Fail("Usage: MENUSTARTPROBE retail.exe");
    g_retail=MapRetail(argv[1]);
    Patch(0x4078f0,InitializeRacerSpecs);Patch(0x444fb0,SetGameMode);
    Patch(0x4306e0,CreateRiderDataPacket);Patch(0x421430,ResetRaceResults);
    Patch(0x4023e0,PlayVideoClip);Patch(0x41dbc0,GetSceneName);Patch(0x41e540,RestoreBackBuffer);
    Patch(0x430140,InitializeDialogState);Patch(0x455d90,free);
    *(void **)(g_retail+0xca8ac)=TestKillTimer;HookImport("KillTimer",TestKillTimer);
    *(void **)(g_retail+0xca5e4)=TestDeleteObject;HookImport("DeleteObject",TestDeleteObject);
    *(void **)(g_retail+0xca914)=TestShowCursor;HookImport("ShowCursor",TestShowCursor);
    for(kind=0;kind<6;++kind) for(mode=0;mode<6;++mode)
    for(prior=0;prior<6;++prior) for(variant=0;variant<256;++variant) {
        g_variant=variant;
        memset(g_trace,0,sizeof(g_trace));memset(g_count,0,sizeof(g_count));
        for(g_side=0;g_side<2;++g_side) {
            memset(&g_control,0,sizeof(g_control));g_control.nNextScreen=variant*7919-1;
            for(i=0;i<32;++i) g_abLocalPlayer[i]=(BYTE)(variant*17+i);
            g_abLocalPlayer[1]=(BYTE)(variant&1);
            g_abLocalPlayer[2]=(BYTE)(variant/32);
            g_abLocalPlayer[3]=(BYTE)(variant%32);
            memcpy(g_retail+0xb8a10,g_abLocalPlayer,sizeof(g_abLocalPlayer));
            g_bUnsavedChanges=*(BYTE *)(g_retail+0x753ac)=0;
            g_dwMainWindow=*(HWND *)(g_retail+0x753dc)=(HWND)0x3456;
            g_hSplashScrollTextClipRegion=*(HRGN *)(g_retail+0x96c1c)=(HRGN)0x4567;
            g_szSplashScrollStringBuffer=*(char **)(g_retail+0x96c8c)=(char *)0x5678;
            g_pSplashScrollStringTable=*(char ***)(g_retail+0x96c88)=(char **)0x6789;
            g_dwGameMode=*(DWORD *)(g_retail+0x753b0)=prior;
            g_bSelectedRacerIndex=*(char *)(g_retail+0x67a6c)=(char)variant;
            g_pBackBuffer=*(void **)(g_retail+0x753f8)=(void *)0x1234;
            result=0;
            if(kind==0) {
                if(g_side) ChangeGameMode(mode);
                else ((void (__fastcall *)(int))(g_retail+0x45090))(mode);
            } else if(kind==1) result=g_side?OnThrashModeSelected(&g_control):
                ((int (__fastcall *)(MenuControl *))(g_retail+0x45070))(&g_control);
            else if(kind==2) result=g_side?OnBigGameModeSelected(&g_control):
                ((int (__fastcall *)(MenuControl *))(g_retail+0x450c0))(&g_control);
            else if(kind==3) result=g_side?OnCourseSelected(&g_control):
                ((int (__fastcall *)(MenuControl *))(g_retail+0x213c0))(&g_control);
            else if(kind==4) result=g_side?AdvanceLevelOrGetModeScreen(mode?&g_control:0):
                ((DWORD (__fastcall *)(MenuControl *))(g_retail+0x1f6d0))(mode?&g_control:0);
            else result=g_side?CloseSplashScreen(mode?&g_control:0):
                ((DWORD (__fastcall *)(MenuControl *))(g_retail+0x241e0))(mode?&g_control:0);
            memcpy(g_state[g_side],g_side?g_abLocalPlayer:g_retail+0xb8a10,32);
            g_state[g_side][8]=ACTIVE(DWORD,g_dwGameMode,0x4753b0);
            g_state[g_side][9]=(BYTE)ACTIVE(char,g_bSelectedRacerIndex,0x467a6c);
            g_state[g_side][10]=result;
            g_state[g_side][11]=(DWORD)ACTIVE(void *,g_pBackBuffer,0x4753f8);
            g_state[g_side][12]=ACTIVE(BYTE,g_bUnsavedChanges,0x4753ac);
            g_state[g_side][13]=(DWORD)ACTIVE(HRGN,g_hSplashScrollTextClipRegion,0x496c1c);
            g_state[g_side][14]=(DWORD)ACTIVE(char *,g_szSplashScrollStringBuffer,0x496c8c);
            g_state[g_side][15]=(DWORD)ACTIVE(char **,g_pSplashScrollStringTable,0x496c88);
        }
        if(memcmp(g_trace[0],g_trace[1],sizeof(g_trace[0]))||g_count[0]!=g_count[1]||
           memcmp(g_state[0],g_state[1],sizeof(g_state[0]))) {
            printf("Menu callback mismatch kind=%d mode=%d prior=%d variant=%d\n",kind,mode,prior,variant);
            Fail("Menu callback comparison failed");
        }
        ++cases;
    }
    printf("Menu mode/course callbacks: %lu paired cases passed\n",cases);
    return 0;
}
