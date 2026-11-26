#include "RETAIL.H"
#include "../src/DISPLIST.H"

void *g_pCourseSgsChunk, *g_pCourseNodChunk;
DWORD g_adwMafBankSize[4], g_dwMafMaxScratchSize;
// Production definitions whose header prototypes now live in build-time records.
void __fastcall ScanResidencyBankSizes(struct ResidencyChunk *pChunk, DWORD *pBankSizes, DWORD *pScratchSize);

static BYTE *g_image;
static DWORD g_sgs[0x900], g_nod[64], g_pool[0x100], g_headers[16][2];
static DWORD g_sgsResult[0x900], g_nodResult[64], g_poolResult[0x100];
static DWORD g_calls[32], g_callsResult[32], g_stats[10], g_statsResult[10];
static int g_side, g_seed, g_cases, g_allocations, g_cursor, g_headerCalls;

#define FN(rva, fn, type) (g_side ? fn : (type)(g_image + (rva)))
#define GLOBAL(type, symbol, rva) (*(type *)(g_side ? (BYTE *)&symbol : g_image + (rva)))
typedef DWORD *(__cdecl *BuildFn)(void);
typedef DWORD *(__fastcall *RefreshFn)(BYTE *, DWORD);
typedef void (__fastcall *TraverseFn)(DWORD *, DWORD *);
typedef void (__fastcall *RelocateFn)(DWORD *);
typedef void (__fastcall *SetFn)(DWORD *, BYTE, BYTE);
typedef BYTE (__fastcall *GetFn)(DWORD *, BYTE, DWORD *, DWORD *);
typedef void (__fastcall *ProcessFn)(DWORD *);
typedef void (__fastcall *ScanFn)(BYTE *, DWORD *, DWORD *);

static void Check(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "Display case=%d seed=%d side=%d\n", g_cases, g_seed, g_side);
        Fail(message);
    }
}

static void Redirect(DWORD rva, void *target)
{
    BYTE *p = g_image + rva;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)target - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

void *__fastcall PoolAlloc(DWORD size)
{
    DWORD *p;
    Check(size == 0x58, "Unexpected segment allocation size");
    g_allocations++;
    if ((g_seed & 7) == 7) return 0;
    Check(g_cursor + size / 4 <= sizeof(g_pool) / 4, "Test pool overflow");
    p = g_pool + g_cursor;
    g_cursor += size / 4;
    return p;
}

DWORD *__fastcall GetFamilyChunkHeader(DWORD id)
{
    Check(id < 16 && g_headerCalls < 32, "Invalid MAF scan request");
    g_calls[g_headerCalls++] = id;
    return g_headers[id];
}

static DWORD *At(DWORD offset) { return (DWORD *)((BYTE *)g_sgs + offset); }

static void Setup(void)
{
    DWORD *segment, *lanes, *records, *hill, *events, *chunk, *node;
    BYTE *event;
    DWORD base;
    int i, j;

    memset(g_sgs, 0xa5, sizeof(g_sgs));
    memset(g_nod, 0, sizeof(g_nod));
    memset(g_pool, 0, sizeof(g_pool));
    memset(g_calls, 0, sizeof(g_calls));
    g_allocations = g_cursor = g_headerCalls = 0;
    for (i = 0; i < 16; i++) {
        g_headers[i][0] = (i * 71 + g_seed * 97) ^ (g_seed & 1 ? 0x80000000 : 0);
        g_headers[i][1] = (15 - i) * 43 + g_seed * 31;
    }
    g_sgs[2] = 3;
    g_sgs[3] = 0;
    for (i = 0; i < 3; i++) {
        segment = g_sgs + 4 + 13 * i;
        memset(segment, 0, 0x34);
        base = 0x100 + i * 0x800;
        segment[1] = base;
        segment[2] = (g_seed & 1) ? base + 0x20 : 0;
        segment[3] = (g_seed & 2) ? 0 : base + 0x40;
        segment[4] = base + 0x100;
        segment[5] = base + 0x200;
        segment[6] = base + 0x400;
        segment[7] = base + 0x600;
        segment[8] = base + 0x620;
        segment[9] = (g_seed & 4) ? 0 : base + 0x500;
        segment[10] = base + 0x640;
        segment[11] = base + 0x660;
        segment[12] = 0x1234;
        At(base)[2] = 700 + i;
        chunk = At(base + 0x40);
        chunk[2] = 6;
        for (j = 0; j < 6; j++) {
            event = (BYTE *)chunk + 0x18 + j * 12;
            event[4] = (j == 4) ? 2 : 1;
            event[5] = j % 4;
            *(DWORD *)(event + 8) = (i * 5 + j) % 16;
        }
        records = At(segment[5]);
        records[2] = (g_seed + i) % 3 + 1;
        for (j = 0; j < 3; j++) {
            records[4 + j * 9] = 0;
            records[5 + j * 9] = (g_seed & 8) ? (800 + i * 400) : 17;
            ((BYTE *)(records + j * 9))[0x1c] = 0x81;
            ((BYTE *)(records + j * 9))[0x1d] = 0xe2;
            ((BYTE *)(records + j * 9))[0x1e] = (g_seed & 16) ? 0x81 : 1;
            ((BYTE *)(records + j * 9))[0x1f] = (g_seed & 16) ? 0xe2 : 2;
        }
        lanes = At(segment[6]);
        lanes[2] = 3;
        for (j = 0; j < 3; j++) {
            lanes[4 + j * 5] = 0;
            lanes[5 + j * 5] = (g_seed & 8) ? (800 + i * 400) : 17;
            ((BYTE *)(lanes + j * 5))[0x18] = (BYTE)(0x80 + i + j);
            ((BYTE *)(lanes + j * 5))[0x19] = (BYTE)(0x90 + i + j);
            ((BYTE *)(lanes + j * 5))[0x1a] = (BYTE)(0xa0 + i + j);
            ((BYTE *)(lanes + j * 5))[0x1b] = (BYTE)(0xb0 + i + j);
        }
        if (g_seed & 32) ((BYTE *)lanes)[0x18] = 0;
        if (g_seed & 64) ((BYTE *)(lanes + 10))[0x1b] = 0;
        hill = At(segment[4]);
        hill[0] = (g_seed & 128) ? 0 : 0x5248494c;
        hill[2] = g_seed % 3 + 1;
        hill[6] = (g_seed & 8) ? (800 + i * 400) : 7;
        hill[25] = (g_seed & 16) ? 0 : 11;
        hill[44] = (g_seed & 16) ? 0 : 19;
        events = At(base + 0x500);
        events[2] = 5;
        events[3] = 0;
        for (j = 0; j < 10; j++) {
            events[5 + j * 3] = j * 80;
            events[6 + j * 3] = j * 80 + ((g_seed + j) % 4);
            events[7 + j * 3] = (BYTE)((g_seed + j) % 7 - 2);
        }
    }
    g_nod[4] = 0x20;
    node = g_nod + 8;
    node[0] = (g_seed & 1) ? COURSE_NODE_SPLIT : COURSE_NODE_MERGE;
    node[2] = 0x60;
    node[3] = 0x80;
    node[4] = 0x40;
    node[6] = node[7] = 0xa5a5a5a5;
    for (i = 0; i < 3; i++) {
        node = g_nod + 16 + i * 8;
        node[0] = COURSE_NODE_SEGMENT;
        node[2] = (g_seed & 256) ? 0x20 : 0xa0;
        node[3] = (i < 2) ? (0x60 + i * 0x20) : 0xa0;
        node[4] = i;
        node[5] = 800 + i * 400;
        node[6] = node[7] = 0xa5a5a5a5;
    }
    g_nod[40] = (g_seed & 2) ? COURSE_NODE_TYPE3 : COURSE_NODE_TYPE4;
    GLOBAL(void *, g_pCourseSgsChunk, 0x75330) = g_sgs;
    GLOBAL(void *, g_pCourseNodChunk, 0x75334) = g_nod;
    GLOBAL(int, g_nSegmentNodeVisits, 0x9e124) = 99;
    GLOBAL(int, g_nLastCourseSegmentIndex, 0x9e128) = 99;
    for (i = 0; i < 4; i++) {
        (g_side ? g_adwMafBankSize : (DWORD *)(g_image + 0x9e560))[i] = 99;
    }
    GLOBAL(DWORD, g_dwMafMaxScratchSize, 0x9e574) = 99;
}

static void Compare(void)
{
    int i;
    g_stats[0] = GLOBAL(int, g_nSegmentNodeVisits, 0x9e124);
    g_stats[1] = GLOBAL(int, g_nLastCourseSegmentIndex, 0x9e128);
    g_stats[2] = g_allocations;
    g_stats[3] = g_cursor;
    g_stats[4] = g_headerCalls;
    g_stats[5] = GLOBAL(DWORD, g_dwMafMaxScratchSize, 0x9e574);
    for (i = 0; i < 4; i++) {
        g_stats[6 + i] = (g_side ? g_adwMafBankSize : (DWORD *)(g_image + 0x9e560))[i];
    }
    if (!g_side) {
        memcpy(g_sgsResult, g_sgs, sizeof(g_sgs));
        memcpy(g_nodResult, g_nod, sizeof(g_nod));
        memcpy(g_poolResult, g_pool, sizeof(g_pool));
        memcpy(g_statsResult, g_stats, sizeof(g_stats));
        memcpy(g_callsResult, g_calls, sizeof(g_calls));
    } else {
        Check(!memcmp(g_sgsResult, g_sgs, sizeof(g_sgs)), "SGS mutation mismatch");
        Check(!memcmp(g_nodResult, g_nod, sizeof(g_nod)), "NOD mutation mismatch");
        Check(!memcmp(g_poolResult, g_pool, sizeof(g_pool)), "Allocated record mismatch");
        Check(!memcmp(g_statsResult, g_stats, sizeof(g_stats)), "Course tree globals mismatch");
        Check(!memcmp(g_callsResult, g_calls, sizeof(g_calls)), "MAF lookup sequence mismatch");
        g_cases++;
    }
}

static void TestBuild(void)
{
    DWORD *root;
    for (g_seed = 0; g_seed < 512; g_seed++) {
        for (g_side = 0; g_side < 2; g_side++) {
            Setup();
            root = FN(0x48030, FinalizeCourseTree, BuildFn)();
            Check(root == g_nod + 8, "Wrong course tree root");
            Check(GLOBAL(int, g_nSegmentNodeVisits, 0x9e124) == 3, "Shared segment visited more than once");
            FN(0x47db0, BindCourseTreeSegments, TraverseFn)(root, g_sgs);
            Check(GLOBAL(int, g_nSegmentNodeVisits, 0x9e124) == 3, "Visited guard failed");
            Compare();
        }
    }
}

static void TestBoundaries(void)
{
    DWORD *node, *segment, *lanes;
    DWORD left, right, out[2][3], banks[4], scratch;
    int missing, start, count;
    for (missing = 0; missing < 4; missing++) {
        for (start = 0; start < 2; start++) {
            for (g_side = 0; g_side < 2; g_side++) {
                g_seed = start;
                Setup();
                FN(0x48030, FinalizeCourseTree, BuildFn)();
                if (missing) {
                    segment = (DWORD *)((DWORD *)g_nod[4])[missing + 1];
                    ((DWORD *)segment[4])[6] = 0;
                }
                FN(0x47f90, ReconcileForkLaneCounts, ProcessFn)((DWORD *)g_nod[4]);
                node = g_nod + 16;
                segment = (DWORD *)node[4];
                lanes = (DWORD *)segment[6];
                if (missing) segment[6] = 0;
                left = 0x11223344;
                right = 0x55667788;
                out[g_side][0] = FN(0x47f30, GetSegmentEndLaneCounts, GetFn)(node, (BYTE)start, &left, &right);
                out[g_side][1] = left;
                out[g_side][2] = right;
                FN(0x47ef0, SetSegmentLaneCounts, SetFn)(node, 0xfe, 0x80);
                if (lanes) {
                    segment[6] = (DWORD)lanes;
                    lanes[2] = 0;
                    FN(0x47ef0, SetSegmentLaneCounts, SetFn)(node, 0xfd, 0x81);
                }
                Compare();
            }
            Check(!memcmp(out[0], out[1], sizeof(out[0])), "Endpoint result mismatch");
            Check(out[1][0] == (DWORD)!missing, "Endpoint success result incorrect");
            if (missing) Check(out[1][1] == 0x11223344 && out[1][2] == 0x55667788, "Missing table changed outputs");
        }
    }
    for (count = -1; count <= 0; count++) {
        for (g_side = 0; g_side < 2; g_side++) {
            Setup();
            g_sgs[2] = count;
            FN(0x47e50, RelocatePointers, RelocateFn)(g_sgs);
            memset(banks, 0x37, sizeof(banks));
            scratch = 0x87654321;
            FN(0x4b170, ScanResidencyBankSizes, ScanFn)(0, banks, &scratch);
            FN(0x4b170, ScanResidencyBankSizes, ScanFn)((BYTE *)g_sgs, banks, &scratch);
            Check(banks[0] == 0x37373737 && banks[3] == 0x37373737 && scratch == 0x87654321,
                  "Empty MAF scan changed maxima");
            Compare();
        }
    }
    for (count = 3; count < 8; count++) {
        for (g_side = 0; g_side < 2; g_side++) {
            Setup();
            g_nod[8] = count;
            node = FN(0x47b80, RelocateCourseTreeNode, RefreshFn)((BYTE *)g_nod, 0x20);
            Check(node == g_nod + 8 && node[1] == COURSE_NODE_RELOCATED, "Terminal relocation mismatch");
            FN(0x47db0, BindCourseTreeSegments, TraverseFn)(node, g_sgs);
            Check(node[1] == (COURSE_NODE_RELOCATED | COURSE_NODE_VISITED), "Terminal visited flag mismatch");
            Compare();
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: DISPLAYPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Redirect(0x14910, PoolAlloc);
    Redirect(0x15ad0, GetFamilyChunkHeader);
    TestBuild();
    TestBoundaries();
    printf("Course tree: %d paired retail/C cases passed\n", g_cases);
    VirtualFree(g_image, 0, MEM_RELEASE);
    return 0;
}

// What MAF.obj and DISPCEL.obj call beyond this probe: none of it runs here.
DWORD __fastcall AllocPooledBuffer(DWORD dwSize, BYTE bFlags, DWORD **ppBuffer, DWORD *pRecord) { Fail("Unexpected MAF allocation"); return 0; }
void __fastcall FreePooledBuffer(DWORD *pRecord) { Fail("Unexpected MAF release"); }
void __fastcall ResetPooledAlloc(DWORD *pRecord) { Fail("Unexpected MAF release"); }
DWORD __fastcall FreeAssetCache(void *pCache) { Fail("Unexpected MAF release"); return 0; }
void __fastcall FixupPackedImagePointers(DWORD *pData) { Fail("Unexpected MAF image fixup"); }
void __fastcall MaskTo16Bit(DWORD *pRecord) { Fail("Unexpected MAF image fixup"); }
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension) { Fail("Unexpected MAF archive load"); return 0; }
void *__fastcall LoadIndexedArchive(const char *pszPath, int nMode, char bPreferVxd, DWORD *pdwCount) { Fail("Unexpected MAF archive load"); return 0; }
int __fastcall ReleaseGameResources(int nCode) { Fail("Unexpected MAF archive load"); return 0; }
DWORD *__fastcall LoadTaggedChunkIntoBuffer(DWORD dwTag, int nFamily, DWORD **ppBuffer) { Fail("Unexpected MAF chunk load"); return 0; }
struct RenderNode *__fastcall ParseDataChunks(DWORD *pChunk, DWORD *pParent) { Fail("Unexpected MAF chunk parse"); return 0; }
int __fastcall SeekResource(DWORD dwTag, int nId) { Fail("Unexpected MAF seek"); return 0; }
char g_szDataPath[1], g_szRscExtension[1], g_szFamiliesFileName[1];
BYTE g_abFloorLog2[257];
DWORD __fastcall TryAcquireMafLock(DWORD *pValue, DWORD dwValue) { Fail("Unexpected MAF lock"); return 0; }
int __fastcall ReleaseMafLock(DWORD *pValue) { Fail("Unexpected MAF lock"); return 0; }
DWORD g_adwReciprocalTable[1024];
