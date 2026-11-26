// Build-only clock for the pinned 32-bit LINK 3.00 and CVTRES 4.00.
// This is new build infrastructure, not code from ROADRASH.EXE. It debugs only
// processes it launches. Hardware execution breakpoints intercept CRT time();
// no tool instructions, DLL files, host clock or completed EXE are patched.
//
// LINK @ 0x0042aa85 calls MSVCRT40!time with an output pointer. CVTRES @
// 0x028f14eb calls CRTDLL!time(NULL). Both the return and optional output must
// receive the selected epoch. See docs/PE_TIMESTAMPS.md for provenance.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINK_TIME 0x321dcbe7UL
#define RESOURCE_TIME 0x321dcbe4UL
#define MAX_DIRECTORIES 1024

// QueryFullProcessImageName is resolved dynamically because the compiler's
// 1995 headers predate it. The build host must be Windows Vista or newer.
typedef BOOL (WINAPI *QueryImageNameFn)(HANDLE, DWORD, LPSTR, PDWORD);

typedef struct ThreadInfo {
    DWORD dwId;
    HANDLE hThread;
    struct ThreadInfo *pNext;
} ThreadInfo;

typedef struct ProcessInfo {
    DWORD dwId;
    HANDLE hProcess;
    DWORD dwBase;
    DWORD dwEntry;
    DWORD dwTimeAddress;
    DWORD dwStamp;
    DWORD dwCalls;
    DWORD dwImportRva;
    BOOL bInitialBreakpoint;
    const char *pszTool;
    const char *pszCrt;
    ThreadInfo *pThreads;
    struct ProcessInfo *pNext;
} ProcessInfo;

static ProcessInfo *g_pProcesses;
static QueryImageNameFn g_pfnQueryImageName;

static void Fail(const char *pszOperation)
{
    ProcessInfo *p;
    fprintf(stderr, "Build clock: %s failed (Win32 %lu).\n", pszOperation, GetLastError());
    fflush(stderr);
    fflush(stdout);
    for (p = g_pProcesses; p; p = p->pNext)
        TerminateProcess(p->hProcess, 1);
    // Exiting the debugger also terminates its debuggee tree. Never leave a
    // partially instrumented build running after a clock failure.
    ExitProcess(1);
}

static void *Allocate(size_t nSize)
{
    void *p = calloc(1, nSize);
    if (!p) Fail("allocate debugger state");
    return p;
}

static void ReadRemote(ProcessInfo *p, DWORD dwAddress, void *pData, DWORD dwSize)
{
    DWORD dwRead;
    if (!ReadProcessMemory(p->hProcess, (LPCVOID)dwAddress, pData, dwSize, &dwRead) || dwRead != dwSize)
        Fail("read child process");
}

static void ReadRemoteName(ProcessInfo *p, DWORD dwAddress, char *pszName, DWORD dwCapacity)
{
    DWORD i;
    for (i = 0; i + 1 < dwCapacity; ++i) {
        ReadRemote(p, dwAddress + i, pszName + i, 1);
        if (!pszName[i]) return;
    }
    pszName[dwCapacity - 1] = 0;
    Fail("import name exceeds buffer");
}

static ProcessInfo *FindProcess(DWORD dwId)
{
    ProcessInfo *p;
    for (p = g_pProcesses; p; p = p->pNext)
        if (p->dwId == dwId) return p;
    Fail("unknown debug process");
    return NULL;
}

static ThreadInfo *FindThread(ProcessInfo *p, DWORD dwId)
{
    ThreadInfo *t;
    for (t = p->pThreads; t; t = t->pNext)
        if (t->dwId == dwId) return t;
    Fail("unknown debug thread");
    return NULL;
}

static void ArmBreakpoint(ThreadInfo *t, DWORD dwAddress)
{
    CONTEXT context;
    memset(&context, 0, sizeof(context));
    context.ContextFlags = CONTEXT_DEBUG_REGISTERS;
    if (!GetThreadContext(t->hThread, &context)) Fail("get debug registers");
    context.Dr0 = dwAddress;
    context.Dr6 &= ~1UL;
    // Local execution breakpoint, one byte. Leave other slots untouched.
    context.Dr7 = (context.Dr7 & ~0x000f0003UL) | 1;
    if (!SetThreadContext(t->hThread, &context)) Fail("set debug registers");
}

static void AddThread(ProcessInfo *p, DWORD dwId, HANDLE hThread)
{
    ThreadInfo *t = (ThreadInfo *)Allocate(sizeof(*t));
    t->dwId = dwId;
    t->hThread = hThread;
    t->pNext = p->pThreads;
    p->pThreads = t;
    if (p->pszTool) ArmBreakpoint(t, p->dwTimeAddress ? p->dwTimeAddress : p->dwEntry);
}

static void RemoveThread(ProcessInfo *p, DWORD dwId)
{
    ThreadInfo **pt = &p->pThreads;
    while (*pt) {
        ThreadInfo *t = *pt;
        if (t->dwId == dwId) {
            *pt = t->pNext;
            free(t);
            return;
        }
        pt = &t->pNext;
    }
}

static void IdentifyTool(ProcessInfo *p)
{
    char szPath[MAX_PATH];
    char *pszName;
    DWORD dwLength = sizeof(szPath);
    DWORD dwExpectedStamp, dwExpectedEntry, dwExpectedSize;
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS nt;

    if (!g_pfnQueryImageName(p->hProcess, 0, szPath, &dwLength)) Fail("identify child image");
    pszName = strrchr(szPath, '\\');
    pszName = pszName ? pszName + 1 : szPath;
    if (!_stricmp(pszName, "link.exe")) {
        p->pszTool = "LINK 3.00";
        p->pszCrt = "MSVCRT40.dll";
        p->dwStamp = LINK_TIME;
        dwExpectedStamp = 0x3069df51;
        dwExpectedEntry = 0x00057f50;
        dwExpectedSize = 0x00099000;
    } else if (!_stricmp(pszName, "cvtres.exe")) {
        p->pszTool = "CVTRES 4.00";
        p->pszCrt = "CRTDLL.dll";
        p->dwStamp = RESOURCE_TIME;
        dwExpectedStamp = 0x302d134b;
        dwExpectedEntry = 0x000029ad;
        dwExpectedSize = 0x00008000;
    } else {
        return;
    }
    ReadRemote(p, p->dwBase, &dos, sizeof(dos));
    ReadRemote(p, p->dwBase + dos.e_lfanew, &nt, sizeof(nt));
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || nt.Signature != IMAGE_NT_SIGNATURE ||
        nt.FileHeader.Machine != IMAGE_FILE_MACHINE_I386 || nt.OptionalHeader.Magic != 0x10b ||
        nt.FileHeader.TimeDateStamp != dwExpectedStamp ||
        nt.OptionalHeader.AddressOfEntryPoint != dwExpectedEntry ||
        nt.OptionalHeader.SizeOfImage != dwExpectedSize) {
        fprintf(stderr, "Build clock: unsupported %s image: %s\n", p->pszTool, szPath);
        Fail("validate period tool identity");
    }
    p->dwEntry = p->dwBase + nt.OptionalHeader.AddressOfEntryPoint;
    p->dwImportRva = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
}

static DWORD FindTimeAddress(ProcessInfo *p)
{
    DWORD dwDescriptor, dwThunk, adwImport[5], dwName, dwFunction;
    char szName[80];
    // Wait until the executable entry point: the loader has resolved IAT
    // forwarders too, including CRTDLL's time() on modern Windows.
    for (dwDescriptor = 0; dwDescriptor < 256; ++dwDescriptor) {
        ReadRemote(p, p->dwBase + p->dwImportRva + dwDescriptor * 20, adwImport, sizeof(adwImport));
        if (!adwImport[3]) break;
        ReadRemoteName(p, p->dwBase + adwImport[3], szName, sizeof(szName));
        if (_stricmp(szName, p->pszCrt)) continue;
        if (!adwImport[0]) Fail("missing original import-name table");
        for (dwThunk = 0; dwThunk < 2048; ++dwThunk) {
            ReadRemote(p, p->dwBase + adwImport[0] + dwThunk * 4, &dwName, 4);
            if (!dwName) break;
            if (dwName & IMAGE_ORDINAL_FLAG) continue;
            ReadRemoteName(p, p->dwBase + dwName + 2, szName, sizeof(szName));
            if (strcmp(szName, "time")) continue;
            ReadRemote(p, p->dwBase + adwImport[4] + dwThunk * 4, &dwFunction, 4);
            if (!dwFunction || dwFunction == dwName) Fail("unresolved time import");
            return dwFunction;
        }
    }
    Fail("find period CRT time import");
    return 0;
}

static DWORD HandleException(ProcessInfo *p, ThreadInfo *t, const EXCEPTION_DEBUG_INFO *pException)
{
    CONTEXT context;
    DWORD adwStack[2], dwWritten;
    ThreadInfo *other;
    if (pException->ExceptionRecord.ExceptionCode == EXCEPTION_BREAKPOINT && !p->bInitialBreakpoint) {
        p->bInitialBreakpoint = TRUE;
        return DBG_CONTINUE;
    }
    if (!p->pszTool || pException->ExceptionRecord.ExceptionCode != EXCEPTION_SINGLE_STEP)
        return DBG_EXCEPTION_NOT_HANDLED;
    memset(&context, 0, sizeof(context));
    context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_DEBUG_REGISTERS;
    if (!GetThreadContext(t->hThread, &context)) Fail("read clock-call context");
    if (!(context.Dr6 & 1)) return DBG_EXCEPTION_NOT_HANDLED;
    if (!p->dwTimeAddress && context.Eip == p->dwEntry) {
        p->dwTimeAddress = FindTimeAddress(p);
        for (other = p->pThreads; other; other = other->pNext)
            ArmBreakpoint(other, p->dwTimeAddress);
        return DBG_CONTINUE;
    }
    if (context.Eip != p->dwTimeAddress) return DBG_EXCEPTION_NOT_HANDLED;
    ReadRemote(p, context.Esp, adwStack, sizeof(adwStack));
    if (adwStack[1] &&
        (!WriteProcessMemory(p->hProcess, (LPVOID)adwStack[1], &p->dwStamp, 4, &dwWritten) || dwWritten != 4))
        Fail("write time output parameter");
    // time() is __cdecl: pop only the return address, leaving its argument for
    // the caller. No target instruction is overwritten or single-stepped.
    context.Eax = p->dwStamp;
    context.Eip = adwStack[0];
    context.Esp += 4;
    context.Dr6 &= ~1UL;
    if (!SetThreadContext(t->hThread, &context)) Fail("return fixed time");
    ++p->dwCalls;
    return DBG_CONTINUE;
}

static DWORD Run(char *pszCommand)
{
    STARTUPINFO startup;
    PROCESS_INFORMATION root;
    DEBUG_EVENT event;
    ProcessInfo *p, **pp;
    DWORD dwActive = 0, dwExit = 1, dwContinue;
    BOOL bClockFailure = FALSE;
    memset(&startup, 0, sizeof(startup));
    startup.cb = sizeof(startup);
    GetStartupInfo(&startup);
    g_pfnQueryImageName = (QueryImageNameFn)GetProcAddress(GetModuleHandle("kernel32.dll"), "QueryFullProcessImageNameA");
    if (!g_pfnQueryImageName) Fail("load QueryFullProcessImageName (requires Windows Vista+)");
    if (!CreateProcess(NULL, pszCommand, NULL, NULL, TRUE, DEBUG_PROCESS, NULL, NULL, &startup, &root))
        Fail("launch build command");
    do {
        if (!WaitForDebugEvent(&event, INFINITE)) Fail("wait for build event");
        dwContinue = DBG_CONTINUE;
        if (event.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT) {
            p = (ProcessInfo *)Allocate(sizeof(*p));
            p->dwId = event.dwProcessId;
            p->hProcess = event.u.CreateProcessInfo.hProcess;
            p->dwBase = (DWORD)event.u.CreateProcessInfo.lpBaseOfImage;
            p->pNext = g_pProcesses;
            g_pProcesses = p;
            ++dwActive;
            IdentifyTool(p);
            AddThread(p, event.dwThreadId, event.u.CreateProcessInfo.hThread);
            if (event.u.CreateProcessInfo.hFile) CloseHandle(event.u.CreateProcessInfo.hFile);
        } else {
            p = FindProcess(event.dwProcessId);
            switch (event.dwDebugEventCode) {
            case CREATE_THREAD_DEBUG_EVENT:
                AddThread(p, event.dwThreadId, event.u.CreateThread.hThread);
                break;
            case EXIT_THREAD_DEBUG_EVENT:
                RemoveThread(p, event.dwThreadId);
                break;
            case LOAD_DLL_DEBUG_EVENT:
                if (event.u.LoadDll.hFile) CloseHandle(event.u.LoadDll.hFile);
                break;
            case EXCEPTION_DEBUG_EVENT:
                dwContinue = HandleException(p, FindThread(p, event.dwThreadId), &event.u.Exception);
                break;
            case EXIT_PROCESS_DEBUG_EVENT:
                if (p->dwId == root.dwProcessId) dwExit = event.u.ExitProcess.dwExitCode;
                if (p->pszTool) {
                    if (!event.u.ExitProcess.dwExitCode && !p->dwCalls) {
                        fprintf(stderr, "Build clock: %s succeeded without a clock interception.\n", p->pszTool);
                        bClockFailure = TRUE;
                    }
                    if (p->dwCalls)
                        printf("Build clock: %s, 0x%08lx, %lu time call(s).\n", p->pszTool, p->dwStamp, p->dwCalls);
                }
                while (p->pThreads) RemoveThread(p, p->pThreads->dwId);
                for (pp = &g_pProcesses; *pp != p; pp = &(*pp)->pNext) {}
                *pp = p->pNext;
                free(p);
                --dwActive;
                break;
            }
        }
        if (!ContinueDebugEvent(event.dwProcessId, event.dwThreadId, dwContinue)) Fail("continue build event");
    } while (dwActive);
    CloseHandle(root.hThread);
    CloseHandle(root.hProcess);
    return dwExit ? dwExit : (bClockFailure ? 1 : 0);
}

static const BYTE *AtRva(const BYTE *pData, DWORD dwSize, const IMAGE_NT_HEADERS *nt, DWORD dwRva, DWORD dwNeed)
{
    const IMAGE_SECTION_HEADER *s = (const IMAGE_SECTION_HEADER *)((const BYTE *)&nt->OptionalHeader + nt->FileHeader.SizeOfOptionalHeader);
    DWORD i, dwOffset;
    for (i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (dwRva < s[i].VirtualAddress || dwRva - s[i].VirtualAddress > s[i].SizeOfRawData) continue;
        if (dwNeed > s[i].SizeOfRawData - (dwRva - s[i].VirtualAddress)) continue;
        dwOffset = s[i].PointerToRawData + dwRva - s[i].VirtualAddress;
        if (dwOffset <= dwSize && dwNeed <= dwSize - dwOffset) return pData + dwOffset;
    }
    return NULL;
}

static int CheckImage(const char *pszPath)
{
    FILE *f = fopen(pszPath, "rb");
    BYTE *pData;
    DWORD dwSize, dwRoot, dwOffset, dwPending[MAX_DIRECTORIES], dwRead = 0, dwCount = 1, i;
    const IMAGE_DOS_HEADER *dos;
    const IMAGE_NT_HEADERS *nt;
    const IMAGE_RESOURCE_DIRECTORY *directory;
    const IMAGE_RESOURCE_DIRECTORY_ENTRY *entries;
    int nResult = 2;
    if (!f) return 2;
    fseek(f, 0, SEEK_END);
    dwSize = ftell(f);
    fseek(f, 0, SEEK_SET);
    pData = (BYTE *)Allocate(dwSize);
    if (fread(pData, 1, dwSize, f) != dwSize) goto done;
    if (dwSize < sizeof(*dos)) goto done;
    dos = (const IMAGE_DOS_HEADER *)pData;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 ||
        (DWORD)dos->e_lfanew > dwSize || sizeof(*nt) > dwSize - dos->e_lfanew) goto done;
    nt = (const IMAGE_NT_HEADERS *)(pData + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != 0x10b ||
        (const BYTE *)&nt->OptionalHeader + nt->FileHeader.SizeOfOptionalHeader +
        nt->FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER) > pData + dwSize) goto done;
    if (nt->FileHeader.TimeDateStamp != LINK_TIME) { nResult = 1; goto done; }
    dwRoot = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_RESOURCE].VirtualAddress;
    if (!dwRoot) goto done;
    dwPending[0] = 0;
    while (dwRead < dwCount) {
        dwOffset = dwPending[dwRead++];
        if (dwOffset > 0xffffffffUL - dwRoot) goto done;
        directory = (const IMAGE_RESOURCE_DIRECTORY *)AtRva(pData, dwSize, nt, dwRoot + dwOffset, sizeof(*directory));
        if (!directory) goto done;
        if (directory->TimeDateStamp != RESOURCE_TIME) { nResult = 1; goto done; }
        entries = (const IMAGE_RESOURCE_DIRECTORY_ENTRY *)AtRva(pData, dwSize, nt,
            dwRoot + dwOffset + sizeof(*directory),
            (directory->NumberOfNamedEntries + directory->NumberOfIdEntries) * sizeof(*entries));
        if (!entries) goto done;
        for (i = 0; i < (DWORD)(directory->NumberOfNamedEntries + directory->NumberOfIdEntries); ++i) {
            DWORD dwTarget = ((const DWORD *)&entries[i])[1];
            if (dwTarget & 0x80000000UL) {
                if (dwCount == MAX_DIRECTORIES) goto done;
                dwPending[dwCount++] = dwTarget & 0x7fffffffUL;
            }
        }
    }
    nResult = 0;
done:
    fclose(f);
    free(pData);
    return nResult;
}

int main(int argc, char **argv)
{
    char *pszCommand;
    if (argc == 3 && !strcmp(argv[1], "--check")) return CheckImage(argv[2]);
    if (argc < 2) {
        fprintf(stderr, "Usage: clock command [arguments]\n       clock --check ROADRASH.EXE\n");
        return 2;
    }
    // Keep the child's quoting exactly as the calling batch/script supplied it.
    pszCommand = GetCommandLine();
    if (*pszCommand == '"') {
        ++pszCommand;
        while (*pszCommand && *pszCommand != '"') ++pszCommand;
        if (*pszCommand) ++pszCommand;
    } else {
        while (*pszCommand && *pszCommand != ' ' && *pszCommand != '\t') ++pszCommand;
    }
    while (*pszCommand == ' ' || *pszCommand == '\t') ++pszCommand;
    return (int)Run(pszCommand);
}
