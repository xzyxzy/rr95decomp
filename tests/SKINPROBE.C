#include "RETAIL.H"
#include "../src/SKINBLIT.H"

int LoadBikerFrameTables(void);
int __fastcall ReadBikerSpriteFile(const char *, DWORD *, BikerFrame *, int);
extern DWORD g_aCopFramesBufferAlloc[4], g_aShadoCFileAlloc[4], g_aShadowFileAlloc[4], g_aBobFileSlot[4];
BYTE g_bHiResBikers, g_bPreferVxdAllocation;
int g_nMaxRacerCount = 16;

enum { PATH_EVENT = 1, OPEN_EVENT, SIZE_EVENT, ALLOC_EVENT, READ_EVENT, CLOSE_EVENT, FREE_EVENT };
enum { NO_FAILURE, HI_PATH_MISSING, BOTH_PATHS_MISSING, OPEN_FAILURE,
       ALLOC_FAILURE, READ_FAILURE, SHORT_READ };
typedef struct Event { DWORD kind, a, b, c; } Event;
typedef struct Snapshot {
    int result;
    DWORD slots[4][4];
    BikerFrame frames[4][BIKER_FRAME_COUNT];
    int nEvents;
    Event events[64];
} Snapshot;
static BYTE *g_image;
static BYTE g_fixture[4][0x8000], g_work[4][0x8000];
static DWORD g_sizes[4];
static DWORD g_rvas[4] = {0x9dea0, 0x9de70, 0x9de90, 0x9de80};
static DWORD g_frameRvas[4] = {0x9ca10, 0x9deb0, 0x9bfe0, 0x9d440};
static DWORD *g_slots[4] = {g_aBobFileSlot, g_aCopFramesBufferAlloc, g_aShadowFileAlloc, g_aShadoCFileAlloc};
static BikerFrame *g_frames[4] = {g_aBobBikerFrames, g_aCopFrames, g_aShadowFrames, g_aShadoCFrames};
static int g_counts[4] = {BIKER_FRAME_COUNT, COP_FRAME_COUNT, BIKER_FRAME_COUNT, COP_FRAME_COUNT};
static int g_side, g_failure, g_failFile, g_current, g_eventCount;
static Event g_events[64];
static char g_path[100];
static DWORD g_allocStatus;
static unsigned long g_cases;

static DWORD TextHash(const char *s)
{
    DWORD h = 2166136261UL;
    while (*s) { h ^= (BYTE)*s++; h *= 16777619UL; }
    return h;
}
static void Trace(DWORD kind, DWORD a, DWORD b, DWORD c)
{
    Event *p;
    if (g_eventCount == 64) Fail("Sprite trace overflow");
    p = &g_events[g_eventCount++];
    p->kind = kind; p->a = a; p->b = b; p->c = c;
}
static int FileIndex(const char *name)
{
    if (!strcmp(name, "Bob")) return 0;
    if (!strcmp(name, "Cop")) return 1;
    if (!strcmp(name, "Shadow")) return 2;
    if (!strcmp(name, "ShadoC")) return 3;
    Fail("Unknown sprite name");
    return 0;
}
char *__fastcall BuildAssetPath(const char *dir, const char *name, const char *ext)
{
    int hi = !strcmp(dir, "Data/Bikers/Hi");
    g_current = FileIndex(name);
    if (!hi && strcmp(dir, "Data/Bikers/Lo")) Fail("Unexpected sprite directory");
    if (strcmp(ext, ".DAT")) Fail("Unexpected sprite extension");
    Trace(PATH_EVENT, g_current, hi, TextHash(ext));
    if (g_current == g_failFile && (g_failure == BOTH_PATHS_MISSING ||
        (g_failure == HI_PATH_MISSING && hi))) return 0;
    sprintf(g_path, "%s/%s%s", dir, name, ext);
    return g_path;
}
static HANDLE WINAPI Open(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
                           DWORD creation, DWORD flags, HANDLE templateFile)
{
    if (access != GENERIC_READ || share || security || creation != OPEN_EXISTING ||
        flags != FILE_FLAG_SEQUENTIAL_SCAN || templateFile) Fail("Unexpected sprite open arguments");
    Trace(OPEN_EVENT, g_current, TextHash(path), flags);
    if (g_current == g_failFile && g_failure == OPEN_FAILURE) return INVALID_HANDLE_VALUE;
    return (HANDLE)(0x6000 + g_current);
}
static DWORD WINAPI Size(HANDLE h, DWORD *high)
{
    if (h != (HANDLE)(0x6000 + g_current) || high) Fail("Unexpected sprite size arguments");
    Trace(SIZE_EVENT, g_current, g_sizes[g_current], 0);
    return g_sizes[g_current];
}
DWORD __fastcall AllocPooledBuffer(DWORD size, BYTE backend, DWORD **output, DWORD *record)
{
    if (record != (DWORD *)output + 1 || size != g_sizes[g_current]) Fail("Unexpected sprite allocation arguments");
    Trace(ALLOC_EVENT, g_current, size, backend);
    *output = g_current == g_failFile && g_failure == ALLOC_FAILURE ? 0 : (DWORD *)g_work[g_current];
    record[0] = (DWORD)*output;
    ((BYTE *)record)[4] = backend;
    record[2] = 0x12340000 + g_current;
    return g_allocStatus;
}
static BOOL WINAPI Read(HANDLE h, void *p, DWORD size, DWORD *read, OVERLAPPED *overlapped)
{
    if (h != (HANDLE)(0x6000 + g_current) || p != g_work[g_current] ||
        size != g_sizes[g_current] || overlapped) Fail("Unexpected sprite read arguments");
    *read = size;
    if (g_current == g_failFile && g_failure == SHORT_READ) --*read;
    Trace(READ_EVENT, g_current, size, *read);
    memcpy(p, g_fixture[g_current], *read);
    return g_current != g_failFile || g_failure != READ_FAILURE;
}
static BOOL WINAPI Close(HANDLE h)
{
    if (h != (HANDLE)(0x6000 + g_current)) Fail("Unexpected sprite close handle");
    Trace(CLOSE_EVENT, g_current, 0, 0);
    return 1;
}
void __fastcall FreePooledBuffer(DWORD *record)
{
    int i;
    for (i = 0; i < 4; ++i) {
        DWORD *slot = g_side ? g_slots[i] : (DWORD *)(g_image + g_rvas[i]);
        if (record == slot + 1) {
            if (slot[0]) Fail("Sprite release must clear its output first");
            Trace(FREE_EVENT, i, record[0] != 0, ((BYTE *)record)[4]);
            record[0] = 0;
            return;
        }
    }
    Fail("Unknown sprite free record");
}
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static void Initialize(int hi, int backend)
{
    int i;
    g_eventCount = 0;
    memset(g_events, 0, sizeof(g_events));
    memset(g_work, 0x6b, sizeof(g_work));
    g_bHiResBikers = g_image[0x75384] = (BYTE)hi;
    g_bPreferVxdAllocation = g_image[0x753cc] = (BYTE)backend;
    for (i = 0; i < 4; ++i) {
        DWORD *slot = g_side ? g_slots[i] : (DWORD *)(g_image + g_rvas[i]);
        BikerFrame *frames = g_side ? g_frames[i] : (BikerFrame *)(g_image + g_frameRvas[i]);
        memset(slot, 0xa5, 16);
        slot[0] = 0;
        memset(frames, 0xa5, g_counts[i] * sizeof(BikerFrame));
    }
}
static void Run(int hi, int backend, int count, Snapshot *snapshot)
{
    int i;
    typedef int (__fastcall *ReadFn)(const char *, DWORD *, BikerFrame *, int);
    memset(snapshot, 0, sizeof(*snapshot));
    Initialize(hi, backend);
    if (count < 0) {
        snapshot->result = g_side ? LoadBikerFrameTables() : ((int (*)(void))(g_image + 0x43610))();
    } else if (g_side) {
        snapshot->result = ReadBikerSpriteFile("Bob", g_slots[0], g_frames[0], count);
    } else {
        snapshot->result = ((ReadFn)(g_image + 0x436a0))("Bob", (DWORD *)(g_image + g_rvas[0]),
                                                        (BikerFrame *)(g_image + g_frameRvas[0]), count);
    }
    for (i = 0; i < 4; ++i) {
        memcpy(snapshot->slots[i], g_side ? (void *)g_slots[i] : (void *)(g_image + g_rvas[i]), 16);
        memcpy(snapshot->frames[i], g_side ? (void *)g_frames[i] : (void *)(g_image + g_frameRvas[i]),
               g_counts[i] * sizeof(BikerFrame));
    }
    snapshot->nEvents = g_eventCount;
    memcpy(snapshot->events, g_events, sizeof(g_events));
}
static void Check(int hi, int backend, int count)
{
    Snapshot original, recompiled;
    g_side = 0; Run(hi, backend, count, &original);
    g_side = 1; Run(hi, backend, count, &recompiled);
    if (memcmp(&original, &recompiled, sizeof(original))) {
        fprintf(stderr, "Sprite load mismatch hi=%d backend=%d count=%d failure=%d file=%d status=%lu\n",
                hi, backend, count, g_failure, g_failFile, g_allocStatus);
        Fail("Sprite file/chain snapshot mismatch");
    }
    ++g_cases;
}
int main(int argc, char **argv)
{
    static const int flags[] = {0, 1, 255};
    static const int counts[] = {-1, 0, 1, 2, 45, 326};
    int i, j, k, h, b, s;
    if (argc != 2) Fail("Usage: SKINPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Hook(0x43380, BuildAssetPath);
    Hook(0x14c00, AllocPooledBuffer);
    Hook(0x14c70, FreePooledBuffer);
    *(void **)(g_image + 0xca6e0) = Open;
    *(void **)(g_image + 0xca6d0) = Size;
    *(void **)(g_image + 0xca6b4) = Read;
    *(void **)(g_image + 0xca6a8) = Close;
    HookImport("CreateFileA", Open);
    HookImport("GetFileSize", Size);
    HookImport("ReadFile", Read);
    HookImport("CloseHandle", Close);
    FlushInstructionCache(GetCurrentProcess(), g_image, 0xd8000);
    for (i = 0; i < 4; ++i) {
        BYTE *p = g_fixture[i];
        for (j = 0; j < g_counts[i]; ++j) {
            int width = (j + i) % 8;
            int height = (j * 3 + i) % 6;
            *p++ = (BYTE)width; *p++ = (BYTE)height;
            for (k = 0; k < width * height; ++k) *p++ = (BYTE)(j + k * 37);
        }
        g_sizes[i] = p - g_fixture[i];
    }
    for (g_failure = NO_FAILURE; g_failure <= SHORT_READ; ++g_failure) {
        for (g_failFile = 0; g_failFile < 4; ++g_failFile) {
            for (h = 0; h < 3; ++h) for (b = 0; b < 3; ++b) for (s = 0; s < 3; ++s) {
                g_allocStatus = s == 2 ? 0xffffffff : s;
                for (i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i) Check(flags[h], flags[b], counts[i]);
            }
        }
    }
    printf("SKINPROBE: %lu paired retail/C cases passed\n", g_cases);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}
