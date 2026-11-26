// Read-only relocation-counter tracing for the pinned LINK 3.00.
// Diagnostic tooling, not ROADRASH.EXE source or a normal-build input.
// Reuse the build clock's child-process debugger and tool identity checks.
// Slots 1..3 observe LINK instructions without replacing or skipping them;
// slot 0 retains the already-established fixed-time build environment.
#include <windows.h>

static BOOL WINAPI TraceWaitForDebugEvent(LPDEBUG_EVENT pEvent, DWORD dwTimeout);
static BOOL WINAPI TraceContinueDebugEvent(DWORD dwProcessId, DWORD dwThreadId, DWORD dwStatus);

#define WaitForDebugEvent TraceWaitForDebugEvent
#define ContinueDebugEvent TraceContinueDebugEvent
#define main ClockMain
#include "../clock/CLOCK.C"
#undef main
#undef ContinueDebugEvent
#undef WaitForDebugEvent

#define COUNT_RVA 0x00048447UL
#define RESERVE_RVA 0x00027363UL
#define EMIT_RVA 0x00029040UL
#define TRACE_SLOTS 0x0eUL
#define RESUME_FLAG 0x00010000UL

static DEBUG_EVENT g_TraceEvent;
static FILE *g_pTraceLog;
static DWORD g_dwCountEvents;
static DWORD g_dwReserveEvents;
static DWORD g_dwEmitEvents;

static DWORD ReadDword(ProcessInfo *p, DWORD dwAddress)
{
    DWORD dwValue;
    ReadRemote(p, dwAddress, &dwValue, sizeof(dwValue));
    return dwValue;
}

static BOOL IsLink(ProcessInfo *p)
{
    return p->pszTool && !strcmp(p->pszTool, "LINK 3.00");
}

static void ArmTrace(ProcessInfo *p, ThreadInfo *t)
{
    static const BYTE abCount[] = {0x01, 0x8f, 0xd0, 0, 0, 0};
    static const BYTE abReserve[] = {0x8b, 0x81, 0xd0, 0, 0, 0};
    static const BYTE abEmit[] = {0x83, 0xec, 0x10};
    BYTE abCode[6];
    CONTEXT context;

    ReadRemote(p, p->dwBase + COUNT_RVA, abCode, sizeof(abCount));
    if (memcmp(abCode, abCount, sizeof(abCount))) Fail("validate count instruction");
    ReadRemote(p, p->dwBase + RESERVE_RVA, abCode, sizeof(abReserve));
    if (memcmp(abCode, abReserve, sizeof(abReserve))) Fail("validate reserve instruction");
    ReadRemote(p, p->dwBase + EMIT_RVA, abCode, sizeof(abEmit));
    if (memcmp(abCode, abEmit, sizeof(abEmit))) Fail("validate emit instruction");

    memset(&context, 0, sizeof(context));
    context.ContextFlags = CONTEXT_DEBUG_REGISTERS;
    if (!GetThreadContext(t->hThread, &context)) Fail("read trace registers");
    context.Dr1 = p->dwBase + COUNT_RVA;
    context.Dr2 = p->dwBase + RESERVE_RVA;
    context.Dr3 = p->dwBase + EMIT_RVA;
    context.Dr6 &= ~TRACE_SLOTS;
    context.Dr7 = (context.Dr7 & ~0xfff000fcUL) | 0x54;
    if (!SetThreadContext(t->hThread, &context)) Fail("arm trace registers");
}

static BOOL ObserveException(ProcessInfo *p, ThreadInfo *t)
{
    CONTEXT context;
    DWORD dwModule, dwLibrary, dwPointer;
    char szObject[1024], szLibrary[1024];

    memset(&context, 0, sizeof(context));
    context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_DEBUG_REGISTERS;
    if (!GetThreadContext(t->hThread, &context)) Fail("read relocation context");
    if (!(context.Dr6 & TRACE_SLOTS)) return FALSE;

    if (context.Eip == p->dwBase + COUNT_RVA) {
        // LINK @ 0x00448447: ADD [EDI + 0xd0], ECX, then ADD [EAX + 0x28], ECX.
        // EDI is IMAGE, EAX is MOD, ECX is this scan's base-relocation count.
        // Display-name provenance: LINK's FUN_004048b0 reads MOD+4 and MOD+0x4c.
        dwModule = context.Eax;
        ReadRemoteName(p, ReadDword(p, dwModule + 4), szObject, sizeof(szObject));
        dwLibrary = ReadDword(p, dwModule + 0x4c);
        dwPointer = dwLibrary ? ReadDword(p, dwLibrary) : 0;
        szLibrary[0] = 0;
        if (dwPointer) ReadRemoteName(p, dwPointer, szLibrary, sizeof(szLibrary));
        fprintf(g_pTraceLog, "COUNT\t%lu\t%lu\t%lu\t%s\t%s\n", context.Ecx,
                ReadDword(p, context.Edi + 0xd0), ReadDword(p, dwModule + 0x28),
                szObject, szLibrary);
        ++g_dwCountEvents;
    } else if (context.Eip == p->dwBase + RESERVE_RVA) {
        // LINK @ 0x00427363..0x004273b3: 2 * count, plus ten bytes per
        // possible page between BaseOfCode and the start of .reloc.
        fprintf(g_pTraceLog, "RESERVE\t%lu\t%08lx\t%08lx\n",
                ReadDword(p, context.Ecx + 0xd0), context.Edi,
                ReadDword(p, context.Ecx + 0x58));
        ++g_dwReserveEvents;
    } else if (context.Eip == p->dwBase + EMIT_RVA) {
        // LINK @ 0x00429040 consumes the finalized 12-byte relocation records.
        DWORD dwEnd = ReadDword(p, p->dwBase + 0x000841dc);
        DWORD dwStart = ReadDword(p, p->dwBase + 0x00084224);
        fprintf(g_pTraceLog, "EMIT\t%lu\n", (dwEnd - dwStart) / 12);
        ++g_dwEmitEvents;
    } else {
        Fail("unexpected relocation breakpoint");
    }
    fflush(g_pTraceLog);

    // Execute the original instruction once. RF suppresses retriggering the
    // execution breakpoint at the current EIP; no general register is changed.
    context.Dr6 &= ~TRACE_SLOTS;
    context.EFlags |= RESUME_FLAG;
    if (!SetThreadContext(t->hThread, &context)) Fail("resume observed instruction");
    return TRUE;
}

static BOOL WINAPI TraceWaitForDebugEvent(LPDEBUG_EVENT pEvent, DWORD dwTimeout)
{
    BOOL bResult = WaitForDebugEvent(pEvent, dwTimeout);
    if (bResult) g_TraceEvent = *pEvent;
    return bResult;
}

static BOOL WINAPI TraceContinueDebugEvent(DWORD dwProcessId, DWORD dwThreadId, DWORD dwStatus)
{
    ProcessInfo *p;
    if (g_TraceEvent.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT ||
        g_TraceEvent.dwDebugEventCode == CREATE_THREAD_DEBUG_EVENT) {
        p = FindProcess(dwProcessId);
        if (IsLink(p)) ArmTrace(p, FindThread(p, dwThreadId));
    } else if (g_TraceEvent.dwDebugEventCode == EXCEPTION_DEBUG_EVENT &&
               g_TraceEvent.u.Exception.ExceptionRecord.ExceptionCode == EXCEPTION_SINGLE_STEP) {
        p = FindProcess(dwProcessId);
        if (IsLink(p) && ObserveException(p, FindThread(p, dwThreadId))) dwStatus = DBG_CONTINUE;
    }
    return ContinueDebugEvent(dwProcessId, dwThreadId, dwStatus);
}

int main(int argc, char **argv)
{
    int nResult;
    const char *pszChild, *p;
    const char *pszLog = getenv("RR95_RELOC_TRACE_LOG");
    if (!pszLog || argc < 2 || (argc > 1 && !strcmp(argv[1], "--check"))) {
        fprintf(stderr, "Set RR95_RELOC_TRACE_LOG and run RELOCTRACE link.exe [arguments].\n");
        return 2;
    }
    pszChild = argv[1];
    for (p = argv[1]; *p; ++p)
        if (*p == '\\' || *p == '/') pszChild = p + 1;
    if (_stricmp(pszChild, "link.exe")) {
        fprintf(stderr, "RELOCTRACE launches only the pinned link.exe.\n");
        return 2;
    }
    g_pTraceLog = fopen(pszLog, "w");
    if (!g_pTraceLog) return 2;
    nResult = ClockMain(argc, argv);
    fprintf(g_pTraceLog, "TRACE_EVENTS\t%lu\t%lu\t%lu\n",
            g_dwCountEvents, g_dwReserveEvents, g_dwEmitEvents);
    fclose(g_pTraceLog);
    if (!nResult && (!g_dwCountEvents || !g_dwReserveEvents || !g_dwEmitEvents)) return 1;
    return nResult;
}
