#include "RETAIL.H"
#include "../src/VIDEO.H"
#include <unknwn.h>

DWORD __fastcall PlayVideoClip(const char *, int, DWORD);
extern BYTE g_bAviClassAtom;
IUnknown *g_pPrimarySurface, *g_pBackBuffer;
DWORD g_dwMusicThreadId, g_aMixerRows[7][6];
UINT g_auMusicMessageIds[10];
BYTE g_abJoystickPresent[2];
int g_dwVideoMode;
char **g_pLocaleStrings;

enum {
    PATH_EVENT = 1, RANDOM_EVENT, MUSIC_STOP, MUSIC_START, RESTORE_EVENT,
    CAPTURE_EVENT, PAINT_EVENT, ERROR_EVENT, MCI_EVENT, OPEN_EVENT, WINDOW_EVENT,
    RECT_EVENT, DRIVER_EVENT, JOY_EVENT, REGISTER_EVENT, CREATE_EVENT, CURSOR_EVENT,
    SHOW_EVENT, UPDATE_EVENT, GET_EVENT, TRANSLATE_EVENT, DISPATCH_EVENT,
    QUIT_EVENT, DESTROY_EVENT, DEFAULT_EVENT, AUDIO_EVENT, CUE_EVENT, PLAY_EVENT, STATUS_EVENT
};

// Production definitions whose header prototypes now live in build-time records.
LRESULT CALLBACK AviWndProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam);
DWORD __fastcall RegisterAviWindowClass(HINSTANCE hInstance);

// Production definitions whose header prototypes now live in build-time records.
char __fastcall ProcessVideoInput(MSG *pMessage, DWORD dwFlags);

typedef struct Event { DWORD kind, a, b, c, d; } Event;
typedef struct Snapshot {
    HINSTANCE hInstance;
    MCIDEVICEID nDevice;
    DWORD nResume, nOpen;
    HWND hWnd;
    int nTop, nPlaying;
    MCI_DGV_RECT_PARMS rect;
    DWORD nRegistered;
} Snapshot;
typedef DWORD (__fastcall *GameFn)(const char *, int, DWORD);
typedef char (__fastcall *InputFn)(MSG *, DWORD);
typedef DWORD (__fastcall *RegisterFn)(HINSTANCE);

static BYTE *g_image;
static int g_side, g_count[2], g_mciCount[2], g_messageIndex[2], g_quit[2];
static Event g_events[2][200];
static WNDPROC g_windowProc[2];
static int g_failMci, g_windowCase, g_missingAsset, g_width, g_height;
static MMRESULT g_joyResult;
static DWORD g_joyButtons;
static ATOM g_atom;
static char g_path[260];
static char *g_strings[0x1c1];
static void (WINAPI *g_vtable[6])(void);
static IUnknown g_surface;

static void Trace(DWORD kind, DWORD a, DWORD b, DWORD c, DWORD d)
{
    Event *p;
    if (g_count[g_side] == 200) Fail("Video trace overflow");
    p = &g_events[g_side][g_count[g_side]++];
    p->kind = kind; p->a = a; p->b = b; p->c = c; p->d = d;
}

static DWORD Hash(const char *s)
{
    DWORD h = 2166136261UL;
    if (!s) return 0;
    while (*s) { h ^= (BYTE)*s++; h *= 16777619UL; }
    return h;
}

static void HookRetail(DWORD rva, void *pFunction)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)pFunction - (DWORD)(g_image + rva + 5);
    FlushInstructionCache(GetCurrentProcess(), g_image + rva, 5);
}

int __cdecl rand(void)
{
    Trace(RANDOM_EVENT, 0, 0, 0, 0);
    return 41;
}

char *__fastcall BuildAssetPath(const char *directory, const char *name, const char *extension)
{
    if (strcmp(directory, "Video/") || strcmp(extension, ".AVI") || strlen(name) > 200) {
        Fail("Incorrect video asset request");
    }
    Trace(PATH_EVENT, Hash(directory), Hash(name), Hash(extension), 0);
    sprintf(g_path, "C:\\Video\\%s.AVI", name);
    return g_missingAsset ? 0 : g_path;
}

void __fastcall StopMusicThread(char bClose) { Trace(MUSIC_STOP, bClose, 0, 0, 0); }
void __fastcall StartMusicThread(DWORD flags) { Trace(MUSIC_START, flags, 0, 0, 0); }
void __fastcall RestoreBackBuffer(const char *name, void *surface)
{
    if (surface != &g_surface) Fail("Incorrect matte surface");
    Trace(RESTORE_EVENT, Hash(name), 0, 0, 0);
}
void __stdcall CaptureScreen(void) { Trace(CAPTURE_EVENT, 0, 0, 0, 0); }
void __fastcall PaintDialogWindow(HWND hWnd) { Trace(PAINT_EVENT, (DWORD)hWnd, 0, 0, 0); }
void __cdecl ShowErrorMessage(const char *caption, const char *format, ...)
{
    Trace(ERROR_EVENT, Hash(caption), Hash(format), 0, 0);
}

static MCIERROR WINAPI Command(MCIDEVICEID device, UINT message, DWORD flags, DWORD data)
{
    MCIERROR result = ++g_mciCount[g_side] == g_failMci ? 17 : 0;
    MCI_DGV_OPEN_PARMS *open;
    MCI_DGV_WINDOW_PARMS *window;
    MCI_DGV_RECT_PARMS *rect;
    MCI_PLAY_PARMS *play;
    Trace(MCI_EVENT, device, message, flags, result);
    switch (message) {
    case MCI_OPEN:
        open = (MCI_DGV_OPEN_PARMS *)data;
        if (device || open->dwCallback || open->wDeviceID || open->lpstrAlias) Fail("Incorrect MCI open defaults");
        Trace(OPEN_EVENT, Hash(open->lpstrDeviceType), Hash(open->lpstrElementName), open->dwStyle, (DWORD)open->hWndParent);
        if (!result) open->wDeviceID = flags == MCI_OPEN_TYPE ? 0x43 : 0x42;
        break;
    case MCI_WINDOW:
        window = (MCI_DGV_WINDOW_PARMS *)data;
        Trace(WINDOW_EVENT, window->dwCallback, (DWORD)window->hWnd, window->nCmdShow, Hash(window->lpstrText));
        break;
    case MCI_STATUS:
        Trace(STATUS_EVENT, ((MCI_DGV_STATUS_PARMS *)data)->dwItem, 0, 0, 0);
        if (!result) ((MCI_DGV_STATUS_PARMS *)data)->dwReturn = 0x777;
        break;
    case MCI_WHERE:
        rect = (MCI_DGV_RECT_PARMS *)data;
        if (!result) { rect->rc.left = 0; rect->rc.top = 0; rect->rc.right = g_width; rect->rc.bottom = g_height; }
        break;
    case MCI_PUT:
        rect = (MCI_DGV_RECT_PARMS *)data;
        Trace(RECT_EVENT, rect->rc.left, rect->rc.top, rect->rc.right, rect->rc.bottom);
        break;
    case MCI_CUE:
        Trace(CUE_EVENT, *(DWORD *)data, 0, 0, 0);
        break;
    case MCI_SET:
        Trace(AUDIO_EVENT, ((MCI_SET_PARMS *)data)->dwAudio, 0, 0, 0);
        break;
    case MCI_PLAY:
        play = (MCI_PLAY_PARMS *)data;
        Trace(PLAY_EVENT, play->dwCallback, play->dwFrom, play->dwTo, 0);
        break;
    case MCI_CLOSE:
    case MCI_STOP:
    case MCI_PAUSE:
    case MCI_RESUME:
        break;
    default:
        Fail("Unexpected MCI command");
    }
    return result;
}

static MCIDEVICEID WINAPI DeviceId(LPCSTR name)
{
    Trace(DRIVER_EVENT, Hash(name), 0, 0, 0);
    return 0x43;
}

static MMRESULT WINAPI Joystick(UINT id, LPJOYINFOEX info)
{
    DWORD *p = &info->dwXpos;
    int i;
    if (id || info->dwSize != 52 || info->dwFlags != JOY_RETURNBUTTONS) Fail("Incorrect joystick query");
    for (i = 0; i < 11; ++i) if (p[i]) Fail("Joystick scratch was not zeroed");
    Trace(JOY_EVENT, id, info->dwFlags, g_joyResult, g_joyButtons);
    info->dwButtons = g_joyButtons;
    return g_joyResult;
}

static ATOM WINAPI Register(const WNDCLASS *wc)
{
    WNDPROC expected = g_side ? AviWndProc : (WNDPROC)(g_image + 0x2af0);
    if (wc->style != 3 || wc->lpfnWndProc != expected || wc->cbClsExtra || wc->cbWndExtra ||
        wc->hInstance != GetModuleHandle(0) || wc->hIcon || wc->hCursor || wc->hbrBackground ||
        wc->lpszMenuName || strcmp(wc->lpszClassName, "AVI Window")) Fail("Incorrect AVI window class");
    g_windowProc[g_side] = wc->lpfnWndProc;
    Trace(REGISTER_EVENT, g_atom, 0, 0, 0);
    return g_atom;
}

static HWND WINAPI Create(DWORD exStyle, LPCSTR name, LPCSTR title, DWORD style,
                          int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE instance, LPVOID parameter)
{
    if (exStyle != WS_EX_TOPMOST || strcmp(name, "AVI Window") || strcmp(title, "DigitalVideo") ||
        style != WS_POPUP || x || y || w != 640 || h != 480 || parent || menu ||
        instance != GetModuleHandle(0) || parameter) Fail("Incorrect AVI window creation");
    Trace(CREATE_EVENT, 0, 0, 0, 0);
    return g_windowCase == 3 ? 0 : (HWND)0x87654321;
}

static int WINAPI Cursor(BOOL show) { Trace(CURSOR_EVENT, show, 0, 0, 0); return 0; }
static BOOL WINAPI Show(HWND hWnd, int command) { Trace(SHOW_EVENT, (DWORD)hWnd, command, 0, 0); return TRUE; }
static BOOL WINAPI Update(HWND hWnd) { Trace(UPDATE_EVENT, (DWORD)hWnd, 0, 0, 0); return TRUE; }
static BOOL WINAPI Destroy(HWND hWnd) { Trace(DESTROY_EVENT, (DWORD)hWnd, 0, 0, 0); return TRUE; }
static BOOL WINAPI ThreadMessage(DWORD thread, UINT message, WPARAM wParam, LPARAM lParam)
{
    Trace(MUSIC_STOP, thread, message, wParam, lParam);
    return TRUE;
}
static void WINAPI Quit(int code) { Trace(QUIT_EVENT, code, 0, 0, 0); g_quit[g_side] = 1; }
static BOOL WINAPI Translate(const MSG *message)
{
    Trace(TRANSLATE_EVENT, (DWORD)message->hwnd, message->message, message->wParam, message->lParam);
    return TRUE;
}
static LRESULT WINAPI Dispatch(const MSG *message)
{
    Trace(DISPATCH_EVENT, (DWORD)message->hwnd, message->message, message->wParam, message->lParam);
    return g_windowProc[g_side](message->hwnd, message->message, message->wParam, message->lParam);
}
static LRESULT WINAPI Default(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    Trace(DEFAULT_EVENT, (DWORD)hWnd, message, wParam, lParam);
    return (LRESULT)0xabcdef12;
}
static BOOL WINAPI Message(MSG *message, HWND hWnd, UINT first, UINT last)
{
    static UINT messages[] = {WM_USER, WM_KEYUP, MM_MCINOTIFY, WM_PAINT, WM_NULL, MM_MCINOTIFY};
    int i = g_messageIndex[g_side]++;
    if (hWnd || first || last) Fail("Unexpected video message filter");
    Trace(GET_EVENT, i, 0, 0, 0);
    if (g_quit[g_side] || i == 6) return 0;
    memset(message, 0, sizeof(*message));
    message->hwnd = i ? (HWND)0x87654321 : (HWND)0x1000;
    message->message = messages[i];
    message->wParam = i == 1 ? VK_SNAPSHOT : 0;
    return 1;
}
static HRESULT WINAPI Blt(IUnknown *surface, RECT *dst, IUnknown *src, RECT *srcRect, DWORD flags, DWORD *fx)
{
    if (surface != &g_surface || dst || src || srcRect || flags != 0x1000400 || fx[0] != 0x64 || fx[20]) {
        Fail("Incorrect video black-fill call");
    }
    Trace(RESTORE_EVENT, flags, fx[0], fx[20], 0);
    return S_OK;
}

static void Reset(int mode, int mute)
{
    int i;
    memset(g_count, 0, sizeof(g_count));
    memset(g_events, 0, sizeof(g_events));
    memset(g_mciCount, 0, sizeof(g_mciCount));
    memset(g_messageIndex, 0, sizeof(g_messageIndex));
    memset(g_quit, 0, sizeof(g_quit));
    *(int *)(g_image + 0x7538c) = g_dwVideoMode = mode;
    g_image[0x63420] = g_bAviClassAtom = g_windowCase == 4 ? 0x80 : 0;
    *(HINSTANCE *)(g_image + 0x7e9a8) = g_hVideoInstance = 0;
    *(MCIDEVICEID *)(g_image + 0x7e9ac) = g_dwAviDeviceId = 0x77;
    g_image[0x7e9b0] = g_bSkipVideoNotify = 0;
    *(int *)(g_image + 0x7e9b4) = g_nVideoDriverOpen = 0;
    *(HWND *)(g_image + 0x7e9b8) = g_hVideoWindow = 0;
    *(int *)(g_image + 0x7e9bc) = g_nVideoDestTopOffset = -999;
    *(int *)(g_image + 0x7e9c0) = g_nVideoPlayStarted = 0;
    memset(&g_VideoNaturalRect, 0, sizeof(g_VideoNaturalRect));
    memcpy(g_image + 0x7e9c8, &g_VideoNaturalRect, sizeof(g_VideoNaturalRect));
    *(DWORD *)(g_image + 0x753f4) = g_dwMusicThreadId = 0x112233;
    for (i = 0; i < 10; ++i) ((UINT *)(g_image + 0xc8000))[i] = g_auMusicMessageIds[i] = 3001 + i;
    memset(g_aMixerRows, 0, sizeof(g_aMixerRows));
    g_aMixerRows[mute & 1][5] = (DWORD)mute;
    memcpy(g_image + 0x63038, g_aMixerRows, sizeof(g_aMixerRows));
    g_image[0x65fe0] = g_abJoystickPresent[0] = 1;
    g_atom = g_windowCase == 1 ? 0 : g_windowCase == 2 ? 0x100 : 0xab01;
    g_windowProc[0] = (WNDPROC)(g_image + 0x2af0);
    g_windowProc[1] = AviWndProc;
}

static void SnapshotState(int side, Snapshot *s)
{
    memset(s, 0, sizeof(*s));
    s->hInstance = side ? g_hVideoInstance : *(HINSTANCE *)(g_image + 0x7e9a8);
    s->nDevice = side ? g_dwAviDeviceId : *(MCIDEVICEID *)(g_image + 0x7e9ac);
    s->nResume = side ? g_bSkipVideoNotify : g_image[0x7e9b0];
    s->nOpen = side ? g_nVideoDriverOpen : *(int *)(g_image + 0x7e9b4);
    s->hWnd = side ? g_hVideoWindow : *(HWND *)(g_image + 0x7e9b8);
    s->nTop = side ? g_nVideoDestTopOffset : *(int *)(g_image + 0x7e9bc);
    s->nPlaying = side ? g_nVideoPlayStarted : *(int *)(g_image + 0x7e9c0);
    s->rect = side ? g_VideoNaturalRect : *(MCI_DGV_RECT_PARMS *)(g_image + 0x7e9c8);
    s->nRegistered = side ? g_bAviClassAtom : g_image[0x63420];
}

static void Compare(DWORD original, DWORD current)
{
    Snapshot a, b;
    SnapshotState(0, &a);
    SnapshotState(1, &b);
    if (original != current || memcmp(&a, &b, sizeof(a)) || g_count[0] != g_count[1] ||
        memcmp(g_events[0], g_events[1], g_count[0] * sizeof(Event))) {
        fprintf(stderr, "Video mismatch: mode=%d window=%d failMci=%d missing=%d events=%d/%d result=%lu/%lu\n",
                g_dwVideoMode, g_windowCase, g_failMci, g_missingAsset, g_count[0], g_count[1], original, current);
        Fail("Retail and C video behavior differs");
    }
}

static void SetupHooks(void)
{
    struct ImportHook { const char *name; DWORD rva; void *function; } hooks[] = {
        {"ShowWindow", 0xca82c, Show}, {"PostThreadMessageA", 0xca830, ThreadMessage},
        {"DefWindowProcA", 0xca88c, Default}, {"RegisterClassA", 0xca890, Register},
        {"UpdateWindow", 0xca898, Update}, {"GetMessageA", 0xca89c, Message},
        {"CreateWindowExA", 0xca8a0, Create}, {"DispatchMessageA", 0xca8b0, Dispatch},
        {"PostQuitMessage", 0xca8b4, Quit}, {"TranslateMessage", 0xca8ec, Translate},
        {"ShowCursor", 0xca914, Cursor}, {"DestroyWindow", 0xca918, Destroy},
        {"mciSendCommandA", 0xca920, Command}, {"mciGetDeviceIDA", 0xca928, DeviceId},
        {"joyGetPosEx", 0xca92c, Joystick}
    };
    unsigned int i;
    for (i = 0; i < sizeof(hooks) / sizeof(hooks[0]); ++i) {
        *(void **)(g_image + hooks[i].rva) = hooks[i].function;
        HookImport(hooks[i].name, hooks[i].function);
    }
    *(void **)(g_image + 0xca6f4) = GetModuleHandle;
    HookRetail(0x55eb0, rand);
    HookRetail(0x55e30, sprintf);
    HookRetail(0x43380, BuildAssetPath);
    HookRetail(0x2f50, StopMusicThread);
    HookRetail(0x2c40, StartMusicThread);
    HookRetail(0x1e540, RestoreBackBuffer);
    HookRetail(0x1ea20, CaptureScreen);
    HookRetail(0x226b0, PaintDialogWindow);
    HookRetail(0x43120, ShowErrorMessage);
}

int main(int argc, char **argv)
{
    DWORD flags[] = {0, 1, 2, 4, 0x20, 0x21, 0x22, 0x24};
    UINT messages[] = {WM_NULL, WM_KEYDOWN, WM_KEYUP, WM_KEYUP, WM_LBUTTONDOWN,
                       WM_RBUTTONDOWN, WM_MBUTTONDOWN, MM_MCINOTIFY, WM_USER, WM_PAINT};
    UINT windowMessages[] = {WM_DESTROY, WM_PAINT, MM_MCINOTIFY, WM_NULL, WM_KEYDOWN, WM_USER};
    DWORD buttons[] = {0, 1, 0x80000000};
    ATOM atoms[] = {0, 1, 0x100, 0xab80};
    BYTE cached[] = {0, 1, 0x80};
    GameFn game;
    InputFn input;
    RegisterFn registerClass;
    WNDPROC windowProc;
    MSG message;
    int mode, f, variant, mute, failure, window, missing, enabled, error, button, msg, resumed, a, c;
    int nGames = 0, nInputs = 0, nClasses = 0, nWindows = 0;
    DWORD original, current;

    if (argc != 2) Fail("Usage: VIDPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    game = (GameFn)(g_image + 0x23e0);
    input = (InputFn)(g_image + 0x2b30);
    registerClass = (RegisterFn)(g_image + 0x2a80);
    windowProc = (WNDPROC)(g_image + 0x2af0);
    g_vtable[5] = (void (WINAPI *)(void))Blt;
    g_surface.lpVtbl = (IUnknownVtbl *)g_vtable;
    *(IUnknown **)(g_image + 0x75400) = g_pPrimarySurface = &g_surface;
    *(IUnknown **)(g_image + 0x753f8) = g_pBackBuffer = &g_surface;
    g_strings[0x1c0] = "Video error";
    *(char ***)(g_image + 0x75378) = g_pLocaleStrings = g_strings;
    SetupHooks();
    g_joyResult = 0;
    g_joyButtons = 0;
    for (mode = 0; mode < 3; ++mode)
    for (f = 0; f < 8; ++f)
    for (variant = 0; variant < 2; ++variant)
    for (mute = 0; mute < 3; ++mute)
    for (failure = 0; failure < 16; ++failure)
    for (window = 0; window < 5; ++window) {
        g_failMci = failure;
        g_windowCase = window;
        g_missingAsset = 0;
        g_width = (nGames & 1) ? 160 : 320;
        g_height = (nGames & 2) ? 239 : 120;
        Reset(mode, mute);
        g_side = 0; original = game("Ride", variant ? 3 : 0, flags[f]);
        g_side = 1; current = PlayVideoClip("Ride", variant ? 3 : 0, flags[f]);
        Compare(original, current);
        ++nGames;
    }
    g_failMci = 0;
    g_windowCase = 0;
    for (missing = 0; missing < 2; ++missing)
    for (f = 0; f < 8; ++f) {
        g_missingAsset = missing;
        Reset(2, 0);
        g_side = 0; original = game("Intro", 0, flags[f]);
        g_side = 1; current = PlayVideoClip("Intro", 0, flags[f]);
        Compare(original, current);
        ++nGames;
    }
    g_missingAsset = 0;
    for (enabled = 0; enabled < 2; ++enabled)
    for (error = 0; error < 2; ++error)
    for (button = 0; button < 3; ++button)
    for (msg = 0; msg < 10; ++msg)
    for (resumed = 0; resumed < 3; ++resumed) {
        Reset(2, 0);
        g_image[0x65fe0] = g_abJoystickPresent[0] = (BYTE)enabled;
        g_image[0x7e9b0] = g_bSkipVideoNotify = (BYTE)resumed;
        g_joyResult = error ? MMSYSERR_NODRIVER : 0;
        g_joyButtons = buttons[button];
        memset(&message, 0, sizeof(message));
        message.message = messages[msg];
        message.wParam = msg == 3 ? VK_SNAPSHOT : 'A';
        g_side = 0; original = (BYTE)input(&message, 0x24);
        g_side = 1; current = (BYTE)ProcessVideoInput(&message, 0x24);
        Compare(original, current);
        ++nInputs;
    }
    for (a = 0; a < 4; ++a)
    for (c = 0; c < 3; ++c) {
        Reset(2, 0);
        g_atom = atoms[a];
        g_image[0x63420] = g_bAviClassAtom = cached[c];
        g_side = 0; original = registerClass(GetModuleHandle(0));
        g_side = 1; current = RegisterAviWindowClass(GetModuleHandle(0));
        Compare(original, current);
        ++nClasses;
    }
    for (msg = 0; msg < 6; ++msg) {
        Reset(2, 0);
        g_side = 0; original = windowProc((HWND)0x1234, windowMessages[msg], 5, 6);
        g_side = 1; current = AviWndProc((HWND)0x1234, windowMessages[msg], 5, 6);
        Compare(original, current);
        ++nWindows;
    }
    printf("PASS: %d paired video-entry, %d input, %d class and %d window-callback runs; MCI packets, call traces and state agree\n",
           nGames, nInputs, nClasses, nWindows);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
