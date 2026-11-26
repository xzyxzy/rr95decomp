#include "RETAIL.H"
#include "../src/RACEFADE.H"
#include "../src/SOUND.H"
#include <stdarg.h>

int __cdecl PauseGameLoop(int, const char *, ...);
extern HWND g_dwMainWindow; // GAMEFREE.C; seed the same mock handle in main.
int g_nCountdownRemaining;
signed char g_bMiniDash;
BYTE g_bSnapshotRequest;
char g_szHudRaceMessage[256];
BYTE g_abHalfBrightPalette[0x400], g_abFullBrightPalette[0x400];
SoundStreamTable g_SoundEffectTable;
IDirectDrawPalette *g_pScreenPalette;
extern BYTE g_bGamePaused, g_bSuppressFramesCatchUp;

#define R(a) (g_retail+(a)-0x400000)
#define ACTIVE(t,s,a) (*(t *)(g_isRetail?(void *)R(a):(void *)&s))
typedef struct Event { int kind; DWORD args[5]; } Event;
typedef struct Outcome { DWORD count, result; Event events[96]; char text[256]; BYTE paused, skip, screenshot, dash; } Outcome;
static BYTE *g_retail;
static int g_isRetail, g_peek, g_render, g_buttons, g_joyResult, g_mutate;
static unsigned g_cases;
static MSG g_messages[12];
static int g_messageCount, g_next;
static Outcome g_out,g_expected;
static void *g_vtable[7];
static IDirectDrawPalette g_palette;
static Event *Log(int k) { Event *e;if(g_out.count==96)Fail("event overflow");e=&g_out.events[g_out.count++];e->kind=k;return e; }
static void Patch(DWORD a,void *fn) { BYTE *p=R(a);p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)fn-(DWORD)(p+5); }
void PauseMidiStream(void) { Log(1); }
void ResumeMidiStream(void) { Log(2); }
void PauseAudioStreams(void) { Log(3); }
void ResumeAudioStreams(void) { Log(4); }
void __fastcall CaptureJoystick(HWND h,UINT id) { Event *e=Log(5);e->args[0]=(DWORD)h;e->args[1]=id; }
void __fastcall ReleaseJoystick(UINT id) { Log(6)->args[0]=id; }
void RenderGameScreen(void)
{
    Log(7)->args[0]=ACTIVE(BYTE,g_bGamePaused,0x4753b8);
    if(++g_render>8)Fail("pause did not exit");
    if(g_mutate) {
        ACTIVE(int,g_nCountdownRemaining,0x4753c0)=0;
        ACTIVE(BYTE,g_SoundEffectTable.bMidiLoaded,0x4c4174)^=1;
    }
}
static HRESULT WINAPI Palette(IDirectDrawPalette *p,DWORD flags,DWORD start,DWORD count,PALETTEENTRY *entries)
{
    Event *e=Log(8);e->args[0]=p==&g_palette;e->args[1]=flags;e->args[2]=start;e->args[3]=count;
    e->args[4]=(BYTE *)entries==(g_isRetail?R(0x4b8030):g_abHalfBrightPalette)?1:(BYTE *)entries==(g_isRetail?R(0x4b8490):g_abFullBrightPalette)?2:0;return 0;
}
static BOOL WINAPI Peek(MSG *m,HWND h,UINT first,UINT last,UINT flags)
{
    Event *e=Log(9);e->args[0]=(DWORD)h;e->args[1]=first;e->args[2]=last;e->args[3]=flags;
    if(++g_peek==1)return 0;
    if(g_next==g_messageCount)Fail("test message sequence exhausted");
    *m=g_messages[g_next++];return 1;
}
static MMRESULT WINAPI Joy(UINT id,JOYINFOEX *j)
{
    Event *e=Log(10);e->args[0]=id;e->args[1]=j->dwSize;e->args[2]=j->dwFlags;
    j->dwButtons=g_buttons;return g_joyResult;
}
static void Add(UINT msg,WPARAM key) { MSG *m=&g_messages[g_messageCount++];memset(m,0,sizeof(*m));m->message=msg;m->wParam=key; }
static void Check(unsigned seed)
{
    int mode,choice=(seed&1)?1:0;
    for(mode=1;mode>=0;--mode) {
        unsigned stage;
        g_isRetail=mode;memset(&g_out,0,sizeof(g_out));g_peek=g_render=g_next=g_messageCount=0;
        g_mutate=(seed>>7)&1;g_buttons=(seed>>4)&3;g_joyResult=(seed>>6)&1;
        memset(g_szHudRaceMessage,0x55,sizeof(g_szHudRaceMessage));memcpy(R(0x4c5bd0),g_szHudRaceMessage,sizeof(g_szHudRaceMessage));
        g_nCountdownRemaining=seed&2?120:0;*(int *)R(0x4753c0)=g_nCountdownRemaining;
        g_bMiniDash=(signed char)(seed>>8);*(signed char *)R(0x467a98)=g_bMiniDash;
        g_SoundEffectTable.bMidiLoaded=(seed>>2)&1;*R(0x4c4174)=g_SoundEffectTable.bMidiLoaded;
        g_bSnapshotRequest=g_bGamePaused=g_bSuppressFramesCatchUp=0;*R(0x4c5ba0)=*R(0x4753b8)=*R(0x4c5cd1)=0;
        *(HWND *)R(0x4753dc)=g_dwMainWindow;g_pScreenPalette=&g_palette;*(IDirectDrawPalette **)R(0x475424)=&g_palette;
        Add(WM_PAINT,0);Add(WM_QUIT,0);Add(WM_KEYDOWN,VK_ESCAPE);
        for(stage=0;stage<((seed>>3)&3);++stage)Add(WM_KEYUP,VK_F10);
        Add(WM_SYSKEYUP,VK_SNAPSHOT);Add(WM_TIMER,7);
        Add(seed&8?WM_SYSKEYUP:WM_KEYUP,seed&4?VK_ESCAPE:'A');
        g_out.result=(mode?(int (__cdecl *)(int,const char *,...))R(0x4431d0):PauseGameLoop)(choice,"%s %d %08x","pause",-123,seed);
        memcpy(g_out.text,mode?R(0x4c5bd0):g_szHudRaceMessage,sizeof(g_out.text));
        g_out.paused=ACTIVE(BYTE,g_bGamePaused,0x4753b8);g_out.skip=ACTIVE(BYTE,g_bSuppressFramesCatchUp,0x4c5cd1);
        g_out.screenshot=ACTIVE(BYTE,g_bSnapshotRequest,0x4c5ba0);g_out.dash=ACTIVE(BYTE,g_bMiniDash,0x467a98);
        if(mode)g_expected=g_out;
        else if(memcmp(&g_expected,&g_out,sizeof(g_out))) {fprintf(stderr,"pause mismatch seed=%u result=%u/%u events=%u/%u\n",seed,g_expected.result,g_out.result,g_expected.count,g_out.count);exit(1);}
    }
    ++g_cases;
}
int main(int argc,char **argv)
{
    unsigned i;
    if(argc!=2)Fail("usage: PAUSEPROBE retail.exe");g_retail=MapRetail(argv[1]);
    g_dwMainWindow=(HWND)0x1234;
    g_vtable[6]=Palette;g_palette.lpVtbl=(IDirectDrawPaletteVtbl *)g_vtable;
    Patch(0x457bc0,vsprintf);Patch(0x433d70,PauseMidiStream);Patch(0x433da0,ResumeMidiStream);
    Patch(0x436260,PauseAudioStreams);Patch(0x4362a0,ResumeAudioStreams);
    Patch(0x41f430,CaptureJoystick);Patch(0x41f470,ReleaseJoystick);Patch(0x4439f0,RenderGameScreen);
    *(void **)R(0x4ca874)=Peek;HookImport("PeekMessageA",Peek);
    *(void **)R(0x4ca92c)=Joy;HookImport("joyGetPosEx",Joy);
    for(i=0;i<65536;++i)Check(i);
    printf("%u pause-loop pairs passed\n",g_cases);VirtualFree(g_retail,0,MEM_RELEASE);return 0;
}
