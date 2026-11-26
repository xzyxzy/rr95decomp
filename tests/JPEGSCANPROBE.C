#include "RETAIL.H"
#include <setjmp.h>

static BYTE g_info[0x1b0], g_source[0x20], g_marker[0x58], g_error[0x80];
static BYTE g_components[10][0x54], g_input[32];
static BYTE g_infoState[2][0x1b0], g_sourceState[2][0x20], g_markerState[2][0x58];
static BYTE g_errorState[2][0x80], g_componentState[2][10][0x54];
static DWORD g_messages[2][32][6];
static int g_side, g_case, g_fillCalls, g_messageCount, g_position, g_size, g_chunk, g_suspend;
static jmp_buf g_errorJump;

typedef BYTE (__fastcall *ScanFunction)(BYTE *);
typedef void (__fastcall *ErrorFunction)(BYTE *);
typedef void (__fastcall *MessageFunction)(BYTE *, int);

/* get_sos @ 0x004280c0 -- __fastcall(ECX = cinfo), AL success.
 * The source manager owns restart pointers: the parser deliberately leaves its
 * local input cursor unsynchronized when a refill callback suspends. */
static BYTE __fastcall FillInput(BYTE *info)
{
    int bytes;
    if (info != g_info || ++g_fillCalls > 32) Fail("JPEG scan refill state differs");
    if (g_fillCalls == g_suspend) return 0;
    if (g_position >= g_size) Fail("JPEG scan parser read past marker parameters");
    bytes = g_size - g_position;
    if (bytes > g_chunk) bytes = g_chunk;
    *(BYTE **)g_source = g_input + g_position;
    *(DWORD *)(g_source + 4) = bytes;
    g_position += bytes;
    return 1;
}

static void __fastcall ScanError(BYTE *info)
{
    if (info != g_info) Fail("JPEG scan error context differs");
    longjmp(g_errorJump, 1);
}

static void __fastcall ScanMessage(BYTE *info, int level)
{
    if (info != g_info || g_messageCount >= 32) Fail("JPEG scan message state differs");
    g_messages[g_side][g_messageCount][0] = level;
    memcpy(&g_messages[g_side][g_messageCount][1], g_error + 0x14, 5 * sizeof(DWORD));
    ++g_messageCount;
}

static int CheckScans(BYTE **images, DWORD rebuiltRva)
{
    static const int componentCounts[] = { 0, 1, 3, 4, 10 };
    static const int chunks[] = { 1, 3, 32 };
    int count, scan, scenario, initial, chunk, component, id, bytes, index;
    int returned[2], fills[2], messages[2], errors[2], cases = 0;

    for (count = 0; count < 5; ++count)
    for (scan = 0; scan <= 5; ++scan)
    for (scenario = 0; scenario < 5; ++scenario)
    for (initial = 0; initial < 4; ++initial)
    for (chunk = 0; chunk < 3; ++chunk)
    for (g_suspend = 0; g_suspend < 4; ++g_suspend) {
        g_size = scan * 2 + 6;
        memset(g_input, 0x91, sizeof(g_input));
        g_input[0] = 0;
        g_input[1] = (BYTE)(g_size + (scenario == 3));
        g_input[2] = (BYTE)scan;
        for (component = 0; component < scan; ++component) {
            id = scenario == 2 ? 0 : (scan - component - 1) % 10;
            g_input[3 + component * 2] = (BYTE)(scenario == 1 ? 0xff : 0x20 + id);
            g_input[4 + component * 2] = (BYTE)(component * 49 + initial * 17);
        }
        g_input[3 + scan * 2] = (BYTE)(initial * 17);
        g_input[4 + scan * 2] = (BYTE)(63 - chunk);
        g_input[5 + scan * 2] = (BYTE)(initial * 49 + chunk * 16);
        memset(g_messages, 0, sizeof(g_messages));
        for (g_side = 0; g_side < 2; ++g_side) {
            memset(g_info, 0x51, sizeof(g_info));
            memset(g_source, 0x62, sizeof(g_source));
            memset(g_marker, 0x73, sizeof(g_marker));
            memset(g_error, 0, sizeof(g_error));
            memset(g_components, 0x84, sizeof(g_components));
            *(ErrorFunction *)g_error = ScanError;
            *(MessageFunction *)(g_error + 4) = ScanMessage;
            *(BYTE **)g_info = g_error;
            *(BYTE **)(g_info + 0x14) = g_source;
            *(int *)(g_info + 0x20) = componentCounts[count];
            *(int *)(g_info + 0x7c) = 7;
            *(BYTE **)(g_info + 0xc4) = g_components[0];
            *(BYTE **)(g_info + 0x190) = g_marker;
            g_marker[0x51] = (BYTE)(scenario != 4);
            *(ScanFunction *)(g_source + 0x0c) = FillInput;
            for (component = 0; component < 10; ++component)
                *(int *)g_components[component] = 0x20 + component;
            bytes = initial == 3 ? g_size : initial;
            *(BYTE **)g_source = g_input;
            *(DWORD *)(g_source + 4) = bytes;
            g_position = bytes;
            g_chunk = chunks[chunk];
            g_fillCalls = g_messageCount = 0;
            errors[g_side] = 0;
            returned[g_side] = -1;
            if (!setjmp(g_errorJump)) {
                returned[g_side] = ((ScanFunction)(images[g_side] +
                    (g_side ? rebuiltRva : 0x280c0)))(g_info);
            } else {
                errors[g_side] = *(int *)(g_error + 0x14);
            }
            fills[g_side] = g_fillCalls;
            messages[g_side] = g_messageCount;
            memcpy(g_infoState[g_side], g_info, sizeof(g_info));
            memcpy(g_sourceState[g_side], g_source, sizeof(g_source));
            memcpy(g_markerState[g_side], g_marker, sizeof(g_marker));
            memcpy(g_errorState[g_side], g_error, sizeof(g_error));
            memcpy(g_componentState[g_side], g_components, sizeof(g_components));
        }
        if (returned[0] != returned[1] || errors[0] != errors[1] || fills[0] != fills[1] ||
            messages[0] != messages[1] ||
            memcmp(g_infoState[0], g_infoState[1], sizeof(g_infoState[0])) ||
            memcmp(g_sourceState[0], g_sourceState[1], sizeof(g_sourceState[0])) ||
            memcmp(g_markerState[0], g_markerState[1], sizeof(g_markerState[0])) ||
            memcmp(g_errorState[0], g_errorState[1], sizeof(g_errorState[0])) ||
            memcmp(g_componentState[0], g_componentState[1], sizeof(g_componentState[0])) ||
            memcmp(g_messages[0], g_messages[1], sizeof(g_messages[0])))
            Fail("JPEG scan-header state differs between original and rebuilt images");
        if (returned[0] == 1) {
            if (*(int *)(g_info + 0x120) != scan || *(int *)(g_info + 0x7c) != 8 ||
                *(DWORD *)(g_marker + 0x54) || *(BYTE **)g_source != g_input + g_size)
                Fail("JPEG scan success did not commit its marker state");
            for (index = 0; index < scan; ++index) {
                component = scenario == 2 ? 0 : (scan - index - 1) % 10;
                if (*(BYTE **)(g_info + 0x124 + index * 4) != g_components[component])
                    Fail("JPEG scan did not preserve component ordering");
            }
        }
        ++g_case;
        ++cases;
    }
    return cases;
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *info)
{
    fprintf(stderr, "JPEG scan fault %08lx at %08lx, side %d, case %d\n",
            info->ExceptionRecord->ExceptionCode,
            (DWORD)info->ExceptionRecord->ExceptionAddress, g_side, g_case);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    BYTE *images[2];
    int cases;

    if (argc != 4) Fail("Usage: JPEGSCANPROBE original.exe rebuilt.exe get-sos-rva");
    images[0] = MapRetail(argv[1]);
    images[1] = MapTestImage(argv[2], 0);
    SetUnhandledExceptionFilter(Crash);
    cases = CheckScans(images, strtoul(argv[3], 0, 16));
    printf("JPEG scan headers: %d paired cases passed, including component order, errors and refill suspension\n", cases);
    VirtualFree(images[1], 0, MEM_RELEASE);
    VirtualFree(images[0], 0, MEM_RELEASE);
    return 0;
}
