#include "RETAIL.H"
#include "../src/SCRATCH.H"

WORD *__fastcall LoadScreenImage(const char *);
ScreenScratchState g_ScreenImageCache;

static BYTE *g_pRetail;
static BYTE g_frames[9][0x96000];
static DWORD g_hashes[9];
static ScreenScratchState g_snapshot;
static int g_nSide, g_nPathMode, g_nCalls[2], g_nLoads[2];
static char g_names[2][80];
static int g_nDestination[2];

static DWORD Hash(const void *data, DWORD nBytes)
{
    const BYTE *p = (const BYTE *)data;
    DWORD value = 2166136261UL;
    while (nBytes--) value = (value ^ *p++) * 16777619UL;
    return value;
}

static void Redirect(DWORD offset, void *function)
{
    BYTE *p = g_pRetail + offset;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)function - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

char *__fastcall BuildAssetPath(const char *directory, const char *name, const char *extension)
{
    int nCall = g_nCalls[g_nSide]++;
    if (strcmp(directory, "Images/") || strcmp(extension, nCall ? ".RRI" : ".JPG")) Fail("Cache path arguments differ");
    strcpy(g_names[g_nSide], name);
    if (g_nPathMode == 2 || (g_nPathMode == 1 && !nCall)) return 0;
    return "FixturePath";
}

void __fastcall LoadImageFile(const char *path, const char *name, void *pixels)
{
    int i;
    if (strcmp(path, "FixturePath") || strcmp(name, g_names[g_nSide])) Fail("Decode arguments differ");
    ++g_nLoads[g_nSide];
    for (i = 0; i < 9; ++i) if (pixels == g_frames[i]) break;
    if (i == 9) Fail("Cache selected an invalid destination");
    g_nDestination[g_nSide] = i;
    memset((BYTE *)pixels + 100, 0xaa, 67);
}

static void Reset(int side, int scenario)
{
    int i;
    g_nSide = side;
    g_nCalls[side] = g_nLoads[side] = 0;
    g_nDestination[side] = -1;
    memset(g_names[side], 0, sizeof(g_names[side]));
    memset(&g_ScreenImageCache, 0, sizeof(g_ScreenImageCache));
    for (i = 0; i < 9; ++i) {
        memset(g_frames[i], i * 17 + 3, sizeof(g_frames[i]));
        g_ScreenImageCache.records[i].nRank = (i + scenario) % 9;
        g_ScreenImageCache.records[i].pFrame = g_frames[i];
        sprintf(g_ScreenImageCache.records[i].szName, "Cached%d", i);
    }
    if (scenario & 1) g_ScreenImageCache.records[4].nRank = 0;
    g_ScreenImageCache.pAllocation = scenario == 0 ? 0 : g_frames;
    g_ScreenImageCache.nStreetSlot = 2;
    g_ScreenImageCache.nPostcardSlot = 5;
    memcpy(g_pRetail + 0x859c0, &g_ScreenImageCache, sizeof(g_ScreenImageCache));
    *(int *)(g_pRetail + 0x85ce0) = g_ScreenImageCache.nPostcardSlot;
}

int main(int argc, char **argv)
{
    int scenario, side, i, nBase, nTests = 0;
    WORD *result[2];
    char hit[32];
    const char *name;
    if (argc != 2) Fail("Expected retail executable path");
    g_pRetail = MapRetail(argv[1]);
    Redirect(0x43380, BuildAssetPath);
    Redirect(0x1e430, LoadImageFile);
    Redirect(0x575b0, strncmp);
    for (scenario = 0; scenario < 90; ++scenario) {
        sprintf(hit, "Cached%d", scenario % 9);
        name = scenario < 27 ? hit : scenario < 36 ? "Street" : scenario < 45 ? "Postcard" :
               scenario < 60 ? "Street/Track" : scenario < 75 ? "Postcard/Track" : "Uncached";
        g_nPathMode = scenario % 3;
        for (side = 0; side < 2; ++side) {
            Reset(side, scenario);
            if (side) result[side] = LoadScreenImage(name);
            else result[side] = ((WORD *(__fastcall *)(const char *))(g_pRetail + 0x1e240))(name);
            if (!side) {
                memcpy(&g_snapshot, g_pRetail + 0x859c0, sizeof(g_snapshot));
                nBase = *(int *)(g_pRetail + 0x85ce0);
                for (i = 0; i < 9; ++i) g_hashes[i] = Hash(g_frames[i], sizeof(g_frames[i]));
            } else {
                for (i = 0; i < 9; ++i) if (g_hashes[i] != Hash(g_frames[i], sizeof(g_frames[i]))) Fail("Cached pixels differ");
                if (memcmp(&g_snapshot, &g_ScreenImageCache, sizeof(g_snapshot)) || nBase != g_ScreenImageCache.nPostcardSlot) Fail("Cache metadata differs");
            }
        }
        if (result[0] != result[1] || g_nCalls[0] != g_nCalls[1] || g_nLoads[0] != g_nLoads[1] ||
            g_nDestination[0] != g_nDestination[1] || strcmp(g_names[0], g_names[1])) Fail("Cache result or calls differ");
        ++nTests;
    }
    printf("Screen-cache probes: %d paired retail/C cases passed\n", nTests);
    VirtualFree(g_pRetail, 0, MEM_RELEASE);
    return 0;
}
