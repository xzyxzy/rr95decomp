#include "RETAIL.H"
#include "../src/UIRENDER.H"
#include "../src/HUDDRAW.H"
#include "../src/MENU.H"
#include "../src/SCREENSTATE.H"
#include <io.h>
// Declared here: src's shared headers leave these out; the build supplies them to its own units.
void __fastcall DrawHudBar(int nValue, int nX, int nY);

void __stdcall CaptureScreen(void);
void CaptureGameBuffers(void);
DWORD g_dwRaceLoopActive, g_dwHudSurfaceRows;
BYTE g_bHiRes, g_bInset;
int g_dwInsetX, g_dwInsetY, g_dwScreenWidth, g_dwScreenHeight;
int g_nMatteLoadCount, g_nHorizonStripWidth, g_nHorizonHalfWidth, g_nHorizonHeight;
IDirectDrawSurface *g_pBackBufferDDSurface;
IDirectDrawPalette *g_pScreenPalette;
void __fastcall DrawDialogMessage(int, DWORD);
void __fastcall SetScreenDirty(BYTE);
void __fastcall InvalidateWindowArea(HWND, IDirectDrawSurface *, const RECT *);
void __fastcall RecordDialogWidthForMode(int, int);
extern HRGN g_hPaintUpdateRegion;
extern BYTE g_bDirtyScreenFlags;
extern HFONT g_hFontPopupMessageLarge;
extern HWND g_hPopupMessageWindow;
extern int g_nPopupMessageEraseSkips;
MenuControl g_jukeboxControls[9];
extern int g_nRestroomControlCount, g_nJukeboxControlCount;
void __fastcall RenderDialogItem(MenuControl *, MenuControl *);
void __fastcall DrawDialogText(HWND, char *, UINT, DWORD);
void __fastcall DrawTextWithEffects(HWND, HDC, COLORREF, char *);
void __fastcall DrawHotkeyText(HDC, COLORREF, char *, RECT *);
void __fastcall DrawControlHelpText(MenuControl *);
void __fastcall BuildStatusLineText(DWORD);
BYTE __fastcall TranslateControlId(DWORD);
int __fastcall BikeTypeToModelNameId(BYTE);
char *__fastcall GetBikerName(BYTE);
char *__fastcall FormatNumberedPlayerName(BYTE);
char *GetPlayerDisplayName(void);
char *__fastcall FormatFraction(const char *, int, int);
char IsMetricUnits(void);
extern BYTE g_bHudPanelRestoreDue, g_bTrackPanelRepaintPending;
extern HWND g_dwHudWindow, g_dwTrackNameWindow;
extern HFONT g_hFontSchmoozeText, g_hFontAltText;
extern HFONT g_pFontPrimary, g_pFontItemBold, g_pFontShadow, g_pFontHeader, g_pFontSmallArial;
extern int g_nDialogExtent;
extern char g_szDlgMessage[128], g_szTrackDisplayBuf[128];
char g_szDynamicText[512];
// DIALDRAW uses pooled literals for the three summaries; the probe keeps image-check copies.
char g_szBikeSummaryFormat[] = "  %s     %s%s%s%s $%u   %s%s %s  ";
char g_szPlayerSummaryFormat[] = "     %s              %s      ";
char g_szBigGameSummaryFormat[] = "     %s     %s     %s%s  $%u     ";
extern DWORD g_adwTrackLengths[25], g_adwBikePrices[15];
extern DRAWTEXTPARAMS g_DialogTextParams;
BYTE g_abLocalPlayer[32], g_bHasJoinedNetwork, g_bIsNetworkHost, g_nDialogCursorDepth;
DWORD g_dwMainThreadId, g_dwGameMode;
int g_nSelectedMusicGroup, g_dwCurrentSongIndex;
char g_szSaveFilePath[260], g_szChatLog[512], g_szLocaleDecimalSep[8], g_szLocaleMeasurement[8];

IDirectDrawSurface *g_pBackBuffer, *g_pOverlaySurface, *g_pPrimarySurface, *g_pMenuFrontSurface;
IDirectDrawSurface *g_pMeterSurface, *g_pHudSurface, *g_pSceneSurface2, *g_pSceneSurface3;
HWND g_dwMainWindow;
WORD g_awRgb555ToPixel[32768];
char g_szGamePath[256];
BYTE g_abFullBrightPalette[0x400];
char **g_pLocaleStrings;
int g_dwCurrentScreen;
MenuScreenState g_aMenuScreens[MENU_SCREEN_COUNT];
DWORD g_abNetworkChatControls[28];
MenuControl g_restroomControls[RESTROOM_CONTROL_COUNT];


typedef struct Event {
    DWORD kind, a, b, c, d, e, f;
} Event;

typedef struct Surface {
    void **vtbl;
    int id, lost, restoreFailure, lockFailure, dcFailure;
    int dcCalls;
    BYTE *pixels;
} Surface;

static Event g_events[2][1024];
static unsigned int g_nEvents[2];
static Surface g_surfaces[8], g_palette;
static int g_paletteFailure, g_indexedCapture;
static char g_hudPath[260];
static void *g_vtable[33];
static BYTE g_frames[8][480 * 1296];
static WORD g_image[640 * 480];
static BYTE g_copy[2 * 480 * 1296];
static char g_backupName[260];
static DialogRegionData g_regionSnapshot;
static char *g_strings[512];
static BYTE *g_pRetail;
static int g_nSide, g_nTests, g_nPitch, g_bImage;
static int g_nRegionKind, g_nRegionCount, g_nAccessCalls, g_nExistingFiles;
static int g_bCreateFailure, g_nWriteFailure, g_nWrites;
static int g_nMeasuredWidth, g_nMeasuredHeight;
static DDPIXELFORMAT g_format;
static RECT g_windowRect = { 7, 11, 99, 501 };
static RECT g_paintRect = { 13, 17, 119, 530 };

static void Record(DWORD kind, DWORD a, DWORD b, DWORD c, DWORD d, DWORD e, DWORD f)
{
    Event *event;
    if (g_nEvents[g_nSide] == 1024) Fail("Surface event trace overflow");
    event = &g_events[g_nSide][g_nEvents[g_nSide]++];
    event->kind = kind; event->a = a; event->b = b; event->c = c;
    event->d = d; event->e = e; event->f = f;
}

static DWORD Hash(const void *pData, DWORD nBytes)
{
    const BYTE *p = (const BYTE *)pData;
    DWORD result = 2166136261UL;
    while (nBytes--) result = (result ^ *p++) * 16777619UL;
    return result;
}

static void Redirect(void *pAddress, void *pFunction)
{
    DWORD old;
    BYTE *p = (BYTE *)pAddress;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) Fail("Cannot patch probe call boundary");
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pFunction - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    VirtualProtect(p, 5, old, &old);
}

static void Import(DWORD nOffset, const char *pszName, void *pFunction)
{
    *(void **)(g_pRetail + nOffset) = pFunction;
    HookImport(pszName, pFunction);
}

static HRESULT WINAPI IsLost(Surface *p)
{
    Record(1, p->id, p->lost, 0, 0, 0, 0);
    return p->lost;
}

static HRESULT WINAPI Restore(Surface *p)
{
    Record(2, p->id, p->restoreFailure, 0, 0, 0, 0);
    if (!p->restoreFailure) p->lost = 0;
    return p->restoreFailure;
}

static HRESULT WINAPI Lock(Surface *p, RECT *pRect, DDSURFACEDESC *pDesc, DWORD flags, HANDLE h)
{
    if (pRect || flags != 1 || h || pDesc->dwSize != 0x6c) Fail("Incorrect surface lock ABI");
    Record(3, p->id, p->lockFailure, 0, 0, 0, 0);
    if (p->lockFailure) return p->lockFailure;
    pDesc->lPitch = g_nPitch;
    pDesc->lpSurface = p->pixels;
    return 0;
}

static HRESULT WINAPI Unlock(Surface *p, void *pBits)
{
    if (pBits) Fail("Incorrect unlock argument");
    Record(4, p->id, Hash(p->pixels, 480 * 1296), 0, 0, 0, 0);
    return 0;
}

static HRESULT WINAPI GetFormat(Surface *p, DDPIXELFORMAT *pFormat)
{
    if (pFormat->dwSize != 0x20) Fail("Incorrect pixel-format size");
    Record(5, p->id, 0, 0, 0, 0, 0);
    *pFormat = g_format;
    return 0;
}

static HRESULT WINAPI Blt(Surface *p, DWORD x, DWORD y, Surface *pSource, RECT *pRect, DWORD flags)
{
    Record(6, p->id, x, y, pSource->id, pRect ? Hash(pRect, sizeof(*pRect)) : 0, flags);
    return 0;
}

static HRESULT WINAPI GetDc(Surface *p, HDC *phDc)
{
    int failure = p->dcFailure & (1 << p->dcCalls++);
    Record(7, p->id, !!failure, 0, 0, 0, 0);
    if (failure) return 1;
    *phDc = (HDC)(0x9000 + p->id);
    return 0;
}

static HRESULT WINAPI ReleaseDc(Surface *p, HDC hDc)
{
    Record(8, p->id, (DWORD)hDc, 0, 0, 0, 0);
    return 0;
}

WORD *__fastcall LoadScreenImage(const char *pszName)
{
    Record(9, Hash(pszName, strlen(pszName)), g_bImage, 0, 0, 0, 0);
    return g_bImage ? g_image : 0;
}

void __fastcall RefreshDialogFocus(HWND hWnd)
{
    Record(10, (DWORD)hWnd, 0, 0, 0, 0, 0);
}

static void ProbeRefreshDialogMessage(void) { Record(11, 0, 0, 0, 0, 0, 0); }
void LoadDashBackground(void) { Record(12, 0, 0, 0, 0, 0, 0); }

static int WINAPI Cursor(BOOL bShow)
{
    Record(13, bShow, 0, 0, 0, 0, 0);
    return 0;
}

static HCURSOR WINAPI LoadCur(HINSTANCE hInstance, LPCSTR pszId)
{
    Record(14, (DWORD)hInstance, (DWORD)pszId, 0, 0, 0, 0);
    return (HCURSOR)pszId;
}

static HCURSOR WINAPI SetCur(HCURSOR hCursor)
{
    Record(15, (DWORD)hCursor, 0, 0, 0, 0, 0);
    return 0;
}

static BOOL WINAPI Invalidate(HWND hWnd, const RECT *pRect, BOOL erase)
{
    Record(16, (DWORD)hWnd, pRect ? Hash(pRect, sizeof(*pRect)) : 0, erase, 0, 0, 0);
    return 1;
}

static int WINAPI UpdateRegion(HWND hWnd, HRGN hRegion, BOOL erase)
{
    Record(17, (DWORD)hWnd, (DWORD)hRegion, erase, 0, 0, 0);
    return g_nRegionKind;
}

static DWORD WINAPI RegionData(HRGN hRegion, DWORD size, RGNDATA *pData)
{
    DialogRegionData *p = (DialogRegionData *)pData;
    int i;
    if (size != 0xa0) Fail("Incorrect region buffer extent");
    memset(p, 0, sizeof(*p));
    p->header.nCount = g_nRegionCount;
    for (i = 0; i < g_nRegionCount; ++i) {
        p->rects[i].left = i + 1; p->rects[i].top = i + 5;
        p->rects[i].right = 31 + i; p->rects[i].bottom = 479 + i;
    }
    Record(18, (DWORD)hRegion, size, 0, 0, 0, 0);
    return size;
}

static HDC WINAPI Begin(HWND hWnd, PAINTSTRUCT *p)
{
    memset(p, 0, sizeof(*p));
    p->rcPaint = g_paintRect;
    Record(19, (DWORD)hWnd, 0, 0, 0, 0, 0);
    return (HDC)0x7000;
}

static BOOL WINAPI End(HWND hWnd, const PAINTSTRUCT *p)
{
    Record(20, (DWORD)hWnd, Hash(&p->rcPaint, sizeof(RECT)), 0, 0, 0, 0);
    return 1;
}

static int __cdecl Access(const char *pszPath, int mode)
{
    Record(21, Hash(pszPath, strlen(pszPath)), mode, 0, 0, 0, 0);
    return g_nAccessCalls++ < g_nExistingFiles ? 0 : -1;
}

static HANDLE WINAPI Create(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sec,
                            DWORD creation, DWORD attributes, HANDLE templateFile)
{
    if (sec || templateFile) Fail("Incorrect file creation arguments");
    Record(22, Hash(path, strlen(path)), access, share, creation, attributes, 0);
    return g_bCreateFailure ? INVALID_HANDLE_VALUE : (HANDLE)0x6000;
}

static BOOL WINAPI Write(HANDLE hFile, LPCVOID data, DWORD size, LPDWORD written, LPOVERLAPPED overlap)
{
    if (hFile != (HANDLE)0x6000) {
        typedef BOOL (WINAPI *WriteFn)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
        WriteFn pWrite = (WriteFn)GetProcAddress(GetModuleHandle("kernel32.dll"), "WriteFile");
        return pWrite(hFile, data, size, written, overlap);
    }
    if (overlap) Fail("Unexpected overlapped BMP write");
    if (g_indexedCapture && g_nWrites == 2 && size == 1024) {
        BYTE palette[1024];
        int i;
        memcpy(palette,data,sizeof(palette));
        // CaptureGameBuffers leaves RGBQUAD.rgbReserved unspecified in both images.
        for(i=0;i<256;++i) palette[i*4+3]=0;
        Record(23,(DWORD)hFile,size,Hash(palette,size),0,0,0);
    } else Record(23, (DWORD)hFile, size, Hash(data, size), 0, 0, 0);
    *written = size;
    return ++g_nWrites != g_nWriteFailure;
}

static BOOL WINAPI Close(HANDLE hFile)
{
    Record(24, (DWORD)hFile, 0, 0, 0, 0, 0);
    return 1;
}

static BOOL WINAPI WindowRect(HWND hWnd, RECT *p)
{
    *p = g_windowRect;
    Record(25, (DWORD)hWnd, 0, 0, 0, 0, 0);
    return 1;
}

static BOOL WINAPI Move(HWND hWnd, int x, int y, int width, int height, BOOL repaint)
{
    Record(26, (DWORD)hWnd, x, y, width, height, repaint);
    return 1;
}

static HGDIOBJ WINAPI Select(HDC hDc, HGDIOBJ hObject)
{
    Record(27, (DWORD)hDc, (DWORD)hObject, 0, 0, 0, 0);
    return (HGDIOBJ)0x1111;
}

static int WINAPI BackgroundMode(HDC hDc, int mode)
{
    Record(28, (DWORD)hDc, mode, 0, 0, 0, 0);
    return 1;
}

static COLORREF WINAPI Color(HDC hDc, COLORREF color)
{
    Record(29, (DWORD)hDc, color, 0, 0, 0, 0);
    return 0;
}

static BOOL WINAPI TextSize(HDC hDc, LPCSTR text, int size, SIZE *p)
{
    Record(30, (DWORD)hDc, Hash(text, size), size, 0, 0, 0);
    p->cx = g_nMeasuredWidth; p->cy = g_nMeasuredHeight;
    return 1;
}

static int WINAPI Draw(HDC hDc, LPSTR text, int length, RECT *rect, UINT flags, LPDRAWTEXTPARAMS params)
{
    if (length < -1) Fail("Incorrect DrawTextEx length");
    Record(31, (DWORD)hDc, Hash(text, length == -1 ? strlen(text) : length),
           Hash(rect, sizeof(*rect)), flags, params ? Hash(params, sizeof(*params)) : 0, length);
    if (flags & DT_CALCRECT) { rect->right = g_nMeasuredWidth; rect->bottom = g_nMeasuredHeight; }
    return g_nMeasuredHeight;
}

static BOOL WINAPI Offset(RECT *rect, int x, int y)
{
    Record(32, Hash(rect, sizeof(*rect)), x, y, 0, 0, 0);
    rect->left += x; rect->right += x; rect->top += y; rect->bottom += y;
    return 1;
}

static int WINAPI DrawPlain(HDC hDc, LPCSTR text, int length, RECT *rect, UINT flags)
{
    Record(33, (DWORD)hDc, Hash(text, length), length, Hash(rect, sizeof(*rect)), flags, 0);
    if (flags & DT_CALCRECT) { rect->right = g_nMeasuredWidth; rect->bottom = g_nMeasuredHeight; }
    return g_nMeasuredHeight;
}

static BOOL WINAPI Text(HDC hDc, int x, int y, LPCSTR text, int length)
{
    Record(34, (DWORD)hDc, x, y, Hash(text, length), length, 0);
    return 1;
}

static DWORD WINAPI ThreadId(void) { return 123; }

static BOOL WINAPI Post(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    Record(35, (DWORD)hWnd, msg, wParam, lParam, 0, 0);
    return 1;
}

void __fastcall RebindControls(MenuControl *pControl)
{
    Record(36, pControl->dwCtrlId, 0, 0, 0, 0, 0);
}

char *__fastcall BuildAssetPath(const char *directory, const char *name, const char *extension)
{
    Record(37, Hash(directory,strlen(directory)), Hash(name,strlen(name)), Hash(extension,strlen(extension)),0,0,0);
    sprintf(g_hudPath,"%s%s%s",directory,name,extension);
    return g_hudPath;
}
DWORD __fastcall LoadBitmapToSurface(const char *path, int width, int height, IDirectDrawSurface *surface)
{
    Record(38, Hash(path,strlen(path)),width,height,((Surface *)surface)->id,0,0);
    return 0;
}
static HRESULT WINAPI PaletteEntries(Surface *palette, DWORD flags, DWORD first, DWORD count, PALETTEENTRY *entries)
{
    DWORD i;
    if(flags || first || count!=256) Fail("Incorrect palette capture arguments");
    Record(39,palette->id,flags,first,count,g_paletteFailure,0);
    for(i=0;i<count;++i) {
        entries[i].peRed=(BYTE)i;entries[i].peGreen=(BYTE)(255-i);
        entries[i].peBlue=(BYTE)(i^0x5a);entries[i].peFlags=0xff;
    }
    return g_paletteFailure;
}

static void Reset(int side)
{
    int i;
    static DWORD offsets[8] = { 0x753f8, 0x753fc, 0x75400, 0x75404, 0x75414, 0x75420, 0x75418, 0x7541c };
    g_nSide = side;
    g_indexedCapture = g_paletteFailure = 0;
    g_nEvents[side] = 0;
    memset(g_events[side], 0, sizeof(g_events[side]));
    memset(g_frames, 0xa5, sizeof(g_frames));
    memset(g_surfaces, 0, sizeof(g_surfaces));
    for (i = 0; i < 8; ++i) {
        g_surfaces[i].vtbl = g_vtable; g_surfaces[i].id = i;
        g_surfaces[i].pixels = g_frames[i];
        *(Surface **)(g_pRetail + offsets[i]) = &g_surfaces[i];
    }
    g_pBackBuffer = (IDirectDrawSurface *)&g_surfaces[0]; g_pOverlaySurface = (IDirectDrawSurface *)&g_surfaces[1];
    g_pPrimarySurface = (IDirectDrawSurface *)&g_surfaces[2]; g_pMenuFrontSurface = (IDirectDrawSurface *)&g_surfaces[3];
    g_pMeterSurface = (IDirectDrawSurface *)&g_surfaces[4]; g_pHudSurface = (IDirectDrawSurface *)&g_surfaces[5];
    g_pSceneSurface2 = (IDirectDrawSurface *)&g_surfaces[6]; g_pSceneSurface3 = (IDirectDrawSurface *)&g_surfaces[7];
    *(IDirectDrawSurface **)(g_pRetail+0x75410)=g_pBackBufferDDSurface=(IDirectDrawSurface *)&g_surfaces[3];
    memset(&g_palette,0,sizeof(g_palette));g_palette.vtbl=g_vtable;g_palette.id=8;
    *(IDirectDrawPalette **)(g_pRetail+0x75424)=g_pScreenPalette=(IDirectDrawPalette *)&g_palette;
    *(DWORD *)(g_pRetail+0x66680)=g_dwRaceLoopActive=1;
    g_pRetail[0x75380]=g_bHiRes=0;g_pRetail[0x75390]=g_bInset=0;
    *(int *)(g_pRetail+0x75394)=g_dwInsetX=0;*(int *)(g_pRetail+0x75398)=g_dwInsetY=0;
    *(int *)(g_pRetail+0x7539c)=g_dwScreenWidth=320;*(int *)(g_pRetail+0x753a0)=g_dwScreenHeight=240;
    *(int *)(g_pRetail+0xc11e8)=g_nMatteLoadCount=0;
    *(int *)(g_pRetail+0x9e644)=g_nHorizonStripWidth=360;*(int *)(g_pRetail+0x9e650)=g_nHorizonHalfWidth=180;
    *(DWORD *)(g_pRetail+0x9e64c)=g_dwHudSurfaceRows=61;*(int *)(g_pRetail+0xb7ec8)=g_nHorizonHeight=320;
    *(HWND *)(g_pRetail + 0x753dc) = g_dwMainWindow = (HWND)0x1234;
    *(HRGN *)(g_pRetail + 0x96094) = g_hPaintUpdateRegion = (HRGN)0x5678;
    *(HFONT *)(g_pRetail + 0x9600c) = g_hFontPopupMessageLarge = (HFONT)0x2222;
    *(HWND *)(g_pRetail + 0x96c90) = g_hPopupMessageWindow = (HWND)0x3333;
    memset(&g_DialogRedrawRegion, 0, sizeof(g_DialogRedrawRegion));
    memset(g_pRetail + 0x96138, 0, sizeof(g_DialogRedrawRegion));
    strcpy(g_pBackupBuffer, "Before"); strcpy((char *)g_pRetail + 0x95f00, "Before");
    strcpy(g_szGamePath, "C:/fixture"); strcpy((char *)g_pRetail + 0xb7f30, "C:/fixture");
    g_nAccessCalls = g_nWrites = 0;
    g_nExistingFiles = g_bCreateFailure = g_nWriteFailure = 0;
    g_bImage = 0; g_nPitch = 1280;
    g_nRegionKind = COMPLEXREGION; g_nRegionCount = 3;
    g_nMeasuredWidth = 231; g_nMeasuredHeight = 29;
    g_bDirtyScreenFlags = g_pRetail[0x96130] = 0;
    *(int *)(g_pRetail + 0x6a660) = g_dwCurrentScreen = 8;
    *(int *)(g_pRetail + 0x6a398) = g_dwActiveDialogId = 123;
    *(DWORD *)(g_pRetail + 0x6a39c) = g_dwDialogFlags = 456;
    *(int *)(g_pRetail + 0x96c94) = g_nPopupMessageEraseSkips = 0;
    memset(g_abNetworkChatControls, 0, sizeof(g_abNetworkChatControls));
    memset(g_pRetail + 0x6c458, 0, sizeof(g_abNetworkChatControls));
    memset(g_restroomControls, 0, sizeof(g_restroomControls));
    memset(g_jukeboxControls, 0, sizeof(g_jukeboxControls));
    memset(g_pRetail + 0x73860, 0, sizeof(g_restroomControls));
    memset(g_pRetail + 0x74048, 0, sizeof(g_jukeboxControls));
    *(int *)(g_pRetail + 0x74668) = g_nRestroomControlCount = 13;
    *(int *)(g_pRetail + 0x7466c) = g_nJukeboxControlCount = 9;
    for (i = 0; i < 512; ++i) g_strings[i] = "Fixture text";
    g_strings[0x178] = "Credits fixture";
    g_strings[0x9f] = "Price %u";
    g_strings[0xb] = "Music %s %s";
    g_strings[0xf] = "Save %s";
    for (i = 0x15; i <= 0x19; ++i) g_strings[i] = "Length %s %s";
    g_strings[0] = 0;
    *(char ***)(g_pRetail + 0x75378) = g_pLocaleStrings = g_strings;
    *(HWND *)(g_pRetail + 0x96010) = g_dwTrackNameWindow = (HWND)0x4444;
    *(HWND *)(g_pRetail + 0x96090) = g_dwHudWindow = (HWND)0x5555;
    *(HFONT *)(g_pRetail + 0x96018) = g_pFontPrimary = (HFONT)0x6001;
    *(HFONT *)(g_pRetail + 0x9601c) = g_pFontItemBold = (HFONT)0x6002;
    *(HFONT *)(g_pRetail + 0x961dc) = g_pFontShadow = (HFONT)0x6003;
    *(HFONT *)(g_pRetail + 0x961e0) = g_pFontHeader = (HFONT)0x6004;
    *(HFONT *)(g_pRetail + 0x961e4) = g_hFontSchmoozeText = (HFONT)0x6005;
    *(HFONT *)(g_pRetail + 0x961e8) = g_hFontAltText = (HFONT)0x6006;
    *(HFONT *)(g_pRetail + 0x96204) = g_pFontSmallArial = (HFONT)0x6007;
    *(DWORD *)(g_pRetail + 0x753f0) = g_dwMainThreadId = 123;
    g_pRetail[0x96014] = g_bHudPanelRestoreDue = 0;
    g_pRetail[0x96200] = g_bTrackPanelRepaintPending = 0;
    g_pRetail[0xc5af9] = g_bIsNetworkHost = 0;
    g_pRetail[0xc5b00] = g_bHasJoinedNetwork = 0;
    g_pRetail[0x753e0] = g_nDialogCursorDepth = 0;
    *(int *)(g_pRetail + 0xc5b04) = g_nDialogExtent = -123;
    *(DWORD *)(g_pRetail + 0x753b0) = g_dwGameMode = 2;
    *(int *)(g_pRetail + 0x75370) = g_nSelectedMusicGroup = 2;
    *(int *)(g_pRetail + 0x75374) = g_dwCurrentSongIndex = 3;
    memset(g_abLocalPlayer, 0, sizeof(g_abLocalPlayer));
    g_abLocalPlayer[0] = 3; g_abLocalPlayer[1] = 2;
    g_abLocalPlayer[2] = 4; g_abLocalPlayer[4] = 7;
    *(DWORD *)&g_abLocalPlayer[8] = 1234;
    memcpy(g_pRetail + 0xb8a10, g_abLocalPlayer, sizeof(g_abLocalPlayer));
    strcpy(g_szChatLog, "Chat title\n"); strcpy((char *)g_pRetail + 0xc58c0, g_szChatLog);
    strcpy(g_szDlgMessage, "Chat entry"); strcpy((char *)g_pRetail + 0xc5840, g_szDlgMessage);
    strcpy(g_szTrackDisplayBuf, "Previous"); strcpy((char *)g_pRetail + 0x960a0, g_szTrackDisplayBuf);
    strcpy(g_szDynamicText, "Previous length"); strcpy((char *)g_pRetail + 0x96a18, g_szDynamicText);
    strcpy(g_szSaveFilePath, "Fixture.sav"); strcpy((char *)g_pRetail + 0xb8900, g_szSaveFilePath);
    strcpy(g_szLocaleDecimalSep, "."); strcpy((char *)g_pRetail + 0x97240, g_szLocaleDecimalSep);
    strcpy(g_szLocaleMeasurement, "0"); strcpy((char *)g_pRetail + 0x97248, g_szLocaleMeasurement);
    g_windowRect.left = 7; g_windowRect.top = 11; g_windowRect.right = 99; g_windowRect.bottom = 501;
    g_format.dwSize = sizeof(g_format);
    g_format.dwRBitMask = 0xf800; g_format.dwGBitMask = 0x7e0; g_format.dwBBitMask = 0x1f;
}

static void Compare(const char *name, int scenario)
{
    unsigned int i;
    if (g_nEvents[0] != g_nEvents[1] || memcmp(g_events[0], g_events[1], g_nEvents[0] * sizeof(Event))) {
        fprintf(stderr, "%s scenario %d: trace lengths %u/%u\n", name, scenario, g_nEvents[0], g_nEvents[1]);
        for (i = 0; i < g_nEvents[0] || i < g_nEvents[1]; ++i) {
            if (memcmp(&g_events[0][i], &g_events[1][i], sizeof(Event))) {
                fprintf(stderr, "event %u: retail %lu %lu %lu %lu %lu %lu %lu / C %lu %lu %lu %lu %lu %lu %lu\n", i,
                        g_events[0][i].kind, g_events[0][i].a, g_events[0][i].b, g_events[0][i].c,
                        g_events[0][i].d, g_events[0][i].e, g_events[0][i].f,
                        g_events[1][i].kind, g_events[1][i].a, g_events[1][i].b, g_events[1][i].c,
                        g_events[1][i].d, g_events[1][i].e, g_events[1][i].f);
                break;
            }
        }
        Fail("Retail/C trace mismatch");
    }
    ++g_nTests;
}

static void TestHudSurfaces(void)
{
    static const int values[] = {-257,-1,0,1,2,7,30,31,63,255};
    static const int widths[] = {6,7,31,320};
    static const int heights[] = {0,1,5,240};
    int kind, scenario, side, value, x, y, width, height, i;

    for(kind=0;kind<4;++kind) for(scenario=0;scenario<1024;++scenario) {
        for(side=0;side<2;++side) {
            Reset(side);
            *(DWORD *)(g_pRetail+0x66680)=g_dwRaceLoopActive=scenario%3;
            g_pRetail[0x75380]=g_bHiRes=(BYTE)(scenario&1);
            g_pRetail[0x75390]=g_bInset=(BYTE)(scenario&2);
            *(int *)(g_pRetail+0x75394)=g_dwInsetX=g_bInset?160:0;
            *(int *)(g_pRetail+0x75398)=g_dwInsetY=g_bInset?120:0;
            *(int *)(g_pRetail+0x7539c)=g_dwScreenWidth=g_bHiRes?640:320;
            *(int *)(g_pRetail+0x753a0)=g_dwScreenHeight=g_bHiRes?480:240;
            *(int *)(g_pRetail+0x9e644)=g_nHorizonStripWidth=g_bHiRes?720:360;
            *(int *)(g_pRetail+0x9e650)=g_nHorizonHalfWidth=g_nHorizonStripWidth/2;
            *(DWORD *)(g_pRetail+0x9e64c)=g_dwHudSurfaceRows=scenario%128;
            *(int *)(g_pRetail+0xc11e8)=g_nMatteLoadCount=(scenario/7)%5-1;
            g_surfaces[3].lost=!!(scenario&4);g_surfaces[6].lost=!!(scenario&8);
            g_surfaces[6].restoreFailure=!!(scenario&16);
            value=values[scenario%10];x=scenario%133-17;y=scenario%101-24;
            if(kind==0) {
                x=scenario*3-1440;
                if(side) DrawHorizonBitmap(x,y);
                else ((void (__fastcall *)(int,int))(g_pRetail+0x4c800))(x,y);
                Record(40,side?g_nMatteLoadCount:*(int *)(g_pRetail+0xc11e8),0,0,0,0,0);
            } else if(kind==1) {
                if(side) RenderHudOverlay();else ((void (*)(void))(g_pRetail+0x4c9c0))();
            } else if(kind==2) {
                if(side) DrawHudElement(value,x,y,(char)(scenario&32));
                else ((void (__fastcall *)(int,int,int,char))(g_pRetail+0x4ca50))(value,x,y,(char)(scenario&32));
            } else {
                if(side) DrawHudBar(value,x,y);
                else ((void (__fastcall *)(int,int,int))(g_pRetail+0x4cc50))(value,x,y);
            }
        }
        Compare("HUD/sky surface blits",kind*1024+scenario);
    }
    for(scenario=0;scenario<128;++scenario) {
        for(side=0;side<2;++side) {
            Reset(side);g_indexedCapture=1;
            g_pRetail[0x75380]=g_bHiRes=(BYTE)(scenario&1);
            g_pRetail[0x75390]=g_bInset=(BYTE)(scenario&2);
            *(int *)(g_pRetail+0x7539c)=g_dwScreenWidth=widths[(scenario/4)%4];
            *(int *)(g_pRetail+0x753a0)=g_dwScreenHeight=heights[(scenario/16)%4];
            width=g_bHiRes||g_bInset?640:g_dwScreenWidth;
            height=g_bHiRes||g_bInset?480:g_dwScreenHeight;
            g_nPitch=width+9;
            for(i=0;i<g_nPitch*height;++i) g_frames[3][i]=(BYTE)(i*13+scenario);
            if((scenario&64) && height) {
                g_surfaces[3].pixels+=g_nPitch*(height-1);g_nPitch=-g_nPitch;
            }
            g_paletteFailure=!!(scenario&4);g_surfaces[3].lockFailure=!!(scenario&8);
            g_bCreateFailure=!!(scenario&16);g_nWriteFailure=scenario&32?3:0;
            for(i=0;i<1024;++i) g_abFullBrightPalette[i]=(BYTE)(i*7+17);
            memcpy(g_pRetail+0xb8490,g_abFullBrightPalette,1024);
            if(side) CaptureGameBuffers();else ((void (*)(void))(g_pRetail+0x1e710))();
        }
        Compare("indexed game capture",scenario);
    }
}

int main(int argc, char **argv)
{
    int i, j, side, scenario, flags, width, mode;
    DDSURFACEDESC desc;
    char result[2];
    BYTE palette[1024];
    RECT rect = { 23, 29, 137, 490 };
    if (argc != 2) Fail("Expected retail executable path");
    g_pRetail = MapRetail(argv[1]);
    g_vtable[4] = PaletteEntries;
    g_vtable[7] = Blt; g_vtable[17] = GetDc; g_vtable[21] = GetFormat;
    g_vtable[24] = IsLost; g_vtable[25] = Lock; g_vtable[26] = ReleaseDc;
    g_vtable[27] = Restore; g_vtable[32] = Unlock;
    for (i = 0; i < 640 * 480; ++i) g_image[i] = (WORD)((i * 131 + 17) & 32767);
    for (i = 0; i < 32768; ++i) g_awRgb555ToPixel[i] = (WORD)((i << 1) ^ (i >> 3));
    memcpy(g_pRetail + 0x85df8, g_awRgb555ToPixel, sizeof(g_awRgb555ToPixel));
    memset(palette, 0x5a, sizeof(palette));
    Redirect(g_pRetail + 0x1e240, LoadScreenImage);
    Redirect(g_pRetail + 0x21cf0, RefreshDialogFocus);
    Redirect(g_pRetail + 0x1f750, ProbeRefreshDialogMessage);
    Redirect(RefreshDialogMessage, ProbeRefreshDialogMessage);
    Redirect(g_pRetail + 0x16310, LoadDashBackground);
    Redirect(g_pRetail + 0x43380, BuildAssetPath); Redirect(g_pRetail + 0x4c5f0, LoadBitmapToSurface);
    Redirect(g_pRetail + 0x55db0, malloc); Redirect(g_pRetail + 0x55d90, free);
    Redirect(g_pRetail + 0x55e30, sprintf); Redirect(g_pRetail + 0x61640, Access);
    Redirect(_access, Access);
    Import(0xca914, "ShowCursor", Cursor); Import(0xca83c, "LoadCursorA", LoadCur);
    Import(0xca8d0, "SetCursor", SetCur); Import(0xca8cc, "InvalidateRect", Invalidate);
    Import(0xca844, "GetUpdateRgn", UpdateRegion); Import(0xca5e0, "GetRegionData", RegionData);
    Import(0xca840, "BeginPaint", Begin); Import(0xca8dc, "EndPaint", End);
    Import(0xca6e0, "CreateFileA", Create); Import(0xca6c0, "WriteFile", Write);
    Import(0xca6a8, "CloseHandle", Close); Import(0xca8c4, "GetWindowRect", WindowRect);
    Import(0xca834, "MoveWindow", Move); Import(0xca610, "SelectObject", Select);
    Import(0xca614, "SetBkMode", BackgroundMode); Import(0xca5d4, "SetTextColor", Color);
    Import(0xca5d8, "GetTextExtentPoint32A", TextSize); Import(0xca8e8, "DrawTextExA", Draw);
    Import(0xca8c0, "OffsetRect", Offset);
    Import(0xca8c8, "DrawTextA", DrawPlain); Import(0xca5dc, "TextOutA", Text);
    Import(0xca6b8, "GetCurrentThreadId", ThreadId); Import(0xca884, "PostMessageA", Post);
    Redirect(g_pRetail + 0x0e690, RebindControls);
    if (memcmp(g_pRetail + 0x68f58, g_adwTrackLengths, sizeof(g_adwTrackLengths)) ||
        memcmp(g_pRetail + 0x68fc0, g_adwBikePrices, sizeof(g_adwBikePrices)) ||
        memcmp(g_pRetail + 0x6a668, &g_DialogTextParams, sizeof(g_DialogTextParams)) ||
        strcmp((char *)g_pRetail + 0x6b058, g_szBikeSummaryFormat) ||
        strcmp((char *)g_pRetail + 0x6b07c, g_szPlayerSummaryFormat) ||
        strcmp((char *)g_pRetail + 0x6b09c, g_szBigGameSummaryFormat)) Fail("Text constants differ from retail image");

    for (scenario = 0; scenario < 32; ++scenario) {
        for (side = 0; side < 2; ++side) {
            Reset(side);
            i = scenario % 8;
            g_surfaces[i].lost = (scenario / 8) & 1;
            g_surfaces[i].restoreFailure = scenario / 16;
            if (side) RestoreLostSurface((IDirectDrawSurface *)&g_surfaces[i]);
            else ((void (__fastcall *)(IDirectDrawSurface *))(g_pRetail + 0x1df60))((IDirectDrawSurface *)&g_surfaces[i]);
        }
        Compare("restore", scenario);
    }
    for (scenario = 0; scenario < 6; ++scenario) {
        for (side = 0; side < 2; ++side) {
            Reset(side);
            memset(&desc, 0x5c, sizeof(desc));
            g_surfaces[3].lockFailure = scenario / 2;
            if (side) result[side] = LockSurface(scenario & 1 ? g_pMenuFrontSurface : 0, &desc);
            else result[side] = ((char (__fastcall *)(IDirectDrawSurface *, DDSURFACEDESC *))(g_pRetail + 0x1e060))
                                      (scenario & 1 ? g_pMenuFrontSurface : 0, &desc);
        }
        if (result[0] != result[1]) Fail("Lock return differs");
        Compare("lock", scenario);
    }
    for (scenario = 0; scenario < 48; ++scenario) {
        for (side = 0; side < 2; ++side) {
            Reset(side);
            g_bImage = scenario & 1;
            g_nPitch = scenario & 2 ? 1296 : 1280;
            g_surfaces[0].lockFailure = !!(scenario & 4);
            g_surfaces[1].lockFailure = !!(scenario & 8);
            if (side) RestoreBackBuffer(scenario < 32 ? "Fixture" : 0, scenario & 16 ? 0 : g_pBackBuffer);
            else ((void (__fastcall *)(const char *, void *))(g_pRetail + 0x1e540))
                     (scenario < 32 ? "Fixture" : 0, scenario & 16 ? 0 : g_pBackBuffer);
            if (!side) {
                memcpy(g_copy, g_frames[0], sizeof(g_copy));
                strcpy(g_backupName, (char *)g_pRetail + 0x95f00);
            } else if (memcmp(g_copy, g_frames[0], sizeof(g_copy)) ||
                       strcmp(g_pBackupBuffer, g_backupName)) Fail("Menu pixels or cache name differ");
        }
        Compare("backbuffer", scenario);
    }
    for (scenario = 0; scenario < 24; ++scenario) {
        for (side = 0; side < 2; ++side) {
            Reset(side);
            g_nRegionKind = scenario % 4; g_nRegionCount = scenario % 9;
            if (side) PaintDialogWindow(g_dwMainWindow);
            else ((void (__fastcall *)(HWND))(g_pRetail + 0x226b0))(g_dwMainWindow);
            if (!side) memcpy(&g_regionSnapshot, g_pRetail + 0x96138, sizeof(g_regionSnapshot));
        }
        if (memcmp(&g_DialogRedrawRegion, &g_regionSnapshot, sizeof(g_DialogRedrawRegion))) Fail("Paint region differs");
        Compare("paint", scenario);
    }
    for (scenario = 0; scenario < 40; ++scenario) {
        for (side = 0; side < 2; ++side) {
            Reset(side);
            g_nExistingFiles = scenario % 4; g_bCreateFailure = scenario % 5 == 0;
            g_nWriteFailure = scenario % 5;
            if (side) CaptureScreenshot(8, 6, scenario & 1 ? 8 : 24, scenario & 1 ? palette : 0, g_image);
            else ((void (__fastcall *)(int, int, int, const void *, const void *))(g_pRetail + 0x1e880))
                       (8, 6, scenario & 1 ? 8 : 24, scenario & 1 ? palette : 0, g_image);
        }
        Compare("BMP", scenario);
    }
    for (scenario = 0; scenario < 12; ++scenario) {
        for (side = 0; side < 2; ++side) {
            Reset(side);
            memcpy(g_frames[3], g_image, sizeof(g_image));
            g_surfaces[3].lockFailure = scenario & 1;
            if (scenario & 2) g_format.dwRBitMask = 0x7c00, g_format.dwGBitMask = 0x3e0;
            if (scenario & 4) g_format.dwRBitMask = 0x1f, g_format.dwBBitMask = 0x7c00;
            g_nPitch = scenario & 8 ? 1296 : 1280;
            if (side) CaptureScreen();
            else ((void (__cdecl *)(void))(g_pRetail + 0x1ea20))();
        }
        Compare("capture", scenario);
    }
    for (scenario = 0; scenario < 8; ++scenario) {
        for (side = 0; side < 2; ++side) {
            Reset(side);
            *(int *)(g_pRetail + 0x6a660) = g_dwCurrentScreen = scenario & 4 ? 34 : 8;
            if (side) InvalidateWindowArea(scenario & 1 ? g_dwMainWindow : 0, g_pBackBuffer, scenario & 2 ? &rect : 0);
            else ((void (__fastcall *)(HWND, IDirectDrawSurface *, const RECT *))(g_pRetail + 0x1fb90))
                       (scenario & 1 ? g_dwMainWindow : 0, g_pBackBuffer, scenario & 2 ? &rect : 0);
            if (!side) memcpy(&g_regionSnapshot, g_pRetail + 0x96138, sizeof(g_regionSnapshot));
        }
        if (memcmp(&g_DialogRedrawRegion, &g_regionSnapshot, sizeof(g_DialogRedrawRegion))) Fail("Invalid region differs");
        Compare("invalidate", scenario);
    }
    for (scenario = 0; scenario < 48; ++scenario) {
        for (side = 0; side < 2; ++side) {
            Reset(side);
            mode = 15 + scenario % 4; width = (scenario / 4) * 40 - 40;
            for (i = 0; i < 13; ++i) {
                g_restroomControls[i].nW = i & 1 ? 88 : 0;
                *(int *)(g_pRetail + 0x73860 + i * 0x38 + 0x14) = g_restroomControls[i].nW;
            }
            if (side) RecordDialogWidthForMode(mode, width);
            else ((void (__fastcall *)(int, int))(g_pRetail + 0x459f0))(mode, width);
            if (!side) memcpy(g_copy, g_pRetail + 0x73860, sizeof(g_restroomControls)),
                       memcpy(g_copy + sizeof(g_restroomControls), g_pRetail + 0x74048, sizeof(g_jukeboxControls));
        }
        if (memcmp(g_copy, g_restroomControls, sizeof(g_restroomControls)) ||
            memcmp(g_copy + sizeof(g_restroomControls), g_jukeboxControls, sizeof(g_jukeboxControls))) Fail("Widths differ");
        Compare("width", scenario);
    }
    for (scenario = 0; scenario < 8; ++scenario) for (flags = 0; flags < 8; ++flags)
    for (width = 0; width < 3; ++width) {
        int state[5];
        // Retail leaves SIZE.cy uninitialized for credits without centered/fixed layout.
        if (scenario >= 4 && scenario < 7 && !(flags & 5)) continue;
        for (side = 0; side < 2; ++side) {
            Reset(side);
            g_surfaces[2].dcFailure = scenario & 3;
            g_nMeasuredWidth = width == 0 ? 111 : width == 1 ? 267 : 640;
            i = scenario & 4 ? 0x178 : 6;
            if (scenario == 3) i = 0;
            if (scenario == 7) {
                *(DWORD *)(g_pRetail + 0x6c458) = g_abNetworkChatControls[0] = 1;
                *(DWORD *)(g_pRetail + 0x6c464) = g_abNetworkChatControls[3] = 316;
            }
            if (side) DrawDialogMessage(i, flags);
            else ((void (__fastcall *)(int, DWORD))(g_pRetail + 0x1f770))(i, flags);
            if (!side) {
                state[0] = *(int *)(g_pRetail + 0x6a398); state[1] = *(int *)(g_pRetail + 0x6a39c);
                state[2] = *(int *)(g_pRetail + 0x96c94); state[3] = g_pRetail[0x96130];
            } else if (state[0] != g_dwActiveDialogId || (DWORD)state[1] != g_dwDialogFlags ||
                       state[2] != g_nPopupMessageEraseSkips || state[3] != g_bDirtyScreenFlags) Fail("Message globals differ");
        }
        Compare("message", scenario * 100 + flags * 10 + width);
    }
    for (i = 0; i < 4; ++i) for (j = 0; j < 256; ++j) {
        for (side = 0; side < 2; ++side) {
            Reset(side);
            *(int *)(g_pRetail + 0x6a660) = g_dwCurrentScreen = i + 6;
            if (side) SetScreenDirty((BYTE)j);
            else ((void (__fastcall *)(BYTE))(g_pRetail + 0x1fb70))((BYTE)j);
            if (!side) result[0] = g_pRetail[0x96130];
        }
        if ((BYTE)result[0] != g_bDirtyScreenFlags) Fail("Dirty flags differ");
        Compare("dirty", i * 256 + j);
    }
    printf("Surface/BMP/dialog probes: %d paired retail/C cases passed\n", g_nTests);
    g_nTests = 0;
    for (scenario = 0; scenario < 768; ++scenario) {
        static DWORD textFlags[] = { 0, 8, 0x80, 0x100, 0x800, 0x1080, 0x1008, 0x2004 };
        int state[2];
        for (side = 0; side < 2; ++side) {
            HWND hWnd;
            char szText[] = "Text fixture";
            Reset(side);
            hWnd = scenario & 1 ? g_dwHudWindow : g_dwTrackNameWindow;
            g_surfaces[2].dcFailure = (scenario >> 1) & 3;
            *(int *)(g_pRetail + 0x96c94) = g_nPopupMessageEraseSkips = (scenario >> 6) % 3;
            g_pRetail[0x96014] = g_bHudPanelRestoreDue = (BYTE)((scenario >> 7) & 1);
            g_pRetail[0x96200] = g_bTrackPanelRepaintPending = (BYTE)((scenario >> 8) & 1);
            *(int *)(g_pRetail + 0x6a660) = g_dwCurrentScreen = scenario % 3 == 0 ? 26 : scenario % 3 == 1 ? 11 : 8;
            flags = textFlags[(scenario >> 3) & 7];
            if (side) DrawDialogText(hWnd, scenario % 13 ? szText : 0, scenario % 2 ? 0x4852 : 0x4850, flags);
            else ((void (__fastcall *)(HWND, char *, UINT, DWORD))(g_pRetail + 0x20470))
                (hWnd, scenario % 13 ? szText : 0, scenario % 2 ? 0x4852 : 0x4850, flags);
            if (!side) { state[0] = *(int *)(g_pRetail + 0x96c94); state[1] = *(int *)(g_pRetail + 0xc5b04); }
            else if (state[0] != g_nPopupMessageEraseSkips || state[1] != g_nDialogExtent) Fail("Dialog text state differs");
        }
        Compare("dialog text", scenario);
    }
    for (scenario = 0; scenario < 288; ++scenario) {
        static COLORREF colors[] = { 0x80e1e1, 0xffffff, 0xf0ffde, 0xa0a0a0 };
        for (side = 0; side < 2; ++side) {
            char *text;
            Reset(side);
            switch (scenario % 9) {
            case 0: text = 0; break;
            case 1: text = ""; break;
            case 2: text = side ? g_szDlgMessage : (char *)g_pRetail + 0xc5840; break;
            case 3: text = side ? g_szChatLog : (char *)g_pRetail + 0xc58c0; g_nMeasuredHeight = 540; break;
            case 4: text = "\x1a" "Up\x01" "Down\x02" "Left\x03" "Right\x04" "End"; break;
            case 5: text = "\x1a\x01\x02\x03\x04"; break;
            case 6: text = "\x1a" "No glyphs"; break;
            case 7: text = "\x1a"; break;
            default: text = "Normal"; break;
            }
            if (scenario & 8) g_windowRect.left = 0, g_windowRect.right = 640;
            *(int *)(g_pRetail + 0x6a660) = g_dwCurrentScreen = scenario & 16 ? 34 : 8;
            g_pRetail[0x753e0] = g_nDialogCursorDepth = (BYTE)!!(scenario & 32);
            if (side) DrawTextWithEffects(g_dwMainWindow, (HDC)0x9002, colors[(scenario / 9) % 4], text);
            else ((void (__fastcall *)(HWND, HDC, COLORREF, char *))(g_pRetail + 0x1ff80))
                (g_dwMainWindow, (HDC)0x9002, colors[(scenario / 9) % 4], text);
        }
        Compare("text effects", scenario);
    }
    for (scenario = 0; scenario < 128; ++scenario) {
        for (side = 0; side < 2; ++side) {
            Reset(side);
            *(DWORD *)(g_pRetail + 0x753b0) = g_dwGameMode = scenario % 4;
            g_pRetail[0xb8a14] = g_abLocalPlayer[4] = (BYTE)(scenario % 15);
            g_pRetail[0xb8a12] = g_abLocalPlayer[2] = (BYTE)(scenario % 5);
            if (scenario & 1) {
                strcpy((char *)&g_abLocalPlayer[12], "Custom");
                strcpy((char *)g_pRetail + 0xb8a1c, "Custom");
            }
            if (scenario & 2) strcpy(g_szSaveFilePath, "BareName"), strcpy((char *)g_pRetail + 0xb8900, "BareName");
            flags = (scenario % 16) << 8;
            if (side) BuildStatusLineText(flags);
            else ((void (__fastcall *)(DWORD))(g_pRetail + 0x208d0))(flags);
            if (!side) strcpy((char *)g_copy, (char *)g_pRetail + 0x960a0);
            else if (strcmp((char *)g_copy, g_szTrackDisplayBuf)) Fail("Track panel text differs");
        }
        Compare("track text", scenario);
    }
    for (scenario = 0; scenario < 100; ++scenario) {
        MenuControl control;
        for (side = 0; side < 2; ++side) {
            Reset(side);
            memset(&control, 0, sizeof(control));
            control.dwCtrlId = 0x10 + scenario % 5;
            control.dwHelpId = 0x20; control.dwFlags = 0x4004; control.dwDrawFlags = 0x4850;
            g_pRetail[0xb8a12] = g_abLocalPlayer[2] = (BYTE)((scenario / 5) % 5);
            g_pRetail[0x97248] = g_szLocaleMeasurement[0] = scenario & 1 ? '0' : '1';
            g_pRetail[0x97240] = g_szLocaleDecimalSep[0] = scenario & 2 ? ',' : '.';
            if (side) DrawControlHelpText(&control);
            else ((void (__fastcall *)(MenuControl *))(g_pRetail + 0x20810))(&control);
            if (!side) strcpy((char *)g_copy, (char *)g_pRetail + 0x96a18);
            else if (strcmp((char *)g_copy, g_szDynamicText)) Fail("Course distance text differs");
        }
        Compare("distance", scenario);
    }
    for (scenario = 0; scenario < 1024; ++scenario) {
        static DWORD controlFlags[] = { 0, 1, 2, 4, 0x10, 0x20, 0x40, 0x100, 0x200, 0x400,
                                       0x800, 0x2000, 0x10000, 0x20000, 0x40000, 0x80000 };
        MenuControl control, other;
        BYTE state[3];
        for (side = 0; side < 2; ++side) {
            Reset(side);
            memset(&control, 0, sizeof(control)); memset(&other, 0, sizeof(other));
            control.hWnd = (HWND)0x3333; control.dwFlags = controlFlags[scenario % 16];
            control.bEnabled = (BYTE)!!(scenario & 16);
            control.dwCtrlId = scenario & 512 ? 0xb8 : scenario & 256 ? 0x177 : 0xef;
            if (scenario % 29 == 0) control.dwCtrlId = 0;
            control.dwHelpId = 0x81; control.dwDrawFlags = 0x4850;
            g_pRetail[0x96014] = g_bHudPanelRestoreDue = (BYTE)!!(scenario & 64);
            g_pRetail[0x96200] = g_bTrackPanelRepaintPending = (BYTE)!!(scenario & 128);
            g_pRetail[0xc5af9] = g_bIsNetworkHost = (BYTE)!!(scenario & 256);
            g_pRetail[0xc5b00] = g_bHasJoinedNetwork = (BYTE)!!(scenario & 512);
            g_surfaces[2].dcFailure = scenario % 7 == 0 ? 3 : 0;
            if (scenario % 31 == 0) *(DWORD *)(g_pRetail + 0x753f0) = g_dwMainThreadId = 456;
            if (side) RenderDialogItem(scenario % 17 ? &control : 0, scenario & 32 ? &control : &other);
            else ((void (__fastcall *)(MenuControl *, MenuControl *))(g_pRetail + 0x1fc90))
                (scenario % 17 ? &control : 0, scenario & 32 ? &control : &other);
            if (!side) state[0] = g_pRetail[0x96014], state[1] = g_pRetail[0x96200], state[2] = g_pRetail[0x96130];
            else if (state[0] != g_bHudPanelRestoreDue || state[1] != g_bTrackPanelRepaintPending || state[2] != g_bDirtyScreenFlags)
                Fail("Control render state differs");
        }
        Compare("control", scenario);
    }
    for (i = 0; i < 256; ++i) {
        Reset(0);
        if (TranslateControlId(i) != ((BYTE (__fastcall *)(DWORD))(g_pRetail + 0x1ff00))(i) ||
            BikeTypeToModelNameId((BYTE)i) != ((int (__fastcall *)(BYTE))(g_pRetail + 0x20aa0))((BYTE)i))
            Fail("Bike id mapping differs");
        if (i <= 8) {
            if (strcmp(GetBikerName((BYTE)i), ((char *(__fastcall *)(BYTE))(g_pRetail + 0x1bf90))((BYTE)i)))
                Fail("Biker name differs");
        } else if (GetBikerName((BYTE)i) != ((char *(__fastcall *)(BYTE))(g_pRetail + 0x1bf90))((BYTE)i))
            Fail("Biker default differs");
        if (strcmp(FormatNumberedPlayerName((BYTE)i), ((char *(__fastcall *)(BYTE))(g_pRetail + 0x1c030))((BYTE)i)))
            Fail("Generated name differs");
        ++g_nTests;
    }
    TestHudSurfaces();
    printf("Control/text probes: %d paired retail/C cases passed\n", g_nTests);
    VirtualFree(g_pRetail, 0, MEM_RELEASE);
    return 0;
}
