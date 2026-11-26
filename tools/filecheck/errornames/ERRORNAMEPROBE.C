// Paired comparison of the reconstructed DirectDraw error-name routine with the
// secondary image's copy at 0x00422d20. The secondary image is mapped privately
// and only that routine runs; its one outside call, the formatter, is redirected
// to the same substitute the reconstruction's probe copy uses.
#include "../../../tests/RETAIL.H"
#include <stdarg.h>

char *__fastcall GetDirectDrawErrorName(HRESULT hr);

typedef char *(__fastcall *NameFn)(HRESULT);

#define SECONDARY_ROUTINE 0x00422d20
#define SECONDARY_SPRINTF_THUNK 0x00405ccc
#define SECONDARY_BUFFER 0x005aaa2c
#define SECONDARY_FORMAT 0x005043d0

struct Result {
    char szText[64];
    char szFormat[32];
    DWORD dwValue;
    int nFormatCalls;
    int bUsedBuffer;
};

static BYTE *g_ann;
static int g_side;
static struct Result g_results[2];
static char *g_buffers[2];
static int g_cases, g_named, g_unknown;

int __cdecl ProbeSprintf(char *pszOut, const char *pszFormat, ...)
{
    struct Result *pResult = g_results + g_side;
    va_list args;
    int nResult;
    va_start(args, pszFormat);
    ++pResult->nFormatCalls;
    strncpy(pResult->szFormat, pszFormat, sizeof(pResult->szFormat) - 1);
    pResult->dwValue = va_arg(args, DWORD);
    va_end(args);
    va_start(args, pszFormat);
    nResult = vsprintf(pszOut, pszFormat, args);
    va_end(args);
    if (!g_buffers[g_side]) g_buffers[g_side] = pszOut;
    if (g_buffers[g_side] != pszOut) Fail("The formatter was handed a second buffer");
    return nResult;
}

static void Patch(DWORD address, void *pFunction)
{
    BYTE *p = g_ann + address - 0x00400000;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pFunction - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

static void Run(NameFn pfn, HRESULT hr)
{
    struct Result *pResult = g_results + g_side;
    char *psz;
    memset(pResult, 0, sizeof(*pResult));
    psz = pfn(hr);
    if (!psz) Fail("The routine returned a null name");
    strncpy(pResult->szText, psz, sizeof(pResult->szText) - 1);
    pResult->bUsedBuffer = g_buffers[g_side] && psz == g_buffers[g_side];
    if (pResult->nFormatCalls > 1 || (pResult->nFormatCalls != 0) != pResult->bUsedBuffer) {
        Fail("A formatted result did not come back in the routine's own buffer");
    }
}

static void Case(HRESULT hr)
{
    g_side = 0; Run((NameFn)(g_ann + SECONDARY_ROUTINE - 0x00400000), hr);
    g_side = 1; Run(GetDirectDrawErrorName, hr);
    if (memcmp(g_results, g_results + 1, sizeof(*g_results))) {
        fprintf(stderr, "Error-name mismatch hr=%08lx: \"%s\" / \"%s\" format \"%s\" / \"%s\" value %lu / %lu calls %d / %d\n",
                (DWORD)hr, g_results[0].szText, g_results[1].szText, g_results[0].szFormat, g_results[1].szFormat,
                g_results[0].dwValue, g_results[1].dwValue, g_results[0].nFormatCalls, g_results[1].nFormatCalls);
        Fail("Secondary binary and error-name hypothesis disagree");
    }
    if (g_results[0].nFormatCalls) {
        if (strcmp(g_results[0].szFormat, "Unknown error %d") || g_results[0].dwValue != ((DWORD)hr & 0xffff)) {
            Fail("An unknown code was not formatted from its low word");
        }
        ++g_unknown;
    } else {
        ++g_named;
    }
    ++g_cases;
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *p)
{
    fprintf(stderr, "Error-name probe crash: side=%d case=%d pc=%p code=%lx\n",
            g_side, g_cases, p->ExceptionRecord->ExceptionAddress, p->ExceptionRecord->ExceptionCode);
    ExitProcess(3);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    static const DWORD prefixes[] = {0x88760000, 0x08760000, 0x88770000, 0x88750000, 0xc8760000, 0x80040000,
                                     0x80070000, 0x80000000, 0x00000000, 0xffff0000};
    static const DWORD singles[] = {0x80004001, 0x80004005, 0x8007000e, 0x80070057, 0x80004000, 0x80004002,
                                    0x80004004, 0x80004006, 0x8007000d, 0x8007000f, 0x80070056, 0x80070058,
                                    0x00000001, 0x7fffffff, 0x80000000, 0xffffffff};
    DWORD dwSeed = 0x1996;
    DWORD i, k;
    if (argc != 2) Fail("Usage: ERRORNAMEPROBE anniversary.exe");
    SetUnhandledExceptionFilter(Crash);
    g_ann = MapTestImage(argv[1], 0);
    if (memcmp(g_ann + SECONDARY_FORMAT - 0x00400000, "Unknown error %d", 17) ||
        g_ann[SECONDARY_SPRINTF_THUNK - 0x00400000] != 0xe9) {
        Fail("Secondary error-name landmarks differ");
    }
    Patch(SECONDARY_SPRINTF_THUNK, ProbeSprintf);
    for (k = 0; k < sizeof(prefixes) / sizeof(prefixes[0]); ++k) {
        for (i = 0; i < 0x10000; ++i) Case((HRESULT)(prefixes[k] | i));
    }
    for (k = 0; k < sizeof(singles) / sizeof(singles[0]); ++k) Case((HRESULT)singles[k]);
    for (i = 0; i < 200000; ++i) {
        dwSeed = dwSeed * 1664525 + 1013904223;
        Case((HRESULT)dwSeed);
    }
    if (g_buffers[0] != (char *)(g_ann + SECONDARY_BUFFER - 0x00400000)) {
        Fail("The secondary routine did not format into its static buffer at 0x005aaa2c");
    }
    // 91 codes have a name: 86 under the DirectDraw prefix, the four system results and DD_OK. The four
    // system results run again as single codes, and no pseudo-random code is a named one.
    if (g_cases != 10 * 0x10000 + 16 + 200000 || g_named != 91 + 4 || g_unknown != g_cases - g_named) {
        Fail("The case totals are not 855,376 run, 95 named and 855,281 formatted as unknown");
    }
    printf("PASS: %d paired secondary/error-name cases, %d named and %d formatted as unknown.\n",
           g_cases, g_named, g_unknown);
    return 0;
}
