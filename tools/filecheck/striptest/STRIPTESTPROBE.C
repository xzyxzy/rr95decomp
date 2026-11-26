// Paired comparison of the reconstructed reverse-strip test with the secondary image's copy. The
// secondary image is mapped privately and two of its procedures run: the reverse-strip test at
// 0x00474960 and, as the harness's own control, IsForwardStrip's counterpart at 0x00474950, which is
// paired with retail's function. Neither calls anything, so no jump is redirected. A case hands each
// side the same pointer, stated relative to that side's own two strips.
#include "../../../tests/RETAIL.H"
#define RR_TRACK_RECORDS
#include "../../../src/TILEFORK.H"
#include "../../../src/TILECORE.H"

BYTE __fastcall IsReverseStrip(struct TileStrip *pStrip);
void __fastcall PoolFree(void *pAllocation);

#define IMAGE_BASE 0x00400000

// TILESTATE.C's other functions and data reach these; the strip tests reach none of them.
BYTE g_abLocalPlayer[32];
BYTE g_bTrackWalkCompleted;
BYTE g_bTileRenderingInitialized;
ObjList *g_apRejoinEdges[2];
ObjList *g_pRejoinEdgeNodePool;

DWORD *__fastcall PoolAlloc(unsigned int nBytes)
{
    Fail("A strip test called out");
    return 0;
}

void __fastcall PoolFree(void *pAllocation)
{
    Fail("A strip test called out");
}

void __fastcall SendForkCommand(int nBranch, int nPosition, BYTE bForward)
{
    Fail("A strip test called out");
}

int GetRandomInt(void)
{
    Fail("A strip test called out");
    return 0;
}

int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *pTile, int nLane, int nZ)
{
    Fail("A strip test called out");
    return 0;
}

void __fastcall SpawnHazardActor(int nKind, int nSprite, int nLane, int nOffset, struct RoadTile *pTile)
{
    Fail("A strip test called out");
}

int __fastcall LoadMafBankSync(int nFamily, int nBank)
{
    Fail("A strip test called out");
    return 0;
}

void __fastcall PostMafBankRequest(int nFamily, int nBank, int nKind)
{
    Fail("A strip test called out");
}

ObjList *__fastcall InitializeList(ObjList *pList)
{
    Fail("A strip test called out");
    return 0;
}

ObjList *__fastcall CreateObjectPool(int nNodeSize, int nCount, ObjList *pList)
{
    Fail("A strip test called out");
    return 0;
}

void __fastcall DestroyObjectPool(ObjList *pPool)
{
    Fail("A strip test called out");
}

ObjNode *__fastcall AcquirePoolNode(ObjList *pPool)
{
    Fail("A strip test called out");
    return 0;
}

void __fastcall ReturnNodeToPool(ObjNode *pNode)
{
    Fail("A strip test called out");
}

void __fastcall ReturnAllNodesToPool(ObjList *pList)
{
    Fail("A strip test called out");
}

void __fastcall FreeListIfEmpty(ObjList *pList)
{
    Fail("A strip test called out");
}

void __fastcall PrependListNode(ObjList *pList, ObjNode *pNode)
{
    Fail("A strip test called out");
}

enum { REVERSE, FORWARD, STRIPS };
enum { SECONDARY, OURS, SIDES };
// What a case's pointer is to the strip under test: the strip, the other strip, the byte before and
// after, every later byte of the record, addresses around both records, one changed bit or byte, a
// random address within a page, an address that means something only elsewhere, a random address.
enum {
    CASE_OWN, CASE_OTHER, CASE_BEFORE, CASE_AFTER, CASE_INSIDE, CASE_EDGE, CASE_BITS, CASE_NEARBY,
    CASE_FOREIGN, CASE_RANDOM, CLASSES
};
// Where a case's pointer is measured from on each side: that side's strip under test or its other
// strip, the same two on the other side, zero, or the strip under test with the given bits flipped.
enum { FROM_SUBJECT, FROM_OTHER, FROM_FOREIGN_SUBJECT, FROM_FOREIGN_OTHER, FROM_ZERO, FLIP_SUBJECT };

static const char *const g_classNames[CLASSES] = {
    "own", "other", "before", "after", "inside", "edge", "bits", "nearby", "foreign", "random"
};

struct Routine {
    const char *pszName;
    DWORD dwSecondary;
    void *pOurs;
};

static struct Routine g_routines[STRIPS] = {
    {"IsReverseStrip", 0x00474960, 0},
    {"IsForwardStrip", 0x00474950, 0},
};

// The secondary image's two strips, in the order of g_routines.
static const DWORD g_secondaryStrips[STRIPS] = {0x005f3240, 0x005f3660};

// Secondary relocation sites and the address each must hold: the one in each procedure, then the
// strip argument of the two CreateStrip calls in InitializeTileRendering's counterpart, forward first.
static const DWORD g_sites[][2] = {
    {0x00474962, 0x005f3240}, {0x00474952, 0x005f3660},
    {0x0047464b, 0x005f3660}, {0x00474659, 0x005f3240},
};
#define SITES (sizeof(g_sites) / sizeof(g_sites[0]))

// The secondary data around the two strips. Nothing outside the strips may change; they are compared apart.
#define WINDOW_LOW 0x005f3000
#define WINDOW_BYTES 0x1000

struct State {
    BYTE abStrip[STRIPS][STRIP_BUFFER_SIZE];
};

// What a call leaves behind. The procedures return a BYTE, so the result is AL alone.
struct Snapshot {
    DWORD dwResult;
    DWORD dwStack;
    DWORD dwSaved;
    struct State state;
};

static BYTE *g_ann;
static BYTE *g_strips[SIDES][STRIPS];
static struct State g_input;
static struct Snapshot g_results[SIDES];
static DWORD g_adwEax[SIDES];
static BYTE g_before[WINDOW_BYTES], g_after[WINDOW_BYTES], g_tracked[WINDOW_BYTES];
static DWORD g_dwSeed = 0x19960923;
static int g_side, g_routine, g_case, g_cases, g_counts[STRIPS][CLASSES], g_mismatches[STRIPS][CLASSES];
static int g_true[STRIPS], g_failed;

static BYTE *Secondary(DWORD dwAddress)
{
    return g_ann + dwAddress - IMAGE_BASE;
}

static DWORD Random(void)
{
    g_dwSeed = g_dwSeed * 1664525 + 1013904223;
    return g_dwSeed ^ (g_dwSeed >> 15);
}

static void MarkTracked(void)
{
    int k;
    DWORD nAt;
    for (k = 0; k < STRIPS; ++k) {
        nAt = g_secondaryStrips[k] - WINDOW_LOW;
        if (g_secondaryStrips[k] < WINDOW_LOW || nAt + STRIP_BUFFER_SIZE > WINDOW_BYTES) {
            Fail("A strip leaves the window");
        }
        memset(g_tracked + nAt, 1, STRIP_BUFFER_SIZE);
    }
    for (k = 0, nAt = 0; k < WINDOW_BYTES; ++k) nAt += g_tracked[k];
    if (nAt != sizeof(struct State)) Fail("The secondary strips overlap");
}

// Registers a callee must keep are loaded with markers, EAX with the case's value, and the stack
// pointer is compared across the call, so a procedure that pops arguments shows.
static void Invoke(void *pfn, DWORD dwEcx, DWORD dwEdx, DWORD dwEax, struct Snapshot *pOut)
{
    DWORD dwResult, dwBefore, dwAfter, dwEbx, dwEsi, dwEdi;
    __asm {
        push ebx
        push esi
        push edi
        mov dwBefore, esp
        mov ecx, dwEcx
        mov edx, dwEdx
        mov ebx, 0x0b0b0b0b
        mov esi, 0x51515151
        mov edi, 0xd1d1d1d1
        mov eax, dwEax
        call dword ptr pfn
        mov dwAfter, esp
        mov esp, dwBefore
        mov dwResult, eax
        mov dwEbx, ebx
        mov dwEsi, esi
        mov dwEdi, edi
        pop edi
        pop esi
        pop ebx
    }
    pOut->dwResult = dwResult & 0xff;
    g_adwEax[g_side] = dwResult;
    pOut->dwStack = dwAfter - dwBefore;
    pOut->dwSaved = (dwEbx == 0x0b0b0b0b) | (dwEsi == 0x51515151) << 1 | (dwEdi == 0xd1d1d1d1) << 2;
}

static void Run(int nSide, DWORD dwEcx, DWORD dwEdx, DWORD dwEax)
{
    struct Snapshot *pOut = g_results + nSide;
    int i;
    g_side = nSide;
    memset(pOut, 0, sizeof(*pOut));
    for (i = 0; i < STRIPS; ++i) memcpy(g_strips[nSide][i], g_input.abStrip[i], STRIP_BUFFER_SIZE);
    if (!nSide) memcpy(g_before, Secondary(WINDOW_LOW), WINDOW_BYTES);
    Invoke(nSide ? g_routines[g_routine].pOurs : (void *)Secondary(g_routines[g_routine].dwSecondary),
           dwEcx, dwEdx, dwEax, pOut);
    for (i = 0; i < STRIPS; ++i) memcpy(pOut->state.abStrip[i], g_strips[nSide][i], STRIP_BUFFER_SIZE);
    if (!nSide) {
        memcpy(g_after, Secondary(WINDOW_LOW), WINDOW_BYTES);
        for (i = 0; i < WINDOW_BYTES; ++i) {
            if (!g_tracked[i] && g_after[i] != g_before[i]) {
                Fail("The secondary procedure wrote outside the two strips");
            }
        }
    }
}

static DWORD Pointer(int nSide, int nFrom, DWORD dwDelta)
{
    switch (nFrom) {
    case FROM_SUBJECT:
        return (DWORD)g_strips[nSide][g_routine] + dwDelta;
    case FROM_OTHER:
        return (DWORD)g_strips[nSide][!g_routine] + dwDelta;
    case FROM_FOREIGN_SUBJECT:
        return (DWORD)g_strips[!nSide][g_routine] + dwDelta;
    case FROM_FOREIGN_OTHER:
        return (DWORD)g_strips[!nSide][!g_routine] + dwDelta;
    case FLIP_SUBJECT:
        return (DWORD)g_strips[nSide][g_routine] ^ dwDelta;
    }
    return dwDelta;
}

static void Case(int nClass, int nFrom, DWORD dwDelta, DWORD dwEax)
{
    DWORD adwEcx[SIDES], dwEdx, dwExpected;
    const struct Snapshot *pOut = g_results;
    int nSide, bTrue;
    unsigned int i;
    for (i = 0; i < sizeof(g_input) / sizeof(DWORD); ++i) ((DWORD *)&g_input)[i] = Random();
    dwEdx = Random();
    for (nSide = 0; nSide < SIDES; ++nSide) adwEcx[nSide] = Pointer(nSide, nFrom, dwDelta);
    bTrue = adwEcx[SECONDARY] == (DWORD)g_strips[SECONDARY][g_routine];
    if (bTrue != (adwEcx[OURS] == (DWORD)g_strips[OURS][g_routine]) || bTrue != (nClass == CASE_OWN)) {
        Fail("A case does not put the question it names to both sides");
    }
    for (nSide = 0; nSide < SIDES; ++nSide) Run(nSide, adwEcx[nSide], dwEdx, dwEax);
    // What the secondary procedure is claimed to do, stated independently of the reconstruction: AL
    // says whether ECX is the strip, the rest of EAX is left as it was, and nothing is written.
    dwExpected = (dwEax & 0xffffff00) | bTrue;
    if (g_adwEax[SECONDARY] != dwExpected || pOut->dwStack || pOut->dwSaved != 7 ||
        memcmp(&pOut->state, &g_input, sizeof(g_input))) {
        fprintf(stderr, "Secondary %s case %d (%s): EAX %08lx, expected %08lx, stack %ld, saved %lu\n",
                g_routines[g_routine].pszName, g_case, g_classNames[nClass], g_adwEax[SECONDARY], dwExpected,
                pOut->dwStack, pOut->dwSaved);
        Fail("The secondary procedure does not do what the notes say");
    }
    if (memcmp(g_results, g_results + 1, sizeof(*g_results))) {
        if (!g_failed) {
            fprintf(stderr, "First difference: %s case=%d class=%s from=%d delta=%08lx eax=%08lx "
                    "returns=%02lx/%02lx stack=%ld/%ld saved=%lu/%lu strips %s\n",
                    g_routines[g_routine].pszName, g_case, g_classNames[nClass], nFrom, dwDelta, dwEax,
                    g_results[0].dwResult, g_results[1].dwResult, g_results[0].dwStack, g_results[1].dwStack,
                    g_results[0].dwSaved, g_results[1].dwSaved,
                    memcmp(&g_results[0].state, &g_results[1].state, sizeof(struct State)) ? "differ" : "equal");
        }
        g_failed = 1;
        ++g_mismatches[g_routine][nClass];
    }
    g_true[g_routine] += bTrue;
    ++g_counts[g_routine][nClass];
    ++g_cases;
    ++g_case;
}

// Values EAX holds on entry: AL must come out 0 or 1 whatever it was.
static const DWORD g_preloads[] = {0xeaeaeaea, 0, 0xffffffff, 1, 0xffffff00, 0x000000ff, 0x80000000, 0x7fffff01};
#define PRELOADS (sizeof(g_preloads) / sizeof(g_preloads[0]))

static void Repeat(int nClass, int nFrom, DWORD dwDelta, int nTimes)
{
    int i;
    for (i = 0; i < nTimes; ++i) Case(nClass, nFrom, dwDelta, i < (int)PRELOADS ? g_preloads[i] : Random());
}

// Around the record under test: further before it, its end and just past it, a record's length
// either way. Then the other record's neighbors, interior and last byte. A record's length from the
// other strip is left out: the secondary image keeps 16 bytes between its strips and this side none,
// so that address is the strip under test on one side only.
static const int g_edges[][2] = {
    {FROM_SUBJECT, -2}, {FROM_SUBJECT, -3}, {FROM_SUBJECT, -4}, {FROM_SUBJECT, -8}, {FROM_SUBJECT, -16},
    {FROM_SUBJECT, STRIP_BUFFER_SIZE}, {FROM_SUBJECT, STRIP_BUFFER_SIZE + 1}, {FROM_SUBJECT, STRIP_BUFFER_SIZE + 16},
    {FROM_SUBJECT, -STRIP_BUFFER_SIZE}, {FROM_SUBJECT, 2 * STRIP_BUFFER_SIZE},
    {FROM_OTHER, -1}, {FROM_OTHER, 1}, {FROM_OTHER, 4}, {FROM_OTHER, STRIP_BUFFER_SIZE / 2},
    {FROM_OTHER, STRIP_BUFFER_SIZE - 1},
};
#define EDGES (sizeof(g_edges) / sizeof(g_edges[0]))
// Bits flipped in the strip's own address: each of the three upper bytes, each half, everything
// above the low byte, everything.
static const DWORD g_flips[] = {0x0000ff00, 0x00ff0000, 0xff000000, 0xffff0000, 0x0000ffff, 0xffffff00, 0xffffffff};
#define FLIPS (sizeof(g_flips) / sizeof(g_flips[0]))
// The other image's two strips and the byte either side of the first; then null, the ends of the
// address space, this process's image base, retail's addresses of the reverse strip, the forward
// strip and the segment table that ends where the reverse strip starts, and the secondary image's
// two strips at its preferred base.
static const DWORD g_foreign[][2] = {
    {FROM_FOREIGN_SUBJECT, 0}, {FROM_FOREIGN_SUBJECT, 1}, {FROM_FOREIGN_SUBJECT, 0xffffffff}, {FROM_FOREIGN_OTHER, 0},
    {FROM_ZERO, 0}, {FROM_ZERO, 1}, {FROM_ZERO, 0xffffffff}, {FROM_ZERO, 0x7fffffff}, {FROM_ZERO, 0x80000000},
    {FROM_ZERO, IMAGE_BASE}, {FROM_ZERO, 0x0049ea20}, {FROM_ZERO, 0x0049ee30}, {FROM_ZERO, 0x0049e820},
    {FROM_ZERO, 0x005f3240}, {FROM_ZERO, 0x005f3660},
};
#define FOREIGN (sizeof(g_foreign) / sizeof(g_foreign[0]))

static void Cases(void)
{
    DWORD dwValue;
    int i, k, nSide;
    for (g_routine = 0; g_routine < STRIPS; ++g_routine) {
        g_case = 0;
        Repeat(CASE_OWN, FROM_SUBJECT, 0, 64);
        Repeat(CASE_OTHER, FROM_OTHER, 0, 64);
        Repeat(CASE_BEFORE, FROM_SUBJECT, 0xffffffff, 64);
        Repeat(CASE_AFTER, FROM_SUBJECT, 1, 64);
        for (i = 2; i < STRIP_BUFFER_SIZE; ++i) {
            Case(CASE_INSIDE, FROM_SUBJECT, i, g_preloads[i % PRELOADS]);
            Case(CASE_INSIDE, FROM_SUBJECT, i, Random());
        }
        for (i = 0; i < (int)EDGES; ++i) Repeat(CASE_EDGE, g_edges[i][0], g_edges[i][1], PRELOADS);
        for (i = 1; i < 32; ++i) {
            Repeat(CASE_BITS, FROM_SUBJECT, (DWORD)1 << i, PRELOADS);
            Repeat(CASE_BITS, FROM_SUBJECT, 0 - ((DWORD)1 << i), PRELOADS);
        }
        for (i = 0; i < (int)FLIPS; ++i) Repeat(CASE_BITS, FLIP_SUBJECT, g_flips[i], PRELOADS);
        // Within a page either way, leaving out the strip, the two bytes that have their own class
        // and the other strip, which is that near on both sides.
        for (i = 0; i < 4096; ++i) {
            do {
                k = (int)(Random() % 0x2001) - 0x1000;
                for (nSide = 0; nSide < SIDES; ++nSide) {
                    if (Pointer(nSide, FROM_SUBJECT, k) == Pointer(nSide, FROM_OTHER, 0)) k = 0;
                }
            } while (k >= -1 && k <= 1);
            Case(CASE_NEARBY, FROM_SUBJECT, k, Random());
        }
        for (i = 0; i < (int)FOREIGN; ++i) Repeat(CASE_FOREIGN, g_foreign[i][0], g_foreign[i][1], PRELOADS);
        // The same address on both sides, then the same distance from each side's strip, a page or more away.
        for (i = 0; i < 16384; ++i) {
            do {
                dwValue = Random();
                for (k = 0, nSide = 0; nSide < SIDES; ++nSide) {
                    k |= dwValue == (DWORD)g_strips[nSide][REVERSE] || dwValue == (DWORD)g_strips[nSide][FORWARD];
                }
            } while (k);
            Case(CASE_RANDOM, FROM_ZERO, dwValue, Random());
        }
        for (i = 0; i < 16384; ++i) {
            do {
                dwValue = Random();
            } while (dwValue + 0x1000 <= 0x2000);
            Case(CASE_RANDOM, FROM_SUBJECT, dwValue, Random());
        }
    }
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *p)
{
    fprintf(stderr, "Strip-test probe crash: side=%d routine=%d case=%d pc=%p code=%lx\n",
            g_side, g_routine, g_case, p->ExceptionRecord->ExceptionAddress, p->ExceptionRecord->ExceptionCode);
    ExitProcess(3);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    unsigned int i;
    int k;
    if (argc != 2) Fail("Usage: STRIPTESTPROBE anniversary.exe");
    SetUnhandledExceptionFilter(Crash);
    g_routines[REVERSE].pOurs = (void *)IsReverseStrip;
    g_routines[FORWARD].pOurs = (void *)IsForwardStrip;
    g_ann = MapTestImage(argv[1], 0);
    for (i = 0; i < SITES; ++i) {
        if (*(DWORD *)Secondary(g_sites[i][0]) != (DWORD)Secondary(g_sites[i][1])) {
            Fail("Secondary strip-test landmarks differ");
        }
    }
    for (k = 0; k < STRIPS; ++k) g_strips[SECONDARY][k] = Secondary(g_secondaryStrips[k]);
    g_strips[OURS][REVERSE] = (BYTE *)&g_TileStripReverseTraversal;
    g_strips[OURS][FORWARD] = (BYTE *)&g_TileStripForwardTraversal;
    // This side's strips come from the game's own object and lie as retail's do. The edge cases count on it.
    if (sizeof(struct TileStrip) != STRIP_BUFFER_SIZE || sizeof(struct State) != STRIPS * sizeof(struct TileStrip) ||
        g_strips[OURS][FORWARD] != g_strips[OURS][REVERSE] + STRIP_BUFFER_SIZE) {
        Fail("The strips changed size or order");
    }
    MarkTracked();
    Cases();
    for (g_routine = 0; g_routine < STRIPS; ++g_routine) {
        if (g_true[g_routine] != g_counts[g_routine][CASE_OWN] || g_true[g_routine] != 64) {
            Fail("A branch was not exercised");
        }
        for (k = 0; k < CLASSES; ++k) {
            if (!g_counts[g_routine][k] || g_counts[g_routine][k] != g_counts[0][k]) {
                Fail("A class of cases did not run");
            }
        }
    }
    if (g_failed) {
        for (g_routine = 0; g_routine < STRIPS; ++g_routine) {
            for (k = 0, i = 0; k < CLASSES; ++k) i += g_mismatches[g_routine][k];
            if (!i) continue;
            fprintf(stderr, "Strip-test mismatch %s:", g_routines[g_routine].pszName);
            for (k = 0; k < CLASSES; ++k) fprintf(stderr, " %s=%d", g_classNames[k], g_mismatches[g_routine][k]);
            fprintf(stderr, "\n");
        }
        Fail("Secondary binary and strip-test hypothesis disagree");
    }
    printf("PASS: %d paired secondary/strip-test cases: %d IsReverseStrip (%d true), %d IsForwardStrip (%d true); "
           "each:", g_cases, g_cases / STRIPS, g_true[REVERSE], g_cases / STRIPS, g_true[FORWARD]);
    for (k = 0; k < CLASSES; ++k) printf(" %d %s%s", g_counts[0][k], g_classNames[k], k + 1 < CLASSES ? "," : ".\n");
    return 0;
}
