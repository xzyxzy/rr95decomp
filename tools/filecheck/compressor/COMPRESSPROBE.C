// Isolated compressor probe. Map an in-memory copy of the secondary executable;
// never run its entry point or open a file. File position, writes, allocation,
// messages and exit are shared test substitutes on both sides: the reference's
// CRT jumps are redirected to them in its private copy, and verify.py compiles
// the probe's DECOMPRESS object with those names pointed here, then checks that
// object against the normal one.
#include "../../../tests/RETAIL.H"
#include <setjmp.h>
#include "../../../src/DECODECTX.H"

long __fastcall WritePackedAssetBlock(DWORD dwUnused, void *pData, DWORD nSize, FILE *pFile);
long __fastcall WriteStoredAssetBlock(DWORD dwUnused, void *pData, DWORD nSize, FILE *pFile);
int __fastcall CompressBuffer(struct DecodeContext *pContext, DWORD dwType, DWORD dwDictSize);
DWORD __fastcall ReadCompressorInput(void *pOutput, DWORD *pnSize, DWORD *pUserData);
void __fastcall WriteCompressorOutput(void *pInput, DWORD *pnSize, DWORD *pUserData);

typedef long (__fastcall *WriterFn)(DWORD, void *, DWORD, FILE *);
typedef int (__fastcall *CompressFn)(struct DecodeContext *, DWORD, DWORD);
typedef DWORD (__fastcall *ReadFn)(void *, DWORD *, DWORD *);
typedef void (__fastcall *WriteFn)(void *, DWORD *, DWORD *);

#define EVENTS 512
#define INPUT_BYTES 40000
#define OUTPUT_BYTES 0x20000
#define ARENA_BYTES 0x40000
#define UNUSED_ARGUMENT 0x12345678

static BYTE *g_ann;
static int g_token;
#define TEST_FILE ((FILE *)&g_token)
static BYTE g_input[INPUT_BYTES + 64], g_output[OUTPUT_BYTES], g_arena[ARENA_BYTES];
static BYTE *g_allocs[8];
static DWORD g_allocSizes[8];
static int g_allocCount, g_arenaUsed;
static int g_failAlloc, g_failTell, g_shortWrite, g_tellCount, g_writeCount;
static long g_position;
static DWORD g_fileHash, g_fileLength, g_poison;
static BYTE g_header[16];
static int g_headerSeen;
static int g_events[EVENTS], g_eventCount, g_capture, g_exited;
static int g_side, g_kind, g_case, g_cases, g_exits, g_failures;
static jmp_buf g_jump;
static struct DecodeContext g_context;

struct Snapshot {
    DWORD result, exited, size, fileLength, fileHash, outputHash;
    BYTE context[sizeof(struct DecodeContext)];
    BYTE header[16];
    int eventCount, events[EVENTS];
};
static struct Snapshot g_results[2];

static void Event(int value)
{
    if (g_eventCount == EVENTS) Fail("Compressor trace overflow");
    g_events[g_eventCount++] = value;
}

static DWORD Hash(const void *pData, DWORD nSize, DWORD value)
{
    const BYTE *p = (const BYTE *)pData;
    while (nSize--) value = value * 33 + *p++;
    return value;
}

static int Where(const void *p, DWORD *pOffset, DWORD *pnLimit)
{
    int i;
    for (i = 0; i < g_allocCount; ++i) {
        if (g_allocs[i] && (BYTE *)p >= g_allocs[i] && (BYTE *)p <= g_allocs[i] + g_allocSizes[i]) {
            *pOffset = (BYTE *)p - g_allocs[i];
            *pnLimit = g_allocSizes[i] - *pOffset;
            return 100 + i;
        }
    }
    if ((BYTE *)p >= g_input && (BYTE *)p <= g_input + sizeof(g_input)) {
        *pOffset = (BYTE *)p - g_input;
        *pnLimit = sizeof(g_input) - *pOffset;
        return 1;
    }
    if ((BYTE *)p >= g_output && (BYTE *)p <= g_output + sizeof(g_output)) {
        *pOffset = (BYTE *)p - g_output;
        *pnLimit = sizeof(g_output) - *pOffset;
        return 2;
    }
    *pOffset = 0;
    *pnLimit = p ? 16 : 0;
    return p ? 3 : 0;
}

long __cdecl ProbeFtell(FILE *pFile)
{
    int nCall = g_tellCount++;
    if (!g_capture) Fail("Unexpected position query");
    Event(1); Event(pFile == TEST_FILE);
    if (g_failTell & (1 << nCall)) {
        Event(-1);
        return -1L;
    }
    Event(g_position);
    return g_position;
}

size_t __cdecl ProbeFwrite(const void *pData, size_t nSize, size_t nCount, FILE *pFile)
{
    int nCall = g_writeCount++;
    DWORD nOffset, nLimit;
    size_t nWritten = nCount;
    if (!g_capture) Fail("Unexpected file write");
    Event(2); Event(pFile == TEST_FILE); Event(nSize); Event(nCount);
    Event(Where(pData, &nOffset, &nLimit)); Event(nOffset);
    if (nSize && nCount > nLimit / nSize) {
        Event(-2);
        g_position += nSize * nCount;
        return nCount;
    }
    Event(Hash(pData, nSize * nCount, 5381));
    if (nCall == 0 && nSize * nCount == 16 && !g_headerSeen) {
        memcpy(g_header, pData, 16);
        g_headerSeen = 1;
    }
    if (g_shortWrite & (1 << nCall)) nWritten = nCount / 2;
    g_fileHash = Hash(pData, nSize * nWritten, g_fileHash);
    g_fileLength += nSize * nWritten;
    g_position += nSize * nWritten;
    Event(nWritten);
    return nWritten;
}

void *__cdecl ProbeMalloc(size_t nSize)
{
    int nCall = g_allocCount;
    BYTE *p;
    if (!g_capture) Fail("Unexpected allocation");
    if (nCall == 8) Fail("Too many allocations");
    Event(3); Event(nSize);
    g_allocCount++;
    if (g_failAlloc & (1 << nCall) || g_arenaUsed + nSize + 16 > ARENA_BYTES) {
        g_allocs[nCall] = 0;
        g_allocSizes[nCall] = 0;
        Event(0);
        return 0;
    }
    p = g_arena + g_arenaUsed;
    g_arenaUsed = (g_arenaUsed + nSize + 31) & ~15;
    g_allocs[nCall] = p;
    g_allocSizes[nCall] = nSize;
    Event(1);
    return p;
}

void __cdecl ProbeFree(void *p)
{
    DWORD nOffset, nLimit;
    if (!g_capture) Fail("Unexpected free");
    Event(4); Event(Where(p, &nOffset, &nLimit)); Event(nOffset);
}

int __cdecl ProbePuts(const char *psz)
{
    if (!g_capture) Fail("Unexpected message");
    Event(5); Event(strlen(psz)); Event(Hash(psz, strlen(psz), 5381));
    return 0;
}

void __cdecl ProbeExit(int nCode)
{
    if (!g_capture) Fail("Unexpected exit");
    Event(6); Event(nCode);
    g_exited = 1;
    longjmp(g_jump, 1);
}

static void __fastcall IgnoreCookie(DWORD dwCookie) {}

static void Patch(DWORD address, void *pFunction)
{
    BYTE *p = g_ann + address - 0x00400000;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pFunction - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

static void Poison(DWORD dwValue)
{
    volatile DWORD adwStack[2048];
    int i;
    for (i = 0; i < 2048; ++i) adwStack[i] = dwValue;
}

static const DWORD g_sizes[] = {0, 1, 2, 3, 7, 16, 17, 64, 255, 256, 511, 1024, 4095, 4096, 4097,
                                8192, 8193, 12000, INPUT_BYTES};
#define SIZES (sizeof(g_sizes) / sizeof(g_sizes[0]))

static void Fill(int nPattern, DWORD nSize)
{
    static const char text[] = "Road Rash 1996: Sierra Nevada, Pacific Coast, Redwood Forest, "
                               "Palm Desert, Napa Valley. Natasha, Slater, Viper, Axel. ";
    DWORD seed = 0x2468ace1 + nPattern * 977 + nSize;
    DWORD i, run = 0;
    BYTE value = 0;
    for (i = 0; i < nSize; ++i) {
        seed = seed * 1103515245 + 12345;
        switch (nPattern) {
        case 0: g_input[i] = 0; break;
        case 1: g_input[i] = text[i % (sizeof(text) - 1)]; break;
        case 2: g_input[i] = (BYTE)i; break;
        case 3: g_input[i] = (BYTE)(seed >> 16); break;
        case 4:
            if (!run) { run = 1 + (seed >> 20) % 40; value = (BYTE)(seed >> 8); }
            --run;
            g_input[i] = value;
            break;
        default: g_input[i] = i % 37 ? 0 : (BYTE)(seed >> 16); break;
        }
    }
    memset(g_input + nSize, 0xcc, sizeof(g_input) - nSize);
}

static void Reset(void)
{
    memset(g_arena, 0xa5, sizeof(g_arena));
    memset(g_output, 0x5a, sizeof(g_output));
    memset(g_events, 0, sizeof(g_events));
    memset(g_allocs, 0, sizeof(g_allocs));
    memset(g_header, 0, sizeof(g_header));
    g_allocCount = g_arenaUsed = g_tellCount = g_writeCount = g_eventCount = g_exited = g_headerSeen = 0;
    g_fileHash = 5381;
    g_fileLength = 0;
    g_position = 0x1000 + g_case;
}

static void Prefill(DWORD nSize, DWORD nCapacity)
{
    g_context.pInput = g_input;
    g_context.pOutput = g_output;
    g_context.dwInputOffset = 0x11111111;
    g_context.dwOutputOffset = 0x22222222;
    g_context.dwInputLeft = 0x33333333;
    g_context.dwWritten = nSize;
    g_context.dwOutputSize = nCapacity;
    g_context.dwCrc = 0x44444444;
}

static DWORD g_size, g_type, g_dict, g_request;

static void Configure(void)
{
    static const DWORD types[] = {0, 1, 2};
    static const DWORD dicts[] = {0x400, 0x800, 0x1000, 0x200, 0x2000};
    static const DWORD remaining[] = {0, 1, 2, 5, 100, 4096};
    static const DWORD requests[] = {0, 1, 3, 5, 4096, 5000};
    int c = g_case;
    g_failAlloc = g_failTell = g_shortWrite = 0;
    g_poison = 0;
    switch (g_kind) {
    case 0:
        g_size = g_sizes[c % SIZES];
        Fill((c / SIZES) % 6, g_size);
        switch ((c / (SIZES * 6)) % 8) {
        case 1: g_failAlloc = 1; break;
        case 2: g_failAlloc = 2; g_poison = 0x5a5a5a5a; break;
        case 3: g_failAlloc = 2; g_poison = 0xc3c3c3c3; break;
        case 4: g_failTell = 1; break;
        case 5: g_failTell = 2; break;
        case 6: g_shortWrite = 1; break;
        case 7: g_shortWrite = 2; break;
        }
        break;
    case 1:
        g_size = g_sizes[c % SIZES];
        Fill((c / SIZES) % 6, g_size);
        switch ((c / (SIZES * 6)) % 5) {
        case 1: g_failTell = 1; break;
        case 2: g_failTell = 2; break;
        case 3: g_shortWrite = 1; break;
        case 4: g_shortWrite = 2; break;
        }
        break;
    case 2:
        g_size = g_sizes[c % SIZES];
        Fill((c / SIZES) % 6, g_size);
        g_type = types[(c / 7) % 3];
        g_dict = dicts[(c / 11) % 5];
        switch ((c / 13) % 4) {
        case 0: Prefill(g_size, g_size * 2 + 64); break;
        case 1: Prefill(g_size, g_size + 16); break;
        case 2: Prefill(g_size, g_size); break;
        default: Prefill(g_size, 3); break;
        }
        g_failAlloc = (c / 29) % 4 == 3;
        break;
    case 3:
        g_size = g_sizes[c % SIZES];
        Fill((c / SIZES) % 6, g_size);
        g_type = types[(c / (SIZES * 6)) % 2];
        g_dict = dicts[(c / 5) % 3];
        break;
    case 4:
        Fill(c % 6, 8192);
        Prefill(remaining[(c / 6) % 6], OUTPUT_BYTES);
        g_context.dwInputOffset = (c / 36) % 2 ? 7 : 0;
        g_context.dwCrc = (c / 72) % 2 ? 0x12345678 : 0xffffffff;
        g_request = requests[(c / 144) % 6];
        break;
    case 5:
        Fill(c % 6, 256);
        Prefill(0, 0);
        g_context.dwInputLeft = (c / 6) % 3 * 50;
        g_context.dwOutputOffset = (c / 18) % 2 ? 9 : 0;
        g_request = requests[(c / 36) % 4];
        g_context.dwOutputSize = g_context.dwInputLeft + g_request + (int)((c / 144) % 3) - 1;
        break;
    }
}

static DWORD g_boundary;

static void Run(struct Snapshot *s)
{
    DWORD result = 0xdeadbeef;
    DWORD nSize = 0;
    Reset();
    Configure();
    if (g_kind == 3) {
        Prefill(g_size, g_size * 2 + 1024);
        g_capture = 1;
        if (!setjmp(g_jump)) {
            ((CompressFn)(g_ann + 0x00020380))(&g_context, g_type, g_dict);
        }
        g_capture = 0;
        if (g_exited) Fail("Boundary pre-run overflowed");
        g_boundary = g_context.dwInputLeft;
        Reset();
        Prefill(g_size, g_boundary - (g_case / (SIZES * 12)) % 2);
    }
    g_capture = 1;
    if (!setjmp(g_jump)) {
        if (g_poison) Poison(g_poison);
        switch (g_kind) {
        case 0:
            result = g_side ? WritePackedAssetBlock(UNUSED_ARGUMENT, g_input, g_size, TEST_FILE) :
                ((WriterFn)(g_ann + 0x0001fef0))(UNUSED_ARGUMENT, g_input, g_size, TEST_FILE);
            break;
        case 1:
            result = g_side ? WriteStoredAssetBlock(UNUSED_ARGUMENT, g_input, g_size, TEST_FILE) :
                ((WriterFn)(g_ann + 0x00020050))(UNUSED_ARGUMENT, g_input, g_size, TEST_FILE);
            break;
        case 2:
        case 3:
            result = g_side ? CompressBuffer(&g_context, g_type, g_dict) :
                ((CompressFn)(g_ann + 0x00020380))(&g_context, g_type, g_dict);
            break;
        case 4:
            nSize = g_request;
            result = g_side ? ReadCompressorInput(g_output, &nSize, (DWORD *)&g_context) :
                ((ReadFn)(g_ann + 0x00020160))(g_output, &nSize, (DWORD *)&g_context);
            break;
        case 5:
            nSize = g_request;
            if (g_side) WriteCompressorOutput(g_input, &nSize, (DWORD *)&g_context);
            else ((WriteFn)(g_ann + 0x000202a0))(g_input, &nSize, (DWORD *)&g_context);
            result = 0;
            break;
        }
    }
    g_capture = 0;
    memset(s, 0, sizeof(*s));
    s->result = g_exited ? 0xdeadbeef : result;
    s->exited = g_exited;
    s->size = nSize;
    s->fileLength = g_fileLength;
    s->fileHash = g_fileHash;
    s->outputHash = Hash(g_output, sizeof(g_output), 5381);
    memcpy(s->context, &g_context, sizeof(g_context));
    memcpy(s->header, g_header, sizeof(g_header));
    s->eventCount = g_eventCount;
    memcpy(s->events, g_events, sizeof(g_events));
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *p)
{
    fprintf(stderr, "Compressor probe crash: side=%d kind=%d case=%d pc=%p code=%lx\n",
            g_side, g_kind, g_case, p->ExceptionRecord->ExceptionAddress, p->ExceptionRecord->ExceptionCode);
    ExitProcess(3);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    static const int counts[] = {SIZES * 6 * 8, SIZES * 6 * 5, 1200, SIZES * 6 * 4, 864, 432};
    int i;
    if (argc != 2) Fail("Usage: COMPRESSPROBE anniversary.exe");
    SetUnhandledExceptionFilter(Crash);
    g_ann = MapTestImage(argv[1], 0);
    if (memcmp(g_ann + 0x00104328, "Unable to allocate destination buffer.", 39) ||
        memcmp(g_ann + 0x0010428c, "Compressed data will overflow buffer. Increase size of buffer!", 63)) {
        Fail("Secondary compressor messages differ");
    }
    Patch(0x00404467, ProbeFtell);
    Patch(0x00401dca, ProbeFwrite);
    Patch(0x0040152d, ProbeMalloc);
    Patch(0x00403b52, ProbeFree);
    Patch(0x0040556a, ProbePuts);
    Patch(0x0040399a, ProbeExit);
    Patch(0x00405006, memcpy);
    Patch(0x00402c98, IgnoreCookie);
    for (g_kind = 0; g_kind < 6; ++g_kind) {
        for (g_case = 0; g_case < counts[g_kind]; ++g_case) {
            g_side = 0; Run(g_results);
            g_side = 1; Run(g_results + 1);
            if (memcmp(g_results, g_results + 1, sizeof(*g_results))) {
                fprintf(stderr, "Compressor mismatch kind=%d case=%d returns=%lx/%lx exited=%lu/%lu events=%d/%d file=%lu/%lu\n",
                        g_kind, g_case, g_results[0].result, g_results[1].result,
                        g_results[0].exited, g_results[1].exited,
                        g_results[0].eventCount, g_results[1].eventCount,
                        g_results[0].fileLength, g_results[1].fileLength);
                for (i = 0; i < g_results[0].eventCount && i < g_results[1].eventCount; ++i) {
                    if (g_results[0].events[i] != g_results[1].events[i]) {
                        fprintf(stderr, "First event difference at %d: %d / %d\n", i,
                                g_results[0].events[i], g_results[1].events[i]);
                        break;
                    }
                }
                Fail("Secondary binary and compressor hypothesis disagree");
            }
            if (g_poison && (g_results[0].exited || *(DWORD *)(g_results[0].header + 8) != g_poison ||
                             *(DWORD *)(g_results[0].header + 4) || *(DWORD *)(g_results[0].header + 12) != 1)) {
                Fail("A failed workspace allocation did not leave the head's CRC as the untouched stack word");
            }
            g_exits += g_results[0].exited;
            g_failures += g_poison != 0;
            ++g_cases;
        }
    }
    printf("PASS: %d paired secondary/compressor cases, %d ending in exit(1), %d workspace failures "
           "with a poisoned stack.\n", g_cases, g_exits, g_failures);
    return 0;
}
