#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { DWORD addr; BYTE orig; int live; } Bp;
typedef DWORD (WINAPI *FinalPathFn)(HANDLE, LPSTR, DWORD, DWORD);
static Bp bps[512];
static int nbp;
static DWORD c2pid, rootpid, curhit;
static HANDLE c2proc;
static struct { DWORD pid; HANDLE h; } procs[32];
static int nprocs;
static struct { DWORD tid; HANDLE h; DWORD step; } ths[64];
static int nths;
static FILE *in, *out;
static char line[1 << 16];
static FinalPathFn finalpath;
static DWORD neweip, neweax, newesp;
static int setregs;

static void killall(void)
{
    int i;
    for (i = 0; i < nprocs; i++) TerminateProcess(procs[i].h, 99);
}

static char *readcmd(void)
{
    if (!fgets(line, sizeof line, in)) {
        killall();
        ExitProcess(3);
    }
    line[strcspn(line, "\r\n")] = 0;
    return line;
}

static int rd(DWORD a, void *buf, DWORD n)
{
    DWORD got = 0;
    return ReadProcessMemory(c2proc, (LPCVOID)a, buf, n, &got) && got == n;
}

static void poke(DWORD a, BYTE v)
{
    DWORD w;
    WriteProcessMemory(c2proc, (LPVOID)a, &v, 1, &w);
    FlushInstructionCache(c2proc, (LPCVOID)a, 1);
}

static int bpindex(DWORD a)
{
    int i;
    for (i = 0; i < nbp; i++) if (bps[i].addr == a) return i;
    return -1;
}

static void hexout(const BYTE *b, DWORD n)
{
    static const char *hx = "0123456789abcdef";
    DWORD i;
    for (i = 0; i < n; i++) {
        fputc(hx[b[i] >> 4], out);
        fputc(hx[b[i] & 15], out);
    }
}

static void serve(void)
{
    static BYTE buf[1 << 16];
    for (;;) {
        char *c = readcmd();
        if (!strncmp(c, "cont", 4)) return;
        if (!strncmp(c, "kill", 4)) { killall(); ExitProcess(4); }
        if (!strncmp(c, "off ", 4) || !strncmp(c, "on ", 3)) {
            int on = c[1] == 'n', i = bpindex(strtoul(c + (on ? 3 : 4), NULL, 16));
            if (i >= 0 && bps[i].live != on) {
                bps[i].live = on;
                if (bps[i].addr != curhit) poke(bps[i].addr, (BYTE)(on ? 0xCC : bps[i].orig));
            }
            continue;
        }
        if (!strncmp(c, "wr ", 3)) {
            DWORD a, i, n, w = 0;
            char *h = strchr(c + 3, ' ');
            a = strtoul(c + 3, NULL, 16);
            n = h ? (DWORD)strlen(h + 1) / 2 : 0;
            for (i = 0; i < n && i < sizeof buf; i++) {
                unsigned v;
                sscanf(h + 1 + 2 * i, "%2x", &v);
                buf[i] = (BYTE)v;
            }
            fputs(n && WriteProcessMemory(c2proc, (LPVOID)a, buf, n, &w) && w == n ? "ok\n" : "err\n", out);
            fflush(out);
            continue;
        }
        if (!strncmp(c, "skip ", 5)) {
            sscanf(c + 5, "%lx %lx %lx", &neweip, &neweax, &newesp);
            setregs = 1;
            continue;
        }
        if (!strncmp(c, "rd ", 3)) {
            DWORD a, n;
            sscanf(c + 3, "%lx %lu", &a, &n);
            if (n > sizeof buf || !rd(a, buf, n)) fputs("err", out);
            else hexout(buf, n);
            fputc('\n', out);
        } else if (!strncmp(c, "rl ", 3)) {
            DWORD node, nextoff, n, max, k = 0, soff = 0, smask = 0, sval = 1;
            sscanf(c + 3, "%lx %lu %lu %lu %lu %lu %lu", &node, &nextoff, &n, &max, &soff, &smask, &sval);
            while (node && k < max && n <= sizeof buf) {
                if (!rd(node, buf, n)) { fputs("err", out); break; }
                fprintf(out, "%lx:", node);
                hexout(buf, n);
                fputc(' ', out);
                if (smask && soff < n && (buf[soff] & smask) == sval) break;
                if (nextoff + 4 <= n) node = *(DWORD *)(buf + nextoff);
                else if (!rd(node + nextoff, &node, 4)) break;
                k++;
            }
            fputc('\n', out);
        } else {
            fputs("err\n", out);
        }
        fflush(out);
    }
}

static HANDLE thread(DWORD tid)
{
    int i;
    for (i = 0; i < nths; i++) if (ths[i].tid == tid) return ths[i].h;
    return NULL;
}

int main(int argc, char **argv)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    SECURITY_ATTRIBUTES sa;
    HANDLE log, nul;
    DEBUG_EVENT ev;
    DWORD exitcode = 0;
    int done = 0;
    if (argc < 3) {
        fprintf(stderr, "usage: dbgstub <logfile> <command line>\n");
        return 2;
    }
    in = stdin;
    out = stdout;
    for (;;) {
        char *c = readcmd();
        if (!strncmp(c, "run", 3)) break;
        if (!strncmp(c, "bp ", 3) && nbp < 512) {
            bps[nbp].addr = strtoul(c + 3, NULL, 16);
            bps[nbp++].live = 1;
        }
    }
    finalpath = (FinalPathFn)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetFinalPathNameByHandleA");
    if (!finalpath) {
        fprintf(out, "fail %lu\n", GetLastError());
        fflush(out);
        return 1;
    }
    sa.nLength = sizeof sa;
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;
    log = CreateFileA(argv[1], GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, NULL);
    nul = CreateFileA("NUL", GENERIC_READ, 0, &sa, OPEN_EXISTING, 0, NULL);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = log;
    si.hStdError = log;
    if (!CreateProcessA(NULL, argv[2], NULL, NULL, TRUE, DEBUG_PROCESS, NULL, NULL, &si, &pi)) {
        fprintf(out, "fail %lu\n", GetLastError());
        fflush(out);
        return 1;
    }
    rootpid = pi.dwProcessId;
    while (!done && WaitForDebugEvent(&ev, INFINITE)) {
        DWORD status = DBG_CONTINUE;
        switch (ev.dwDebugEventCode) {
        case CREATE_PROCESS_DEBUG_EVENT: {
            char path[MAX_PATH] = "";
            size_t L;
            if (nprocs < 32) { procs[nprocs].pid = ev.dwProcessId; procs[nprocs++].h = ev.u.CreateProcessInfo.hProcess; }
            if (ev.u.CreateProcessInfo.hFile) {
                finalpath(ev.u.CreateProcessInfo.hFile, path, MAX_PATH, 0);
                CloseHandle(ev.u.CreateProcessInfo.hFile);
            }
            L = strlen(path);
            if (L >= 7 && !_stricmp(path + L - 7, "\\c2.exe")) {
                int i;
                c2pid = ev.dwProcessId;
                c2proc = ev.u.CreateProcessInfo.hProcess;
                nths = 0;
                ths[nths].tid = ev.dwThreadId;
                ths[nths].h = ev.u.CreateProcessInfo.hThread;
                ths[nths++].step = 0;
                for (i = 0; i < nbp; i++) {
                    rd(bps[i].addr, &bps[i].orig, 1);
                    poke(bps[i].addr, 0xCC);
                }
                fprintf(out, "c2start %lx %lu\n", (DWORD)ev.u.CreateProcessInfo.lpBaseOfImage, c2pid);
                fflush(out);
                serve();
            }
            break;
        }
        case CREATE_THREAD_DEBUG_EVENT:
            if (ev.dwProcessId == c2pid && nths < 64) {
                ths[nths].tid = ev.dwThreadId;
                ths[nths].h = ev.u.CreateThread.hThread;
                ths[nths++].step = 0;
            }
            break;
        case LOAD_DLL_DEBUG_EVENT:
            if (ev.u.LoadDll.hFile) CloseHandle(ev.u.LoadDll.hFile);
            break;
        case EXCEPTION_DEBUG_EVENT: {
            EXCEPTION_RECORD *er = &ev.u.Exception.ExceptionRecord;
            DWORD a = (DWORD)er->ExceptionAddress;
            if (ev.dwProcessId == c2pid && er->ExceptionCode == EXCEPTION_BREAKPOINT && bpindex(a) >= 0) {
                int i = bpindex(a), k;
                HANDLE h = thread(ev.dwThreadId);
                CONTEXT ctx;
                DWORD stk[4] = {0, 0, 0, 0};
                ctx.ContextFlags = CONTEXT_FULL;
                GetThreadContext(h, &ctx);
                rd(ctx.Esp, stk, sizeof stk);
                fprintf(out, "hit %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx\n", a,
                        ctx.Eax, ctx.Ecx, ctx.Edx, ctx.Ebx, ctx.Esp, ctx.Ebp, ctx.Esi, ctx.Edi,
                        stk[0], stk[1], stk[2], stk[3]);
                fflush(out);
                curhit = a;
                serve();
                curhit = 0;
                poke(a, bps[i].orig);
                ctx.Eip = a;
                if (setregs) {
                    ctx.Eip = neweip;
                    ctx.Eax = neweax;
                    ctx.Esp = newesp;
                    setregs = 0;
                }
                ctx.EFlags |= 0x100;
                SetThreadContext(h, &ctx);
                for (k = 0; k < nths; k++) if (ths[k].tid == ev.dwThreadId) ths[k].step = a;
            } else if (ev.dwProcessId == c2pid && er->ExceptionCode == EXCEPTION_SINGLE_STEP) {
                int k, handled = 0;
                for (k = 0; k < nths; k++)
                    if (ths[k].tid == ev.dwThreadId && ths[k].step) {
                        int i = bpindex(ths[k].step);
                        if (i >= 0 && bps[i].live) poke(ths[k].step, 0xCC);
                        ths[k].step = 0;
                        handled = 1;
                    }
                if (!handled) status = DBG_EXCEPTION_NOT_HANDLED;
            } else if (er->ExceptionCode == EXCEPTION_BREAKPOINT) {
                status = DBG_CONTINUE;
            } else {
                status = DBG_EXCEPTION_NOT_HANDLED;
            }
            break;
        }
        case EXIT_PROCESS_DEBUG_EVENT:
            if (ev.dwProcessId == c2pid) {
                fprintf(out, "c2exit %lu\n", ev.u.ExitProcess.dwExitCode);
                fflush(out);
                c2pid = 0;
            }
            if (ev.dwProcessId == rootpid) {
                exitcode = ev.u.ExitProcess.dwExitCode;
                done = 1;
            }
            break;
        }
        ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, status);
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(log);
    fprintf(out, "exit %lu\n", exitcode);
    fflush(out);
    return 0;
}
