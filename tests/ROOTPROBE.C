#include "RETAIL.H"
#include "../src/SCREENFLOW.H"
#include "../src/UIRENDER.H"
#include "../src/RACEFADE.H"
#include <stdarg.h>

LRESULT CALLBACK RashRootWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK KeyboardHookProc(int, WPARAM, LPARAM);
int g_nRestroomControlCount = 13, g_nJukeboxControlCount = 9;
int g_nCountdownStart, g_nCountdownRemaining, g_nGameRaceState, g_dwPendingNextScreen;
DWORD g_dwGameMode, g_dwFlatPolygonMask;
BYTE g_bOpponentList, g_bDemoMode, g_bRefreshingDialogFocus, g_bLoadingFinishedFlags, g_bDirtyScreenFlags;
BYTE g_bRaceMessageIsPinned, g_bSkipJoystickButtonsUp, g_bHasJoinedNetwork, g_bIsNetworkHost;
signed char g_bMiniDash, g_bChatState;
char g_szChatDraftText[60], g_szHudRaceMessage[256], g_szDlgMessage[128], g_szChatLog[512];
char g_szDynamicText[260], g_szEmptyTimeText[16], *g_pVersionString = "test version";
char g_szFontWingdings[] = "Wingdings", g_szFontArial[] = "Arial", g_szFontBadloc[] = "Badloc";
HWND g_hPopupMessageWindow, g_dwHudWindow, g_dwTrackNameWindow;
HRGN g_hPaintUpdateRegion;
HFONT g_hFontPopupMessageLarge, g_pFontPrimary, g_pFontItemBold, g_hFontQualifiedStamp;
HFONT g_hFontSchmoozeText, g_hFontAltText, g_hFontControlText, g_pFontHeader, g_pFontSmallArial, g_pFontShadow;
int g_dwCurrentScreen;
MenuScreenState g_aMenuScreens[36];
MenuControl g_trackPickerControls[6], g_LoadingControl;
MenuControl *g_pFocusedDialogItem, *g_apDialogControls[26];
HWND g_ahDlgWindows[26], g_hMousePressedWindow;
POINT g_LastCursorScreenPos;
IDirectDrawSurface *g_pBackBuffer;
char g_szTextInputBuffer[82];
char **g_pLocaleStrings;
extern int g_nInputControlCount, g_nMenuJoyRepeatX, g_nMenuJoyRepeatY, g_nAttractCourse;
extern int g_nManoControlCount, g_nQuickChatControlCount, g_nGraphicsControlCount;
extern signed char g_bOpponentListScroll;
extern BYTE g_bReshowDialogOnPaint, g_bAttractRaceTurn, g_bChatEntryActive, g_bChatEscapeConsumed;
extern char *g_pChatCursor;
extern BYTE g_bCtrlHeld, g_bAltHeld, g_bRaceShiftHeld, g_bSnapshotRequest;
extern HHOOK g_hAltTabKeyboardHook;
extern HWND g_hJoyPressedWindow, g_hActiveDialog;

#define R(a) (g_retail + (a) - 0x400000)
#define ACTIVE(t,s,a) (*(t *)(g_isRetail ? (void *)R(a) : (void *)&s))


typedef struct Binding { DWORD address; void *p; DWORD size; } Binding;
#define B(a,s) {a, &(s), sizeof(s)}
static Binding g_bindings[] = {
    B(0x465fb0,g_nInputControlCount), B(0x467a98,g_bMiniDash), B(0x46a390,g_aMenuScreens),
    B(0x46a660,g_dwCurrentScreen), B(0x46afc0,g_szEmptyTimeText), B(0x46afdc,g_bOpponentListScroll),
    B(0x46afe0,g_bReshowDialogOnPaint), B(0x46afe4,g_nMenuJoyRepeatX), B(0x46afe8,g_nMenuJoyRepeatY),
    B(0x46afec,g_bAttractRaceTurn), B(0x46aff0,g_nAttractCourse), B(0x46aff4,g_pChatCursor),
    B(0x46aff8,g_bChatEntryActive), B(0x46affc,g_bChatEscapeConsumed),
    B(0x46ca88,g_nManoControlCount), B(0x46ce80,g_nQuickChatControlCount),
    B(0x474668,g_nRestroomControlCount), B(0x47466c,g_nJukeboxControlCount), B(0x474670,g_nGraphicsControlCount),
    B(0x474f48,g_bChatState), B(0x4753a8,g_bOpponentList), B(0x4753b0,g_dwGameMode),
    B(0x4753bc,g_nCountdownStart), B(0x4753c0,g_nCountdownRemaining), B(0x4753c8,g_bDemoMode),
    B(0x4753f8,g_pBackBuffer), B(0x475648,g_dwFlatPolygonMask), B(0x476d0c,g_pVersionString),
    B(0x496008,g_bCtrlHeld), B(0x49600c,g_hFontPopupMessageLarge), B(0x496010,g_dwTrackNameWindow),
    B(0x496018,g_pFontPrimary), B(0x49601c,g_pFontItemBold), B(0x496028,g_ahDlgWindows),
    B(0x496090,g_dwHudWindow), B(0x496094,g_hPaintUpdateRegion), B(0x496098,g_bAltHeld),
    B(0x496120,g_LastCursorScreenPos), B(0x496128,g_bRefreshingDialogFocus), B(0x49612c,g_hAltTabKeyboardHook), B(0x496130,g_bDirtyScreenFlags),
    B(0x4961d8,g_hJoyPressedWindow), B(0x4961dc,g_pFontShadow), B(0x4961e0,g_pFontHeader),
    B(0x4961e4,g_hFontSchmoozeText), B(0x4961e8,g_hFontAltText), B(0x4961ec,g_hFontQualifiedStamp),
    B(0x4961f8,g_pFocusedDialogItem), B(0x4961fc,g_hFontControlText), B(0x496204,g_pFontSmallArial),
    B(0x496a08,g_bRaceShiftHeld), B(0x496a0c,g_bLoadingFinishedFlags), B(0x496a10,g_hMousePressedWindow),
    B(0x496a18,g_szDynamicText), B(0x496c20,g_apDialogControls), B(0x496c90,g_hPopupMessageWindow),
    B(0x49705c,g_dwPendingNextScreen), B(0x4b8430,g_szTextInputBuffer), B(0x4ba17c,g_hActiveDialog),
    B(0x4c5840,g_szDlgMessage), B(0x4c58c0,g_szChatLog),
    B(0x4c5af9,g_bIsNetworkHost), B(0x4c5b00,g_bHasJoinedNetwork), B(0x4c5b10,g_szChatDraftText),
    B(0x4c5ba0,g_bSnapshotRequest), B(0x4c5ba1,g_bRaceMessageIsPinned), B(0x4c5ba3,g_bSkipJoystickButtonsUp),
    B(0x4c5bd0,g_szHudRaceMessage), B(0x4c5d7c,g_nGameRaceState),
    B(0x4691a0,g_trackPickerControls), B(0x469ec0,g_LoadingControl)
};
#undef B

typedef struct Event { DWORD kind, args[14]; char text[160]; } Event;
typedef struct Outcome { DWORD result, count; Event events[128]; BYTE state[6000]; DWORD strings[4]; } Outcome;
static BYTE *g_retail;
static int g_isRetail, g_config, g_pause, g_rand;
static DWORD g_cases;
static Outcome g_out, g_expected;
static char *g_strings[1024], g_text[1024][32];
static Event *Log(DWORD kind) { Event *e; if(g_out.count==128) Fail("event overflow"); e=&g_out.events[g_out.count++]; e->kind=kind; return e; }
static DWORD Norm(DWORD v)
{
    unsigned i;
    if(v>=(DWORD)g_retail && v<(DWORD)g_retail+0x100000) return v-(DWORD)g_retail+0x400000;
    for(i=0;i<sizeof(g_bindings)/sizeof(g_bindings[0]);++i)
        if(v>=(DWORD)g_bindings[i].p && v<(DWORD)g_bindings[i].p+g_bindings[i].size)
            return v-(DWORD)g_bindings[i].p+g_bindings[i].address;
    if(v==(DWORD)KeyboardHookProc) return 0x423260;
    return v;
}
static void *Ptr(void *p,DWORD a) { return g_isRetail ? R(a) : p; }
static void Patch(DWORD a,void *fn) { BYTE *p=R(a);p[0]=0xe9;*(DWORD *)(p+1)=(DWORD)fn-(DWORD)(p+5); }
static void Import(DWORD a,const char *name,void *fn) { *(void **)R(a)=fn;HookImport(name,fn); }
static void Text(Event *e,const char *s) { strcpy(e->text,s?s:"<null>"); }

static LRESULT WINAPI Next(HHOOK h,int code,WPARAM w,LPARAM l)
{ Event *e=Log(1);e->args[0]=(DWORD)h;e->args[1]=code;e->args[2]=w;e->args[3]=l;return 0x76543210; }
static LRESULT WINAPI Def(HWND h,UINT m,WPARAM w,LPARAM l)
{ Event *e=Log(2);e->args[0]=(DWORD)h;e->args[1]=m;e->args[2]=Norm(w);e->args[3]=Norm(l);return m==WM_NCCREATE?1:0x11223344; }
static HWND WINAPI Create(DWORD ex,LPCSTR cls,LPCSTR title,DWORD style,int x,int y,int w,int h,HWND parent,HMENU menu,HINSTANCE inst,LPVOID p)
{ Event *e=Log(3);e->args[0]=ex;e->args[1]=style;e->args[2]=x;e->args[3]=y;e->args[4]=w;e->args[5]=h;e->args[6]=(DWORD)parent;e->args[7]=(DWORD)menu;e->args[8]=(DWORD)inst;e->args[9]=(DWORD)p;e->args[10]=(DWORD)title;Text(e,cls);return (HWND)(0x1000+(DWORD)menu); }
static WORD WINAPI Word(HWND h,int offset,WORD value)
{ Event *e=Log(4);e->args[0]=(DWORD)h;e->args[1]=offset;e->args[2]=value;return 0; }
static HFONT WINAPI Font(int h,int w,int esc,int orient,int weight,DWORD italic,DWORD underline,DWORD strike,DWORD charset,DWORD out,DWORD clip,DWORD quality,DWORD pitch,LPCSTR face)
{ Event *e=Log(5);e->args[0]=h;e->args[1]=w;e->args[2]=esc;e->args[3]=orient;e->args[4]=weight;e->args[5]=italic;e->args[6]=underline;e->args[7]=strike;e->args[8]=charset;e->args[9]=out;e->args[10]=clip;e->args[11]=quality;e->args[12]=pitch;Text(e,face);return (HFONT)(0x2000+g_out.count); }
static HRGN WINAPI Region(int l,int t,int r,int b)
{ Event *e=Log(6);e->args[0]=l;e->args[1]=t;e->args[2]=r;e->args[3]=b;return (HRGN)0x3456; }
static HHOOK WINAPI Hook(int type,HOOKPROC fn,HINSTANCE inst,DWORD tid)
{ Event *e=Log(7);e->args[0]=type;e->args[1]=Norm((DWORD)fn);e->args[2]=(DWORD)inst;e->args[3]=tid;return (HHOOK)0x4567; }
static BOOL WINAPI Delete(HGDIOBJ h) { Log(8)->args[0]=(DWORD)h;return 1; }
static BOOL WINAPI Unhook(HHOOK h) { Log(9)->args[0]=(DWORD)h;return 1; }
static void WINAPI Quit(int code) { Log(10)->args[0]=code; }
static HWND WINAPI Focus(HWND h) { Log(11)->args[0]=(DWORD)h;return 0; }
static BOOL WINAPI Show(HWND h,int show) { Event *e=Log(12);e->args[0]=(DWORD)h;e->args[1]=show;return 1; }
static int WINAPI Cursor(BOOL show) { Log(13)->args[0]=show;return 0; }
static BOOL WINAPI Kill(HWND h,UINT timer) { Event *e=Log(14);e->args[0]=(DWORD)h;e->args[1]=timer;return 1; }
static BOOL WINAPI Position(POINT *p) { Log(15);p->x=321;p->y=-123;return 1; }
static BOOL WINAPI Post(HWND h,UINT m,WPARAM w,LPARAM l)
{ Event *e=Log(16);e->args[0]=(DWORD)h;e->args[1]=m;e->args[2]=w;e->args[3]=l;return 1; }
void __fastcall CaptureJoystick(HWND h,UINT id) { Event *e=Log(17);e->args[0]=(DWORD)h;e->args[1]=id; }
void __fastcall ReleaseJoystick(UINT id) { Log(18)->args[0]=id; }
void __fastcall SwitchScreen(int s) { Log(19)->args[0]=s; }
void __fastcall ResetRaceResults(int track) { Log(20)->args[0]=track; }
int __fastcall PlayVideoClip(const char *name,int n,int flags) { Event *e=Log(21);Text(e,name);e->args[0]=n;e->args[1]=flags;return 0; }
void AnimateSplashScreen(void) { Log(22); }
int __stdcall HandleMusicChangeMessage(int m,WPARAM w,LPARAM l) { Event *e=Log(23);e->args[0]=m;e->args[1]=Norm(w);e->args[2]=Norm(l);return g_config; }
int __cdecl PauseGameLoop(int choice,const char *format,...)
{ Event *e=Log(24);va_list args;e->args[0]=choice;va_start(args,format);vsprintf(e->text,format,args);va_end(args);return g_pause; }
void __fastcall SendRiderPacket(const char *s) { Text(Log(25),s); }
void __fastcall SelectRiderSlot(UINT slot) { Log(26)->args[0]=slot; }
void __fastcall DispatchKeyCommand(char key) { Log(27)->args[0]=(BYTE)key; }
void __fastcall HandleDialogCommand(MenuControl *p) { Log(28)->args[0]=Norm((DWORD)p); }
void __fastcall RenderDialogItem(MenuControl *a,MenuControl *b) { Event *e=Log(29);e->args[0]=Norm((DWORD)a);e->args[1]=Norm((DWORD)b); }
void __fastcall RefreshDialogFocus(HWND h) { Log(30)->args[0]=(DWORD)h; }
void __fastcall PaintDialogWindow(HWND h) { Log(31)->args[0]=(DWORD)h; }
void __fastcall RestoreBackBuffer(const char *s,IDirectDrawSurface *p) { Event *e=Log(32);Text(e,s);e->args[0]=(DWORD)p; }
char *__fastcall GetSceneName(int screen,const MenuControl *p) { Event *e=Log(33);e->args[0]=screen;e->args[1]=Norm((DWORD)p);e->args[2]=p->dwCtrlId;return "Postcard/Test"; }
static int Random(void) { Log(34);return g_rand; }

static void Setup(unsigned seed)
{
    unsigned i;
    for(i=0;i<sizeof(g_bindings)/sizeof(g_bindings[0]);++i) memset(g_bindings[i].p,0,g_bindings[i].size);
    for(i=0;i<1024;++i) { sprintf(g_text[i],"text-%u",i);g_strings[i]=g_text[i]; }
    strcpy(g_text[0x17c],"version: %s");
    memset(g_text[0x8f],'-',seed%13);g_text[0x8f][seed%13]=0;
    g_pLocaleStrings=g_strings;*(char ***)R(0x475378)=g_strings;
    g_nRestroomControlCount=13;g_nJukeboxControlCount=9;g_nInputControlCount=22;g_nGraphicsControlCount=8;g_nManoControlCount=6;g_nQuickChatControlCount=18;
    g_nCountdownStart=180;g_nCountdownRemaining=seed&1?0:180;
    g_dwGameMode=(seed>>1)%4;g_nGameRaceState=(seed>>3)%6;
    g_bHasJoinedNetwork=(seed>>6)&1;g_bIsNetworkHost=(seed>>7)&1;
    g_bRaceMessageIsPinned=(seed>>8)&1;g_bChatEscapeConsumed=(seed>>9)&1;
    g_bCtrlHeld=(seed>>10)&1;g_bAltHeld=g_bRaceShiftHeld=1;
    g_bMiniDash=(signed char)(seed>>11);g_bChatState=(signed char)(seed>>12);
    g_bOpponentList=seed&3;g_dwFlatPolygonMask=(seed>>2)%80;
    g_nMenuJoyRepeatX=(seed>>4)%9;g_nMenuJoyRepeatY=(seed>>8)%9;
    g_nAttractCourse=(seed>>6)%5;g_bAttractRaceTurn=(seed>>5)&1;g_bReshowDialogOnPaint=(seed>>7)&1;
    g_bRefreshingDialogFocus=(seed>>2)&1;g_bDirtyScreenFlags=(BYTE)(seed&1);g_bLoadingFinishedFlags=(BYTE)((seed>>1)&1);
    g_bSkipJoystickButtonsUp=(seed>>3)&1;g_hAltTabKeyboardHook=(HHOOK)0x4567;g_hActiveDialog=(HWND)0x5432;
    g_hJoyPressedWindow=(HWND)(seed&4?0x123:0x124);g_pBackBuffer=(IDirectDrawSurface *)0x5678;
    g_pVersionString="test version";memcpy(g_szEmptyTimeText,"------------",13);
    for(i=0;i<6;++i) { g_trackPickerControls[i].hWnd=(HWND)(0x123+i);g_trackPickerControls[i].dwCtrlId=0x10+i; }
    for(i=0;i<26;++i) g_apDialogControls[i]=(MenuControl *)Ptr(g_trackPickerControls,0x4691a0);
    g_pFocusedDialogItem=seed&2?(MenuControl *)Ptr(g_trackPickerControls,0x4691a0):0;
    for(i=0;i<sizeof(g_bindings)/sizeof(g_bindings[0]);++i) memcpy(R(g_bindings[i].address),g_bindings[i].p,g_bindings[i].size);
    g_config=(seed>>4)&1;g_pause=1+((seed>>5)&1);g_rand=(int)seed;
    memset(&g_out,0,sizeof(g_out));
}
static void Save(void)
{
    unsigned i,j,pos=0;
    for(i=0;i<sizeof(g_bindings)/sizeof(g_bindings[0]);++i) {
        Binding *b=g_bindings+i;
        if(pos+b->size>sizeof(g_out.state)) Fail("state overflow");
        memcpy(g_out.state+pos,g_isRetail?R(b->address):b->p,b->size);
        for(j=0;j+4<=b->size;j+=4) *(DWORD *)(g_out.state+pos+j)=Norm(*(DWORD *)(g_out.state+pos+j));
        pos+=b->size;
    }
    g_out.strings[0]=Norm((DWORD)g_strings[0xb8]);g_out.strings[1]=Norm((DWORD)g_strings[1]);
    g_out.strings[2]=Norm((DWORD)g_strings[0xef]);g_out.strings[3]=Norm((DWORD)g_strings[0x177]);
}
static void Check(unsigned seed,int screen,UINT msg,WPARAM w,LPARAM l,int chat)
{
    int mode;
    for(mode=1;mode>=0;--mode) {
        char *p;
        g_isRetail=mode;Setup(seed);
        ACTIVE(int,g_dwCurrentScreen,0x46a660)=screen;
        if(chat>=0) {
            p=Ptr(g_szChatDraftText,0x4c5b10);memset(p,'A',chat);p[chat]='|';p[chat+1<60?chat+1:59]=0;
            ACTIVE(char *,g_pChatCursor,0x46aff4)=p+chat;
            ACTIVE(BYTE,g_bChatEntryActive,0x46aff8)=1;
        }
        g_out.result=(mode?(WNDPROC)R(0x4232a0):RashRootWndProc)((HWND)0x456,msg,w,l);
        Save();
        if(mode) g_expected=g_out;
        else if(memcmp(&g_expected,&g_out,sizeof(g_out))) {
            unsigned i;
            fprintf(stderr,"root mismatch seed=%u screen=%d msg=%x w=%x l=%x chat=%d events=%u/%u result=%x/%x\n",seed,screen,msg,w,l,chat,g_expected.count,g_out.count,g_expected.result,g_out.result);
            for(i=0;i<sizeof(g_out);++i) if(((BYTE *)&g_expected)[i]!=((BYTE *)&g_out)[i]) {fprintf(stderr,"first differing byte %u: %02x/%02x\n",i,((BYTE *)&g_expected)[i],((BYTE *)&g_out)[i]);break;}
            exit(1);
        }
    }
    ++g_cases;
}
int main(int argc,char **argv)
{
    unsigned i,j,seed=0x127abc;
    UINT messages[]={WM_NCCREATE,WM_CREATE,WM_DESTROY,WM_SETFOCUS,WM_PAINT,WM_SYSCOMMAND,WM_TIMER,WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_RBUTTONDOWN,WM_MBUTTONDOWN,MM_JOY1MOVE,MM_JOY1BUTTONDOWN,MM_JOY1BUTTONUP,WM_USER,WM_CLOSE,0x999};
    if(argc!=2) Fail("usage: ROOTPROBE retail.exe");g_retail=MapRetail(argv[1]);
    Import(0x4ca8f0,"CallNextHookEx",Next);
    Import(0x4ca88c,"DefWindowProcA",Def);Import(0x4ca8a0,"CreateWindowExA",Create);
    Import(0x4ca8fc,"SetWindowWord",Word);Import(0x4ca5e8,"CreateFontA",Font);
    Import(0x4ca5ec,"CreateRectRgn",Region);Import(0x4ca8f8,"SetWindowsHookExA",Hook);
    Import(0x4ca5e4,"DeleteObject",Delete);Import(0x4ca8f4,"UnhookWindowsHookEx",Unhook);
    Import(0x4ca8b4,"PostQuitMessage",Quit);Import(0x4ca868,"SetFocus",Focus);
    Import(0x4ca82c,"ShowWindow",Show);Import(0x4ca914,"ShowCursor",Cursor);
    Import(0x4ca8ac,"KillTimer",Kill);Import(0x4ca858,"GetCursorPos",Position);Import(0x4ca884,"PostMessageA",Post);
    Patch(0x41f430,CaptureJoystick);Patch(0x41f470,ReleaseJoystick);Patch(0x421df0,SwitchScreen);
    Patch(0x421430,ResetRaceResults);Patch(0x4023e0,PlayVideoClip);Patch(0x424230,AnimateSplashScreen);
    Patch(0x424080,HandleMusicChangeMessage);Patch(0x4431d0,PauseGameLoop);Patch(0x4305f0,SendRiderPacket);
    Patch(0x430690,SelectRiderSlot);Patch(0x402e80,DispatchKeyCommand);Patch(0x423200,HandleDialogCommand);
    Patch(0x41fc90,RenderDialogItem);Patch(0x421cf0,RefreshDialogFocus);Patch(0x4226b0,PaintDialogWindow);
    Patch(0x41e540,RestoreBackBuffer);Patch(0x41dbc0,GetSceneName);Patch(0x455eb0,Random);
    for(i=0;i<2048;++i) {
        UINT keys[]={WM_KEYDOWN,WM_SYSKEYDOWN,WM_KEYUP,WM_SYSKEYUP,WM_CHAR,WM_SYSCHAR};
        seed=seed*1664525+1013904223;
        for(j=0;j<6;++j) Check(seed,1+i%5,keys[j],i%256,0,-1);
    }
    for(i=0;i<60;++i) for(j=0;j<256;++j) Check(seed+i,1,WM_CHAR,j,0,i);
    for(i=0;i<36;++i) for(j=0;j<sizeof(messages)/sizeof(messages[0]);++j) {
        unsigned k;
        for(k=0;k<8;++k) {
            seed=seed*1664525+1013904223;
            Check(seed,i,messages[j],k,seed,-1);
        }
    }
    for(i=0;i<32;++i) {
        Check(i,0,WM_SYSCOMMAND,SC_RESTORE,0,-1);
        Check(i,9,WM_TIMER,9,0,-1);
        Check(i,8,MM_JOY1MOVE,0,(i&3)*0x4000U+((i>>2)&3)*0x40000000U,-1);
    }
    printf("%lu root-window pairs passed\n",g_cases);
    VirtualFree(g_retail,0,MEM_RELEASE);return 0;
}
