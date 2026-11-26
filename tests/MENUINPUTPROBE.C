#include "RETAIL.H"
#include "../src/MENUINPUT.H"
#include "../src/CHATSTATE.H"
#include "../src/UIRENDER.H"
#include <stdarg.h>
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall SendRiderPacket(const char *pszText);

int g_dwCurrentScreen;
BYTE g_nDialogCursorDepth, g_bIsNetworkHost, g_bHasJoinedNetwork, g_bBindingAnyButtonPressed;
BYTE g_abLocalPlayer[32], g_bPopupBoxVisible, g_bAlternateArtwork;
char **g_pLocaleStrings;
HWND g_dwMainWindow, g_ahDlgWindows[DIALOG_WINDOW_COUNT], g_hPopupPreviousFocus, g_hMousePressedWindow;
POINT g_LastCursorScreenPos;
int g_nDialogControlBase, g_nDialogLastControl, g_dwDialogControlCount;
MenuControl *g_apDialogControls[DIALOG_WINDOW_COUNT], *g_pFocusedDialogItem;
char g_szTextInputBuffer[82];
ChatRegistryState g_QuickChatRegistryState;
IDirectDrawSurface *g_pBackBuffer, *g_pPrimarySurface;

extern char *g_pTextInputDest, *g_pTextInputInsertPoint;
extern UINT g_uTextInputMaxLength;
extern MenuControl *g_pTextInputControl;
extern MenuControl g_popupChatMessage[2];
extern char g_szChatInput[60], g_szScreenArtName[260];
extern void (__fastcall *g_pfnLobbyPopupApplySelection)(int);
extern signed char g_bScreenArtVariant;
extern int g_nSplashScrollStep;
extern HWND g_hSpaceDownButton, g_hReturnDownButton, g_hEscapeDownButton;
extern HFONT g_hFontQualifiedStamp;
extern BYTE g_bScreenShiftHeld;
extern char *g_pVersionString;
LRESULT CALLBACK MainDialogProc(HWND, UINT, WPARAM, LPARAM);
int __fastcall ExecuteDialogCallback(MenuControl *);
int __fastcall SubmitChatText(MenuControl *);

// Production definitions whose header prototypes now live in build-time records.
void __fastcall ArrangeDialogControls(int nCount, MenuControl *pControls, int nFocus);
char *__fastcall GetResultScreenArtName(int nOldScreen, int nScreen, UINT nArtwork);
char *__fastcall GetSceneName(int nScreen, const MenuControl *pControl);
void __fastcall HandleDialogCommand(MenuControl *pControl);
void __fastcall HandleDialogKeyboard(HWND hWnd, UINT nMessage, WPARAM nKey);
void __fastcall InitializeTextInput(MenuControl *pControl, char *pszDestination, int nCapacity);
void __fastcall SelectRiderSlot(UINT nSlot);

static BYTE *g_pRetail;
static int g_bRetail, g_nRand, g_nCallbackResult, g_nDcError, g_nRegistryError;
static HWND g_hFocus;
static POINT g_mouse;
static MenuControl g_controls[DIALOG_WINDOW_COUNT], g_popup[8], g_initialChat[2];
static char g_destination[100], *g_strings[512], g_text[512][48];
static void *g_vtable[33];
static IDirectDrawSurface g_surface;
static unsigned long g_nCases;
static LONG WINAPI Crash(EXCEPTION_POINTERS *p)
{
    fprintf(stderr, "Probe exception %08lx at %08lx (retail %08lx), case %lu, retail=%d, ecx=%08lx edx=%08lx\n",
            p->ExceptionRecord->ExceptionCode, p->ContextRecord->Eip,
            p->ContextRecord->Eip - (DWORD)g_pRetail + 0x400000, g_nCases, g_bRetail,
            p->ContextRecord->Ecx, p->ContextRecord->Edx);
    return EXCEPTION_EXECUTE_HANDLER;
}

#define R(a) (g_pRetail + (a) - 0x400000)
#define ACTIVE(t, s, a) (*(t *)(g_bRetail ? (void *)R(a) : (void *)&(s)))

typedef struct Binding { DWORD address; void *pLocal; DWORD nBytes; } Binding;
#define B(a, s) {a, &(s), sizeof(s)}
static Binding g_bindings[] = {
    B(0x46a660, g_dwCurrentScreen), B(0x4753e0, g_nDialogCursorDepth),
    B(0x4c5af9, g_bIsNetworkHost), B(0x4c5b00, g_bHasJoinedNetwork),
    B(0x4c5ba2, g_bBindingAnyButtonPressed), B(0x4b8a10, g_abLocalPlayer),
    B(0x4c5cd0, g_bPopupBoxVisible), B(0x4753a4, g_bAlternateArtwork), B(0x475378, g_pLocaleStrings),
    B(0x4753dc, g_dwMainWindow), B(0x496028, g_ahDlgWindows), B(0x49609c, g_hPopupPreviousFocus),
    B(0x496a10, g_hMousePressedWindow), B(0x496120, g_LastCursorScreenPos), B(0x496020, g_nDialogControlBase),
    B(0x4961f0, g_nDialogLastControl), B(0x496c18, g_dwDialogControlCount),
    B(0x496c20, g_apDialogControls), B(0x4961f8, g_pFocusedDialogItem), B(0x4b8430, g_szTextInputBuffer),
    B(0x497408, g_QuickChatRegistryState), B(0x4753f8, g_pBackBuffer), B(0x475400, g_pPrimarySurface),
    B(0x482340, g_pTextInputDest), B(0x482344, g_uTextInputMaxLength), B(0x482348, g_pTextInputInsertPoint),
    B(0x48234c, g_pTextInputControl), B(0x4975f0, g_szChatInput), B(0x49762c, g_pfnLobbyPopupApplySelection),
    B(0x495df8, g_szScreenArtName), B(0x485ce8, g_bScreenArtVariant), B(0x468f50, g_nSplashScrollStep),
    B(0x46afd0, g_hSpaceDownButton), B(0x46afd4, g_hReturnDownButton), B(0x46afd8, g_hEscapeDownButton),
    B(0x4961ec, g_hFontQualifiedStamp), B(0x4961f4, g_bScreenShiftHeld)
};
#undef B

enum { E_RENDER, E_FOCUS, E_GETFOCUS, E_ENABLE, E_MOVE, E_INVALIDATE, E_DC, E_RELEASE,
       E_BK, E_SELECT, E_COLOR, E_TEXT, E_REGOPEN, E_REGSET, E_REGCLOSE, E_BEEP, E_CURSOR,
       E_PUSH, E_POP, E_RESET, E_SWITCH, E_CAPTURE, E_RESTORE, E_REFRESH, E_MESSAGE,
       E_VERSION, E_SEND, E_APPEND, E_CALLBACK, E_SELECTION, E_RAND, E_BIKER, E_DEFAULT };
typedef struct Event { int nType; LONG a[7]; char text[128]; } Event;
typedef struct Outcome {
    int nReturn, nEvents;
    Event events[128];
    BYTE state[8192];
    DWORD nState;
    char result[260];
} Outcome;
static Outcome g_out, g_expected;

static int ControlId(const MenuControl *p)
{
    DWORD v = (DWORD)p;
    if (!p) return -1;
    if (v >= (DWORD)g_controls && v < (DWORD)(g_controls + DIALOG_WINDOW_COUNT)) return p - g_controls;
    if (v >= (DWORD)g_popup && v < (DWORD)(g_popup + 8)) return 100 + (p - g_popup);
    if (v >= (DWORD)g_popupChatMessage && v < (DWORD)(g_popupChatMessage + 2)) return 200 + (p - g_popupChatMessage);
    if (v >= (DWORD)R(0x46ce88) && v < (DWORD)R(0x46cef8)) return 200 + (v - (DWORD)R(0x46ce88)) / sizeof(MenuControl);
    Fail("Unknown control pointer");
    return 0;
}

static Event *EventAt(int nType)
{
    Event *p;
    if (g_out.nEvents >= 128) Fail("Trace overflow");
    p = &g_out.events[g_out.nEvents++];
    p->nType = nType;
    return p;
}

static void Text(Event *p, const char *s)
{
    if (s) {
        if (strlen(s) >= sizeof(p->text)) Fail("Trace text overflow");
        strcpy(p->text, s);
    } else strcpy(p->text, "<null>");
}

void __fastcall RenderDialogItem(MenuControl *p, MenuControl *q)
{
    Event *e = EventAt(E_RENDER);
    e->a[0] = ControlId(p); e->a[1] = ControlId(q);
    e->a[2] = p ? p->dwFlags : 0;
    e->a[3] = ControlId(ACTIVE(MenuControl *, g_pFocusedDialogItem, 0x4961f8));
}
void PushDialogCursor(void) { EventAt(E_PUSH); }
void PopDialogCursor(void) { EventAt(E_POP); }
void ResetDialogFocus(void) { EventAt(E_RESET); }
void __fastcall SwitchScreen(int n) { EventAt(E_SWITCH)->a[0] = n; }
void __stdcall CaptureScreen(void) { EventAt(E_CAPTURE); }
void __fastcall RestoreBackBuffer(const char *s, IDirectDrawSurface *p) { Event *e=EventAt(E_RESTORE); e->a[0]=(LONG)p; Text(e,s); }
void __fastcall RefreshDialogFocus(HWND h) { EventAt(E_REFRESH)->a[0]=(LONG)h; }
void RefreshDialogMessage(void) { EventAt(E_MESSAGE); }
void __cdecl ShowErrorMessage(const char *caption, const char *format, ...)
{
    va_list args; Event *e=EventAt(E_VERSION);
    if (strcmp(caption, "")) Fail("Wrong version caption");
    Text(e, format); va_start(args, format);
    if (strcmp(va_arg(args, char *), "1.0A\n(11:18:56 Fri 08-23-96)")) Fail("Wrong version string");
    va_end(args);
}
void __fastcall RouteNetworkMessage(int nClient, DWORD tag, const void *data, DWORD size)
{
    Event *e=EventAt(E_SEND); e->a[0]=nClient; e->a[1]=tag; e->a[2]=size;
    if (size > sizeof(e->text)) Fail("Unexpected chat frame size");
    memcpy(e->text, data, size);
}
void __cdecl AppendChatLog(const char *s, ...) { Text(EventAt(E_APPEND), s); }
int __cdecl rand(void) { EventAt(E_RAND); return g_nRand; }
char *__fastcall GetBikerName(BYTE b) { EventAt(E_BIKER)->a[0]=b; return "FixtureBiker"; }
static int __fastcall Callback(MenuControl *p)
{
    Event *e=EventAt(E_CALLBACK); e->a[0]=ControlId(p); e->a[1]=p->dwDrawFlags;
    return g_nCallbackResult;
}
static DWORD __fastcall Secondary(DWORD *p) { return Callback((MenuControl *)p); }
static void __fastcall Selection(int n) { EventAt(E_SELECTION)->a[0]=n; }

static WORD WINAPI GetWord(HWND h, int n) { if(n || (UINT)h<0x200 || (UINT)h>=0x21a) Fail("Bad button id"); return (WORD)((UINT)h-0x200); }
static HWND WINAPI Focus(HWND h) { HWND old=g_hFocus; EventAt(E_FOCUS)->a[0]=(LONG)h; g_hFocus=h; return old; }
static HWND WINAPI ReadFocus(void) { EventAt(E_GETFOCUS); return g_hFocus; }
static BOOL WINAPI Enable(HWND h, BOOL b) { Event *e=EventAt(E_ENABLE); e->a[0]=(LONG)h; e->a[1]=b; return 1; }
static BOOL WINAPI Move(HWND h,int x,int y,int w,int height,BOOL redraw) { Event *e=EventAt(E_MOVE); e->a[0]=(LONG)h; e->a[1]=x;e->a[2]=y;e->a[3]=w;e->a[4]=height;e->a[5]=redraw;return 1; }
static BOOL WINAPI Invalidate(HWND h,const RECT *p,BOOL b) { Event *e=EventAt(E_INVALIDATE);e->a[0]=(LONG)h;e->a[1]=(LONG)p;e->a[2]=b;return 1; }
static BOOL WINAPI CursorPos(POINT *p) { *p=g_mouse;return 1; }
static HRESULT WINAPI GetDc(IDirectDrawSurface *p,HDC *h) { EventAt(E_DC);*h=(HDC)0x1234;return g_nDcError; }
static HRESULT WINAPI ReleaseDc(IDirectDrawSurface *p,HDC h) { EventAt(E_RELEASE)->a[0]=(LONG)h;return 0; }
static int WINAPI Bk(HDC h,int n) { Event *e=EventAt(E_BK);e->a[0]=(LONG)h;e->a[1]=n;return 0; }
static HGDIOBJ WINAPI Select(HDC h,HGDIOBJ o) { Event *e=EventAt(E_SELECT);e->a[0]=(LONG)h;e->a[1]=(LONG)o;return 0; }
static COLORREF WINAPI Color(HDC h,COLORREF c) { Event *e=EventAt(E_COLOR);e->a[0]=(LONG)h;e->a[1]=c;return 0; }
static BOOL WINAPI Out(HDC h,int x,int y,LPCSTR s,int n) { Event *e=EventAt(E_TEXT);e->a[0]=(LONG)h;e->a[1]=x;e->a[2]=y;e->a[3]=n;Text(e,s);return 1; }
static LONG WINAPI RegOpen(HKEY key,LPCSTR name,DWORD flags,REGSAM access,PHKEY result)
{
    Event *e=EventAt(E_REGOPEN);e->a[0]=(LONG)key;e->a[1]=flags;e->a[2]=access;Text(e,name);*result=(HKEY)0x5678;return g_nRegistryError;
}
static LONG WINAPI RegSet(HKEY key,LPCSTR name,DWORD reserved,DWORD type,const BYTE *data,DWORD size)
{
    Event *e=EventAt(E_REGSET);e->a[0]=(LONG)key;e->a[1]=reserved;e->a[2]=type;e->a[3]=size;e->a[4]=*data;Text(e,name);return 0;
}
static LONG WINAPI RegClose(HKEY h) { EventAt(E_REGCLOSE)->a[0]=(LONG)h;return 0; }
static BOOL WINAPI TestMessageBeep(UINT n) { EventAt(E_BEEP)->a[0]=n;return 1; }
static int WINAPI Cursor(BOOL b) { EventAt(E_CURSOR)->a[0]=b;return 0; }
static LRESULT WINAPI Default(HWND h,UINT m,WPARAM w,LPARAM l) { Event *e=EventAt(E_DEFAULT);e->a[0]=(LONG)h;e->a[1]=m;e->a[2]=w;e->a[3]=l;return 0x12345678; }

static void Jump(DWORD address,void *fn)
{
    BYTE *p=R(address);p[0]=0xe9;*(DWORD *)(p+1)=(BYTE *)fn-(p+5);
}
static void Import(DWORD slot,const char *name,void *fn) { *(void **)R(slot)=fn;HookImport(name,fn); }

static void Hooks(void)
{
    Jump(0x41fc90,RenderDialogItem);Jump(0x41f490,PushDialogCursor);Jump(0x41f4c0,PopDialogCursor);
    Jump(0x4225e0,ResetDialogFocus);Jump(0x421df0,SwitchScreen);Jump(0x41ea20,CaptureScreen);
    Jump(0x41e540,RestoreBackBuffer);Jump(0x421cf0,RefreshDialogFocus);Jump(0x41f750,RefreshDialogMessage);
    Jump(0x443120,ShowErrorMessage);Jump(0x430530,RouteNetworkMessage);Jump(0x42f920,AppendChatLog);
    Jump(0x455eb0,rand);Jump(0x41bf90,GetBikerName);Jump(0x455e30,sprintf);
    Import(0x4ca870,"GetWindowWord",GetWord);Import(0x4ca868,"SetFocus",Focus);
    Import(0x4ca8d4,"GetFocus",ReadFocus);Import(0x4ca87c,"EnableWindow",Enable);
    Import(0x4ca834,"MoveWindow",Move);Import(0x4ca8cc,"InvalidateRect",Invalidate);
    Import(0x4ca858,"GetCursorPos",CursorPos);Import(0x4ca614,"SetBkMode",Bk);
    Import(0x4ca610,"SelectObject",Select);Import(0x4ca5d4,"SetTextColor",Color);
    Import(0x4ca5dc,"TextOutA",Out);Import(0x4ca58c,"RegOpenKeyExA",RegOpen);
    Import(0x4ca598,"RegSetValueExA",RegSet);Import(0x4ca594,"RegCloseKey",RegClose);
    Import(0x4ca85c,"MessageBeep",TestMessageBeep);Import(0x4ca914,"ShowCursor",Cursor);
    Import(0x4ca88c,"DefWindowProcA",Default);
    g_vtable[17]=GetDc;g_vtable[26]=ReleaseDc;g_surface.lpVtbl=(IDirectDrawSurfaceVtbl *)g_vtable;
    FlushInstructionCache(GetCurrentProcess(),g_pRetail,0xd0000);
}

typedef struct Case {
    int kind, seed, screen, control, value, aux;
    UINT message, key;
} Case;
enum { K_WINDOW, K_ART, K_RESULT, K_KEYBOARD, K_TEXTINIT, K_ARRANGE, K_COMMAND, K_EXECUTE, K_SEND, K_CHAT, K_CHATCALLBACK };

static void Setup(const Case *c)
{
    int i,j;
    memset(&g_out,0,sizeof(g_out));
    memset(g_controls,0,sizeof(g_controls));memset(g_popup,0,sizeof(g_popup));
    for(i=0;i<DIALOG_WINDOW_COUNT;i++) {
        MenuControl *p=&g_controls[i];
        p->hWnd=(HWND)(0x200+i);p->dwCtrlId=c->control;p->nNextScreen=i+1;
        p->nX=i*7;p->nY=-i;p->nW=200+i;p->nH=30+i;
        p->bEnabled=(BYTE)(i==0 || ((i+c->seed)%3));
        p->dwFlags=((i+c->seed)%4==0 ? CONTROL_NO_FOCUS : 0) | (i==4 ? CONTROL_CANCEL : 0);
        for(j=0;j<8;j++)p->abNav[j]=(BYTE)((i+(j&1?5:1))%6);
        p->pCallback=(i&1)?0:Callback;
        g_ahDlgWindows[i]=p->hWnd;g_apDialogControls[i]=p;
    }
    for(i=0;i<8;i++) { g_popup[i]=g_controls[i];g_popup[i].dwFlags=0x10; }
    memcpy(g_popupChatMessage,g_initialChat,sizeof(g_initialChat));
    memset(g_szTextInputBuffer,0,82);strcpy(g_szTextInputBuffer,"abc|");
    memset(g_destination,0xcc,sizeof(g_destination));strcpy(g_destination,"Original");
    g_pTextInputDest=g_destination;g_uTextInputMaxLength=12;g_pTextInputInsertPoint=g_szTextInputBuffer+3;
    g_pTextInputControl=&g_controls[0];
    g_dwCurrentScreen=c->screen;g_nDialogCursorDepth=(BYTE)(c->seed&1);
    g_bIsNetworkHost=(BYTE)((c->seed>>1)&1);g_bHasJoinedNetwork=(BYTE)((c->seed>>2)&1);
    g_bBindingAnyButtonPressed=(BYTE)((c->seed>>3)&1);g_bPopupBoxVisible=(BYTE)((c->seed>>4)&1);
    g_bAlternateArtwork=(BYTE)((c->seed>>5)&1);g_bScreenShiftHeld=(BYTE)((c->seed>>6)&1);
    memset(g_abLocalPlayer,0,sizeof(g_abLocalPlayer));
    g_abLocalPlayer[0]=3;g_abLocalPlayer[1]=7;g_abLocalPlayer[2]=(BYTE)c->aux;
    g_abLocalPlayer[3]=(BYTE)c->value;
    g_pLocaleStrings=g_strings;g_dwMainWindow=(HWND)0x999;
    g_nDialogControlBase=0;g_nDialogLastControl=5;g_dwDialogControlCount=6;
    g_pFocusedDialogItem=(c->seed&8) && c->kind==K_WINDOW && c->message==WM_MOUSEMOVE ? 0 : &g_controls[2];
    g_hPopupPreviousFocus=(HWND)0x208;g_hMousePressedWindow=(HWND)(0x200+(c->seed%3));
    g_LastCursorScreenPos.x=9;g_LastCursorScreenPos.y=13;
    g_mouse=g_LastCursorScreenPos;if(c->seed&1)g_mouse.x++;if(c->seed&2)g_mouse.y++;
    g_hSpaceDownButton=(c->seed&2)?(HWND)0x200:0;
    g_hReturnDownButton=(c->seed&4)?(HWND)0x200:0;
    g_hEscapeDownButton=(c->seed&8)?(HWND)0x200:0;
    g_nSplashScrollStep=c->value;g_bScreenArtVariant=(signed char)c->value;
    g_hFontQualifiedStamp=(HFONT)0x3456;g_hFocus=(HWND)0x200;
    g_pBackBuffer=(IDirectDrawSurface *)0x9876;g_pPrimarySurface=&g_surface;
    g_nRand=c->value;g_nCallbackResult=c->aux;g_nDcError=(c->seed>>4)&1;
    g_nRegistryError=(c->seed>>2)&1;
    memset(&g_QuickChatRegistryState,0,sizeof(g_QuickChatRegistryState));
    for(i=0;i<8;i++)if((i+c->seed)&1)sprintf((char *)g_QuickChatRegistryState.abChatMessages[i],"Chat %d %%s",i);
    g_QuickChatRegistryState.pfnCallback=(c->seed&1)?Secondary:0;
    g_pfnLobbyPopupApplySelection=Selection;
    memset(g_szChatInput,0,sizeof(g_szChatInput));if(c->seed&1)strcpy(g_szChatInput,"typed chat");
    memset(g_szScreenArtName,0x7b,sizeof(g_szScreenArtName));
    if(c->kind==K_ARRANGE) {g_dwDialogControlCount=c->value;g_nDialogLastControl=c->value-1;}
    if(c->kind==K_COMMAND || c->kind==K_EXECUTE)g_controls[0].nNextScreen=c->value;
    if(c->kind==K_COMMAND && !(c->seed&1))g_controls[0].pCallback=0;
    if(c->kind==K_CHATCALLBACK)g_controls[0].dwDrawFlags=c->value;
    if(c->kind==K_KEYBOARD) {
        memset(g_szTextInputBuffer,0,82);
        memset(g_szTextInputBuffer,'X',c->value);
        g_szTextInputBuffer[c->value]='|';g_pTextInputInsertPoint=g_szTextInputBuffer+c->value;
        g_uTextInputMaxLength=c->aux;
    }
    if(c->kind==K_TEXTINIT) {
        memset(g_destination,0,sizeof(g_destination));memset(g_destination,'I',c->value);
    }
    if(c->kind==K_WINDOW && (c->seed&128)) {
        for(i=0;i<6;i++) {
            g_controls[i].bEnabled=(BYTE)((c->seed>>8)&1);
            g_controls[i].dwFlags|=CONTROL_NO_FOCUS;
        }
    }
    if(c->kind==K_SEND) {
        memset(g_destination,0,sizeof(g_destination));
        memset(g_destination,'S',c->value >= 0 && c->value <= 62 ? c->value : 3);
    }
    for(i=0;i<sizeof(g_bindings)/sizeof(g_bindings[0]);i++)memcpy(R(g_bindings[i].address),g_bindings[i].pLocal,g_bindings[i].nBytes);
    memcpy(R(0x46ce88),g_popupChatMessage,sizeof(g_popupChatMessage));
    ((MenuControl *)R(0x46ce88))[0].pCallback=R(0x42fc00);
    ((MenuControl *)R(0x46ce88))[1].pCallback=R(0x430660);
    *(char **)R(0x482348)=R(0x4b8430)+(g_pTextInputInsertPoint-g_szTextInputBuffer);
}

static void Store(const void *p,DWORD n)
{
    if(g_out.nState+n>sizeof(g_out.state))Fail("State overflow");
    memcpy(g_out.state+g_out.nState,p,n);g_out.nState+=n;
}
static void StoreInt(int n) { Store(&n,sizeof(n)); }
static void Capture(void)
{
    int i;
    void *p;
    for(i=0;i<sizeof(g_bindings)/sizeof(g_bindings[0]);i++) {
        Binding *b=&g_bindings[i];p=g_bRetail?(void *)R(b->address):b->pLocal;
        if(b->address==0x482348)StoreInt(*(char **)p-(g_bRetail?(char *)R(0x4b8430):g_szTextInputBuffer));
        else if(b->address==0x482340) {
            char *s=*(char **)p;
            StoreInt(s==g_destination?1:2);
        } else if(b->address==0x48234c || b->address==0x4961f8)StoreInt(ControlId(*(MenuControl **)p));
        else if(b->address==0x496c20) {
            int j;for(j=0;j<DIALOG_WINDOW_COUNT;j++)StoreInt(ControlId(((MenuControl **)p)[j]));
        } else Store(p,b->nBytes);
    }
    Store(g_controls,sizeof(g_controls));Store(g_popup,sizeof(g_popup));Store(g_destination,sizeof(g_destination));
    for(i=0;i<2;i++) {
        MenuControl *c=g_bRetail?((MenuControl *)R(0x46ce88))+i:g_popupChatMessage+i;
        Store(c,0x2c);Store(&c->dwHelpId,8);
    }
    Store(&g_hFocus,sizeof(g_hFocus));
}

static void Run(const Case *c,int retail)
{
    char *s=0;
    g_bRetail=retail;Setup(c);
    switch(c->kind) {
    case K_WINDOW:
        g_out.nReturn=(retail?(LRESULT (CALLBACK *)(HWND,UINT,WPARAM,LPARAM))R(0x4227d0):MainDialogProc)((HWND)0x200,c->message,c->key,0x87654321);
        break;
    case K_ART:
        s=(retail?(char *(__fastcall *)(int,const MenuControl *))R(0x41dbc0):GetSceneName)(c->screen,g_controls);
        break;
    case K_RESULT:
        s=(retail?(char *(__fastcall *)(int,int,UINT))R(0x41d7d0):GetResultScreenArtName)(c->seed,c->screen,c->key);
        break;
    case K_KEYBOARD:
        (retail?(void (__fastcall *)(HWND,UINT,WPARAM))R(0x415bb0):HandleDialogKeyboard)((HWND)0x200,c->message,c->key);
        break;
    case K_TEXTINIT:
        (retail?(void (__fastcall *)(MenuControl *,char *,int))R(0x415d10):InitializeTextInput)(g_controls,g_destination,c->aux);
        break;
    case K_ARRANGE:
        (retail?(void (__fastcall *)(int,MenuControl *,int))R(0x4224b0):ArrangeDialogControls)(c->aux,g_popup,c->key);
        break;
    case K_COMMAND:
        (retail?(void (__fastcall *)(MenuControl *))R(0x423200):HandleDialogCommand)(g_controls);
        break;
    case K_EXECUTE:
        g_out.nReturn=(retail?(int (__fastcall *)(MenuControl *))R(0x42fc00):ExecuteDialogCallback)(g_controls);
        break;
    case K_SEND:
        (retail?(void (__fastcall *)(const char *))R(0x4305f0):SendRiderPacket)(g_destination);
        break;
    case K_CHAT:
        (retail?(void (__fastcall *)(UINT))R(0x430690):SelectRiderSlot)(c->key);
        break;
    case K_CHATCALLBACK:
        g_out.nReturn=(retail?(int (__fastcall *)(MenuControl *))R(0x430660):SubmitChatText)(g_controls);
        break;
    }
    if(c->kind==K_ART || c->kind==K_RESULT) {
        if(s)strcpy(g_out.result,s);else strcpy(g_out.result,"<null>");
    }
    Capture();
}

static void Pair(Case *c)
{
    int i;
    Run(c,1);g_expected=g_out;Run(c,0);
    if(memcmp(&g_expected,&g_out,sizeof(g_out))) {
        fprintf(stderr,"Mismatch kind=%d seed=%d screen=%d control=%x value=%d aux=%d msg=%x key=%x case=%lu\n",c->kind,c->seed,c->screen,c->control,c->value,c->aux,c->message,c->key,g_nCases);
        fprintf(stderr,"Return %x/%x events %d/%d state %lu/%lu result '%s'/'%s'\n",g_expected.nReturn,g_out.nReturn,g_expected.nEvents,g_out.nEvents,g_expected.nState,g_out.nState,g_expected.result,g_out.result);
        for(i=0;i<g_out.nEvents || i<g_expected.nEvents;i++)if(memcmp(&g_expected.events[i],&g_out.events[i],sizeof(Event))) {
            Event *a=&g_expected.events[i],*b=&g_out.events[i];
            fprintf(stderr,"Event %d: %d (%ld %ld %ld %ld %ld %ld) '%s' / %d (%ld %ld %ld %ld %ld %ld) '%s'\n",i,a->nType,a->a[0],a->a[1],a->a[2],a->a[3],a->a[4],a->a[5],a->text,b->nType,b->a[0],b->a[1],b->a[2],b->a[3],b->a[4],b->a[5],b->text);
            break;
        }
        for(i=0;i<(int)g_out.nState;i++)if(g_expected.state[i]!=g_out.state[i]){fprintf(stderr,"State byte %d: %02x/%02x\n",i,g_expected.state[i],g_out.state[i]);break;}
        exit(1);
    }
    ++g_nCases;
}

int main(int argc,char **argv)
{
    Case c;
    int i,j,k;
    static const int ids[]={-1,6,8,13,16,17,18,19,20,32,33,34,35,36,37,38,39,48,50,90,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,0x122,0x123};
    static const int values[]={-2147483647-1,-5,-1,0,1,2,6,31,32,64,127,128,255,256,2147483647};
    static const UINT messages[]={WM_KEYDOWN,WM_KEYUP,WM_CHAR,WM_SYSKEYDOWN,WM_SYSKEYUP,WM_SYSCHAR};
    if(argc!=2)Fail("Usage: MENUINPUTPROBE retail.exe");
    SetUnhandledExceptionFilter(Crash);
    g_pRetail=MapRetail(argv[1]);memcpy(g_initialChat,g_popupChatMessage,sizeof(g_initialChat));
    for(i=0;i<2;i++) {
        MenuControl *p=(MenuControl *)R(0x46ce88)+i;
        if(memcmp(p,g_initialChat+i,0x2c) || memcmp(&p->dwHelpId,&g_initialChat[i].dwHelpId,8) ||
           p->pCallback!=R(i?0x430660:0x42fc00))Fail("Chat popup table differs from the retail image");
    }
    if(g_nSplashScrollStep!=*(int *)R(0x468f50) || strcmp(g_pVersionString,(char *)R(0x476cec))) {
        Fail("Menu image constants differ from retail");
    }
    for(i=0;i<512;i++){sprintf(g_text[i],"Locale-%d",i);g_strings[i]=g_text[i];}
    Hooks();memset(&c,0,sizeof(c));
    c.kind=K_ART;
    for(c.screen=-1;c.screen<=36;c.screen++)for(i=0;i<sizeof(ids)/sizeof(ids[0]);i++)for(j=0;j<4;j++)for(k=0;k<2;k++) {
        c.control=ids[i];c.seed=k*32;c.value=j==0?0:j==1?31:j==2?-1:2;Pair(&c);
    }
    c.kind=K_RESULT;
    for(c.screen=-1;c.screen<=36;c.screen++)for(c.seed=16;c.seed<=20;c.seed++)for(i=0;i<256;i++)for(j=0;j<3;j++) {
        c.value=i;c.aux=j==0?4:3;c.key=j==0?0:j==1?0xfffffffb:256;Pair(&c);
    }
    c.kind=K_WINDOW;c.screen=MENU_SCREEN_CHAT_MESSAGES;c.control=0;
    for(i=0;i<sizeof(messages)/sizeof(messages[0]);i++)for(c.key=0;c.key<=0x100;c.key++)for(c.seed=0;c.seed<16;c.seed++) {
        c.message=messages[i];c.value=3;c.aux=9;Pair(&c);
    }
    for(c.message=0;c.message<0x410;c.message++) {
        c.seed=6;c.key=0x12345678;c.value=31;c.aux=4;Pair(&c);
    }
    c.message=WM_SETFOCUS;
    for(i=0;i<sizeof(ids)/sizeof(ids[0]);i++)for(c.seed=0;c.seed<128;c.seed++) {
        c.control=ids[i];c.value=31;c.aux=4;Pair(&c);
    }
    c.message=WM_CHAR;
    for(c.screen=7;c.screen<=35;c.screen++)for(c.seed=0;c.seed<64;c.seed+=2)for(i=0;i<sizeof(values)/sizeof(values[0]);i++) {
        c.value=values[i];c.control=CONTROL_SIERRA;c.aux=4;
        c.key='+';Pair(&c);c.key='-';Pair(&c);c.key='a';Pair(&c);c.key='v';Pair(&c);
    }
    c.message=WM_KEYDOWN;
    for(c.seed=128;c.seed<=448;c.seed+=64) {
        c.key=VK_TAB;Pair(&c);
        for(c.key=VK_LEFT;c.key<=VK_DOWN;c.key++)Pair(&c);
    }
    c.kind=K_KEYBOARD;c.seed=0;
    for(i=0;i<sizeof(messages)/sizeof(messages[0]);i++)for(c.key=1;c.key<=0x100;c.key++)for(j=0;j<5;j++) {
        c.message=messages[i];c.value=j==0?0:j==1?1:j==2?10:j==3?11:78;c.aux=j==4?80:12;Pair(&c);
    }
    c.kind=K_TEXTINIT;
    for(c.value=0;c.value<=80;c.value++) {c.aux=82;Pair(&c);}
    c.kind=K_ARRANGE;
    for(c.value=0;c.value<8;c.value++)for(c.aux=2;c.aux<=6;c.aux++)for(c.key=0;c.key<(UINT)c.aux;c.key++)Pair(&c);
    for(c.kind=K_COMMAND;c.kind<=K_CHATCALLBACK;c.kind++)for(c.seed=0;c.seed<4;c.seed++)for(i=0;i<sizeof(values)/sizeof(values[0]);i++) {
        c.value=values[i];c.aux=values[(i+3)%(sizeof(values)/sizeof(values[0]))];c.key=values[i];Pair(&c);
    }
    c.kind=K_CHAT;
    for(c.key=0;c.key<=9;c.key++)for(c.seed=0;c.seed<2;c.seed++)Pair(&c);
    c.kind=K_CHATCALLBACK;c.value=VK_RETURN;c.seed=1;Pair(&c);
    c.kind=K_SEND;
    for(c.value=0;c.value<=62;c.value++)Pair(&c);
    printf("MENUINPUTPROBE: %lu paired retail/C cases passed\n",g_nCases);
    VirtualFree(g_pRetail,0,MEM_RELEASE);
    return 0;
}
