#include "RETAIL.H"
#include "../src/UIRENDER.H"

char *GetBikeClassName(void);
int __fastcall LoadHorizonBitmap(const char *);
int __fastcall LoadMeterBitmap(const char *);
int __fastcall LoadHudBitmap(const char *);
DWORD __fastcall LoadBitmapToSurface(const char *, DWORD, int, IDirectDrawSurface *);
extern int g_nHorizonStripWidth, g_nHorizonHalfMaxX, g_nHorizonHalfWidth;
extern DWORD g_dwHudSurfaceRows;
BYTE g_bHiRes, g_abLocalPlayer[32];
char g_abRaceSelection[2];
#include "../src/RACESELECT.H"
IDirectDrawSurface *g_pMeterSurface, *g_pSceneSurface2, *g_pSceneSurface3, *g_pHudSurface, *g_pBackBufferDDSurface;
int g_nHorizonHeight;

enum { ALLOC_EVENT = 1, OPEN_EVENT, READ_EVENT, LOCK_EVENT, UNLOCK_EVENT,
       CLOSE_EVENT, FREE_EVENT, PATH_EVENT };
typedef struct Event { DWORD kind, a, b, c; } Event;
typedef struct Snapshot { DWORD result, pixels[5], width, half, edge, hudRows; } Snapshot;
static BYTE *g_image;
static int g_side, g_count[2], g_allocs, g_opens, g_reads, g_locks;
static Event g_events[2][64];
static IDirectDrawSurface g_surfaces[5];
static void (WINAPI *g_vtable[33])(void);
static BYTE g_work[100000], g_pixels[5][100000];
static char g_path[260];
static int g_failure, g_shortRead, g_negativePitch, g_metric;
static DWORD g_width;
static int g_height, g_target, g_course, g_bike, g_hi;

static DWORD Hash(const void *p, DWORD n)
{
    const BYTE *b = (const BYTE *)p;
    DWORD h = 2166136261UL;
    while (n--) { h ^= *b++; h *= 16777619UL; }
    return h;
}
static DWORD TextHash(const char *s) { return s ? Hash(s, strlen(s)) : 0; }
static void Trace(DWORD kind, DWORD a, DWORD b, DWORD c)
{
    Event *e;
    if (g_count[g_side] == 64) Fail("Bitmap trace overflow");
    e = &g_events[g_side][g_count[g_side]++];
    e->kind = kind; e->a = a; e->b = b; e->c = c;
}
static int SurfaceIndex(IDirectDrawSurface *p)
{
    int i;
    for (i = 0; i < 5; ++i) if (p == &g_surfaces[i]) return i;
    Fail("Unknown bitmap surface");
    return 0;
}
char IsMetricUnits(void) { return (char)g_metric; }
char *__fastcall BuildAssetPath(const char *dir, const char *name, const char *ext)
{
    Trace(PATH_EVENT, TextHash(dir), TextHash(name), TextHash(ext));
    if (!dir || !name || !ext || strlen(dir) + strlen(name) + strlen(ext) >= sizeof(g_path)) {
        Fail("Invalid dashboard asset path");
    }
    sprintf(g_path, "%s%s%s", dir, name, ext);
    return g_path;
}
HANDLE __fastcall OpenAssetFile(const char *path)
{
    ++g_opens;
    Trace(OPEN_EVENT, TextHash(path), g_opens, 0);
    return g_failure == 2 ? INVALID_HANDLE_VALUE : (HANDLE)0x2468;
}
static HLOCAL WINAPI Allocate(UINT flags, UINT n)
{
    ++g_allocs;
    Trace(ALLOC_EVENT, flags, n, g_allocs);
    if (flags != LPTR || n > sizeof(g_work)) Fail("Unexpected bitmap allocation");
    memset(g_work, 0, sizeof(g_work));
    return g_failure == 1 ? 0 : g_work;
}
static HLOCAL WINAPI Release(HLOCAL p)
{
    if (p != g_work) Fail("Incorrect bitmap release");
    Trace(FREE_EVENT, 0, 0, 0);
    return 0;
}
static BOOL WINAPI ReadAsset(HANDLE h, void *p, DWORD n, DWORD *read, OVERLAPPED *overlap)
{
    DWORD i;
    ++g_reads;
    if (h != (HANDLE)0x2468 || p != g_work || overlap || n > sizeof(g_work)) Fail("Incorrect bitmap read");
    *read = n;
    if (g_shortRead == 1 && n) --*read;
    if (g_shortRead == 2) *read = n / 2;
    if (g_shortRead == 3) *read = 0;
    Trace(READ_EVENT, n, *read, g_reads);
    for (i = 0; i < *read; ++i) g_work[i] = (BYTE)(i * 37 + g_reads * 13);
    return g_failure != 3;
}
static BOOL WINAPI Close(HANDLE h)
{
    if (h != (HANDLE)0x2468) Fail("Incorrect bitmap file close");
    Trace(CLOSE_EVENT, 0, 0, 0);
    return 1;
}
char __fastcall LockSurface(IDirectDrawSurface *surface, DDSURFACEDESC *desc)
{
    int i = SurfaceIndex(surface);
    int pitch = 728 + i * 8;
    ++g_locks;
    Trace(LOCK_EVENT, i, g_locks, 0);
    if ((g_failure == 4 && g_locks == 1) || (g_failure == 5 && g_locks == 2)) return 0;
    memset(desc, 0, sizeof(*desc));
    desc->lPitch = g_negativePitch ? -pitch : pitch;
    desc->lpSurface = g_pixels[i] + (g_negativePitch ? sizeof(g_pixels[i]) - 1024 : 16);
    return 1;
}
static HRESULT WINAPI UnlockSurface(IDirectDrawSurface *surface, void *p)
{
    if (p) Fail("Incorrect bitmap unlock argument");
    Trace(UNLOCK_EVENT, SurfaceIndex(surface), 0, 0);
    return 0;
}
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static void Initialize(void)
{
    int i;
    g_allocs = g_opens = g_reads = g_locks = 0;
    g_count[g_side] = 0;
    memset(g_pixels, 0xcd, sizeof(g_pixels));
    if (g_side) {
        g_bHiRes = (BYTE)g_hi; g_bCurrentCourseIndex = (BYTE)g_course;
        g_abLocalPlayer[4] = (BYTE)g_bike;
        g_nHorizonHeight = 5;
        g_nHorizonStripWidth = 0x1111; g_nHorizonHalfMaxX = 0x2222; g_nHorizonHalfWidth = 0x3333; g_dwHudSurfaceRows = 0x4444;
    } else {
        g_image[0x75380] = (BYTE)g_hi; g_image[0x67a6d] = (BYTE)g_course;
        g_image[0xb8a14] = (BYTE)g_bike;
        *(int *)(g_image + 0xb7ec8) = 5;
        *(int *)(g_image + 0x9e644) = 0x1111; *(int *)(g_image + 0x9e648) = 0x2222;
        *(int *)(g_image + 0x9e650) = 0x3333; *(DWORD *)(g_image + 0x9e64c) = 0x4444;
    }
    for (i = 0; i < 5; ++i) g_surfaces[i].lpVtbl = (IDirectDrawSurfaceVtbl *)g_vtable;
}
static void Run(int kind, Snapshot *s)
{
    DWORD result = 0;
    int i;
    Initialize();
    switch (kind) {
    case 0:
        result = g_side ? LoadBitmapToSurface("Fixture.BOB", g_width, g_height, &g_surfaces[g_target]) :
            ((DWORD (__fastcall *)(const char *, DWORD, int, IDirectDrawSurface *))(g_image + 0x4c5f0))
                ("Fixture.BOB", g_width, g_height, &g_surfaces[g_target]);
        break;
    case 1:
        result = g_side ? LoadHorizonBitmap("Horizon.BOB") :
            ((int (__fastcall *)(const char *))(g_image + 0x4c440))("Horizon.BOB");
        break;
    case 2:
        result = g_side ? LoadMeterBitmap("Meter.BOB") :
            ((int (__fastcall *)(const char *))(g_image + 0x4c5d0))("Meter.BOB");
        break;
    case 3:
        result = g_side ? LoadHudBitmap("Dash.BOB") :
            ((int (__fastcall *)(const char *))(g_image + 0x4c710))("Dash.BOB");
        break;
    case 4:
        if (g_side) LoadDashBackground();
        else ((void (*)(void))(g_image + 0x16310))();
        break;
    }
    s->result = result;
    for (i = 0; i < 5; ++i) s->pixels[i] = Hash(g_pixels[i], sizeof(g_pixels[i]));
    s->width = g_side ? g_nHorizonStripWidth : *(int *)(g_image + 0x9e644);
    s->edge = g_side ? g_nHorizonHalfMaxX : *(int *)(g_image + 0x9e648);
    s->half = g_side ? g_nHorizonHalfWidth : *(int *)(g_image + 0x9e650);
    s->hudRows = g_side ? g_dwHudSurfaceRows : *(DWORD *)(g_image + 0x9e64c);
}
static void Check(int kind)
{
    Snapshot s[2];
    g_side = 0; Run(kind, &s[0]);
    g_side = 1; Run(kind, &s[1]);
    if (memcmp(s, s + 1, sizeof(Snapshot)) || g_count[0] != g_count[1] ||
        memcmp(g_events[0], g_events[1], g_count[0] * sizeof(Event))) {
        fprintf(stderr, "Bitmap mismatch kind=%d hires=%d width=%lu height=%d fail=%d short=%d pitch=%d\n",
                kind, g_hi, g_width, g_height, g_failure, g_shortRead, g_negativePitch);
        Fail("Retail and C bitmap loading differ");
    }
}
int main(int argc, char **argv)
{
    static DWORD widths[] = {6, 7, 190, 640};
    static int heights[] = {0, 3, 64, 122};
    int w, h, kind, nCases = 0;
    char *a, *b;
    if (argc != 2) Fail("Usage: BITMAPPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    g_vtable[32] = (void (WINAPI *)(void))UnlockSurface;
    g_pSceneSurface2 = &g_surfaces[0]; g_pSceneSurface3 = &g_surfaces[1];
    g_pMeterSurface = &g_surfaces[2]; g_pHudSurface = &g_surfaces[3]; g_pBackBufferDDSurface = &g_surfaces[4];
    *(IDirectDrawSurface **)(g_image + 0x75418) = g_pSceneSurface2;
    *(IDirectDrawSurface **)(g_image + 0x7541c) = g_pSceneSurface3;
    *(IDirectDrawSurface **)(g_image + 0x75414) = g_pMeterSurface;
    *(IDirectDrawSurface **)(g_image + 0x75420) = g_pHudSurface;
    *(IDirectDrawSurface **)(g_image + 0x75410) = g_pBackBufferDDSurface;
    HookImport("LocalAlloc", Allocate); *(void **)(g_image + 0xca688) = Allocate;
    HookImport("LocalFree", Release); *(void **)(g_image + 0xca694) = Release;
    HookImport("ReadFile", ReadAsset); *(void **)(g_image + 0xca6b4) = ReadAsset;
    HookImport("CloseHandle", Close); *(void **)(g_image + 0xca6a8) = Close;
    Hook(0x1e060, LockSurface); Hook(0x4c420, OpenAssetFile);
    Hook(0x43380, BuildAssetPath); Hook(0x2f490, IsMetricUnits);
    FlushInstructionCache(GetCurrentProcess(), g_image, 0xd0000);
    for (g_bike = 0; g_bike < 256; ++g_bike) {
        g_image[0xb8a14] = g_abLocalPlayer[4] = (BYTE)g_bike;
        a = ((char *(*)(void))(g_image + 0x162c0))(); b = GetBikeClassName();
        if (g_bike < 15 ? strcmp(a, b) : a != b) Fail("Bike class mismatch");
        ++nCases;
    }
    g_bike = 0;
    for (g_hi = 0; g_hi < 2; ++g_hi)
        for (g_target = 3; g_target < 5; ++g_target)
        for (w = 0; w < 4; ++w) for (h = 0; h < 4; ++h)
        for (g_failure = 0; g_failure < 5; ++g_failure)
        for (g_shortRead = 0; g_shortRead < 4; ++g_shortRead)
        for (g_negativePitch = 0; g_negativePitch < 2; ++g_negativePitch) {
            g_width = widths[w]; g_height = heights[h]; Check(0); ++nCases;
        }
    for (kind = 1; kind < 4; ++kind)
        for (g_hi = 0; g_hi < 2; ++g_hi)
        for (g_failure = 0; g_failure < 6; ++g_failure)
        for (g_shortRead = 0; g_shortRead < 4; ++g_shortRead)
        for (g_negativePitch = 0; g_negativePitch < 2; ++g_negativePitch) {
            Check(kind); ++nCases;
        }
    g_failure = g_shortRead = g_negativePitch = 0;
    for (g_hi = 0; g_hi < 2; ++g_hi)
        for (g_metric = 0; g_metric < 2; ++g_metric)
        for (g_bike = 0; g_bike < 15; ++g_bike)
        for (g_course = 0; g_course < 5; ++g_course) { Check(4); ++nCases; }
    g_bike = g_course = 0;
    for (g_hi = 0; g_hi < 2; ++g_hi)
        for (g_failure = 0; g_failure < 6; ++g_failure)
        for (g_shortRead = 0; g_shortRead < 4; ++g_shortRead) { Check(4); ++nCases; }
    printf("%d paired retail/C bitmap and dashboard cases passed\n", nCases);
    return 0;
}
