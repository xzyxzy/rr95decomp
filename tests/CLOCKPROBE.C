// Native regression fixture for the build-clock debugger, not game code.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLOCK_TEST_EXCEPTION ((DWORD)0xe042434c)

static int TestException(void)
{
    __try {
        RaiseException(CLOCK_TEST_EXCEPTION, 0, 0, NULL);
    } __except (GetExceptionCode() == CLOCK_TEST_EXCEPTION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return 0;
    }
    return 3;
}

static DWORD WINAPI Worker(LPVOID pUnused)
{
    return TestException();
}

int main(int argc, char **argv)
{
    HANDLE hThread;
    DWORD dwId, dwExit;
    char szPath[MAX_PATH], szCommand[MAX_PATH + 32];
    STARTUPINFO startup;
    PROCESS_INFORMATION child;
    if (argc < 2) return 2;
    if (!strcmp(argv[1], "exit")) return argc == 3 ? atoi(argv[2]) : 2;
    if (!strcmp(argv[1], "quote"))
        return argc == 3 && !strcmp(argv[2], "argument with spaces") ? 0 : 3;
    if (!strcmp(argv[1], "exception")) return TestException();
    if (!strcmp(argv[1], "breakpoint")) {
        __try {
            DebugBreak();
        } __except (GetExceptionCode() == EXCEPTION_BREAKPOINT ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
            return 0;
        }
        return 3;
    }
    if (!strcmp(argv[1], "thread")) {
        hThread = CreateThread(NULL, 0, Worker, NULL, 0, &dwId);
        if (!hThread) return 4;
        WaitForSingleObject(hThread, INFINITE);
        if (!GetExitCodeThread(hThread, &dwExit)) return 5;
        CloseHandle(hThread);
        return (int)dwExit;
    }
    if (!strcmp(argv[1], "child")) {
        if (!GetModuleFileName(NULL, szPath, sizeof(szPath))) return 4;
        sprintf(szCommand, "\"%s\" exception", szPath);
        memset(&startup, 0, sizeof(startup));
        startup.cb = sizeof(startup);
        if (!CreateProcess(NULL, szCommand, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &child)) return 4;
        WaitForSingleObject(child.hProcess, INFINITE);
        if (!GetExitCodeProcess(child.hProcess, &dwExit)) return 5;
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        return (int)dwExit;
    }
    return 2;
}
