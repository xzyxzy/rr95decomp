// Isolated method probe. Map an in-memory copy of the secondary executable;
// never run its entry point or access a serial device. I/O, time and CRT call
// boundaries are replaced only in that private copy, as in the existing probes.
#include "../../../tests/RETAIL.H"
#include "../../../src/SERIAL.H"

extern "C" {
DWORD *g_pSerialPort;
extern DWORD g_dwSerialModemTick;
int EnableSerialModemAutoAnswer(void);
}
char DAT_0046d580[] = "OK\r";
void WaitForModemTick(void);

static BYTE *g_ann;
static DWORD g_storage[(sizeof(SerialPort) + 3) / 4];
#define g_port (*(SerialPort *)g_storage)
static BYTE g_queue[512], g_read[512], g_output[96];
static int g_side, g_kind, g_case, g_cases, g_capture;
static int g_events[4096], g_eventCount;
static int g_writes, g_checks, g_sinceWrite, g_delivered;
static int g_inputOffset, g_inputSize, g_chunk, g_due;
static const char *g_input;
static DWORD g_now;
static short g_writeResult;
static DWORD (WINAPI *g_realTick)(void);
static void (WINAPI *g_realSleep)(DWORD);

struct Snapshot {
    DWORD result, now, lastTick;
    int eventCount, events[4096];
    BYTE object[sizeof(SerialPort)], queue[512], output[96];
};
static Snapshot g_results[2];

static void Event(int value)
{
    if (g_eventCount == 4096) Fail("Modem trace overflow");
    g_events[g_eventCount++] = value;
}

static DWORD Hash(const void *pData, int nSize)
{
    const BYTE *p = (const BYTE *)pData;
    DWORD value = 0;
    while (nSize-- > 0) value = value * 33 + *p++;
    return value;
}

static DWORD WINAPI Tick(void)
{
    if (!g_capture) return g_realTick();
    Event(1); Event(g_now);
    return g_now++;
}

static void WINAPI SleepProbe(DWORD dwDelay)
{
    if (!g_capture) { g_realSleep(dwDelay); return; }
    Event(2); Event(dwDelay);
    g_now += dwDelay;
}

static short Written(SerialPort *p, const void *pData, short nSize)
{
    if (p != &g_port || nSize < 0 || nSize > 128) Fail("Unexpected modem write");
    Event(3); Event(nSize); Event(Hash(pData, nSize));
    p->nError = 0;
    ++g_writes;
    g_sinceWrite = 0;
    g_delivered = 0;
    return g_writeResult;
}

short SerialPort::WriteSerialData(LPCVOID pData, short nSize)
{
    return Written(this, pData, nSize);
}

static short __fastcall ReferenceWrite(SerialPort *p, DWORD, LPCVOID pData, short nSize)
{
    return Written(p, pData, nSize);
}

static void Append(SerialPort *p, const char *pData, int nSize)
{
    if (p->nQueueWrite + nSize > sizeof(g_queue)) Fail("Mock receive overflow");
    memcpy(p->pQueuedData + p->nQueueWrite, pData, nSize);
    p->nQueueWrite += nSize;
}

extern "C" int __fastcall CheckSerialData(SerialPort *p)
{
    static const int due[] = {0, 1, 2, 17, 18, 35, 36, 53, 54, 60};
    static const char *responses[] = {"OK\rX", "ok\rX", "noiseOK\rX", "OK\r", "ERROR\rX"};
    if (p != &g_port) Fail("Unexpected modem read object");
    Event(4);
    ++g_checks;
    if (g_kind == 2 || g_kind == 4 || g_kind == 7) {
        if (g_checks >= g_due && g_inputOffset < g_inputSize) {
            int n = g_inputSize - g_inputOffset;
            if (n > g_chunk) n = g_chunk;
            Append(p, g_input + g_inputOffset, n);
            g_inputOffset += n;
        }
    } else if (g_writes && !g_delivered) {
        ++g_sinceWrite;
        if (g_sinceWrite > due[(g_case + g_writes * 3) % 10]) {
            const char *response = responses[(g_case / 10 + g_writes) % 5];
            Append(p, response, strlen(response));
            g_delivered = 1;
        }
    }
    return p->nQueueWrite - p->nQueueRead;
}

static void __fastcall IgnoreCookie(DWORD) {}

template<class T> static void Patch(DWORD address, T function)
{
    BYTE *p = g_ann + address - 0x00400000;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)function - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

template<class T> static void Import(const char *name, T function)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(g_ann + ((IMAGE_DOS_HEADER *)g_ann)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll = (IMAGE_IMPORT_DESCRIPTOR *)(g_ann + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; dll->Name; ++dll) {
        DWORD *names = (DWORD *)(g_ann + (DWORD)dll->OriginalFirstThunk);
        DWORD *slots = (DWORD *)(g_ann + (DWORD)dll->FirstThunk);
        for (; *names; ++names, ++slots) {
            if (!(*names & IMAGE_ORDINAL_FLAG) && !strcmp((char *)(g_ann + *names + 2), name)) {
                *slots = (DWORD)function;
                return;
            }
        }
    }
    Fail("Missing secondary import");
}

static void Initialize(void)
{
    static const char *inputs[] = {"", "\r", "\n", "CONNECT 19200\rX", "\n\nCONNECT\rX",
                                    "connect\rX", "no carrier\rX", "abc\n\rX", "OK\rX"};
    static const short writes[] = {0, 1, -1, 7, (short)0x8000, 0x7fff};
    memset(g_storage, 0, sizeof(g_storage));
    memset(g_queue, 0xa5, sizeof(g_queue));
    memset(g_read, 0xa5, sizeof(g_read));
    memset(g_output, 0xa5, sizeof(g_output));
    memset(g_events, 0, sizeof(g_events));
    g_port.pQueuedData = g_queue;
    g_port.pReadBuffer = g_read;
    g_port.nReadPosition = 3;
    g_port.dwReadBytes = 19;
    g_port.dwUnused134 = g_case % 4 == 3;
    g_pSerialPort = g_case % 7 ? (DWORD *)&g_port : 0;
    *(DWORD **)(g_ann + 0x001d5184) = g_pSerialPort;
    g_now = g_case & 1 ? 0xfffffff0UL : 1000;
    g_dwSerialModemTick = g_case % 3 ? g_now - (g_case % 3 == 1 ? 5 : 40) : 0;
    *(DWORD *)(g_ann + 0x001d5188) = g_dwSerialModemTick;
    g_eventCount = g_writes = g_checks = g_sinceWrite = g_delivered = 0;
    g_input = inputs[g_case % 9];
    g_inputSize = strlen(g_input);
    g_inputOffset = 0;
    g_due = g_case % 4;
    g_chunk = 1 + g_case % 7;
    g_writeResult = writes[g_case % 6];
    if (g_kind == 3) {
        static const char *buffered[] = {"OK\rX", "OK\r", "xOK\rX", "xok\rX", "no OK\r here", "absent"};
        const char *p = buffered[g_case % 6];
        Append(&g_port, p, strlen(p));
        g_port.nQueueRead = g_case % 3;
    }
}

static void Run(Snapshot *s)
{
    static const int limits[] = {1, 2, 3, 8, 80};
    static const int polls[] = {-1, 0, 1, 2, 30};
    DWORD result = 0;
    Initialize();
    g_capture = 1;
    switch (g_kind) {
    case 0:
        result = (WORD)(g_side ? g_port.EnableModemAutoAnswer() :
            ((short (__fastcall *)(SerialPort *, DWORD))(g_ann + 0x00077ab0))(&g_port, 0));
        break;
    case 1:
        result = g_side ? g_port.HangUpModem() :
            ((int (__fastcall *)(SerialPort *, DWORD))(g_ann + 0x00077ae0))(&g_port, 0);
        break;
    case 2:
        result = g_side ? g_port.CheckModemConnection() :
            ((int (__fastcall *)(SerialPort *, DWORD))(g_ann + 0x00077af0))(&g_port, 0);
        break;
    case 3:
        result = (WORD)(g_side ? g_port.FindModemResponse("OK\r") :
            ((short (__fastcall *)(SerialPort *, DWORD, const char *))(g_ann + 0x00077d90))(&g_port, 0, "OK\r"));
        break;
    case 4:
        if (g_side) g_port.FlushModemInput();
        else ((void (__fastcall *)(SerialPort *, DWORD))(g_ann + 0x00077c90))(&g_port, 0);
        break;
    case 5:
        result = (WORD)(g_side ? g_port.WriteModemString("ATTEST\r") :
            ((short (__fastcall *)(SerialPort *, DWORD, const char *))(g_ann + 0x00077e20))(&g_port, 0, "ATTEST\r"));
        break;
    case 6:
        result = (WORD)(g_side ? g_port.DisableModemAutoAnswer() :
            ((short (__fastcall *)(SerialPort *, DWORD))(g_ann + 0x00077e60))(&g_port, 0));
        break;
    case 7:
        result = g_side ? g_port.ReadModemLine((char *)g_output, limits[g_case % 5], polls[(g_case / 5) % 5]) :
            ((WORD (__fastcall *)(SerialPort *, DWORD, char *, int, int))(g_ann + 0x00077e90))(
                &g_port, 0, (char *)g_output, limits[g_case % 5], polls[(g_case / 5) % 5]);
        break;
    case 8:
        result = g_side ? g_port.ResetModem() :
            ((int (__fastcall *)(SerialPort *, DWORD))(g_ann + 0x00077fb0))(&g_port, 0);
        break;
    case 9:
        result = g_side ? g_port.SendModemCommand("ATTEST\r") :
            ((int (__fastcall *)(SerialPort *, DWORD, const char *))(g_ann + 0x00077fe0))(&g_port, 0, "ATTEST\r");
        break;
    case 10:
        if (g_side) WaitForModemTick();
        else ((void (__cdecl *)(void))(g_ann + 0x00078710))();
        break;
    case 11:
        result = g_side ? EnableSerialModemAutoAnswer() :
            ((int (__cdecl *)(void))(g_ann + 0x00078780))();
        break;
    }
    g_capture = 0;
    memset(s, 0, sizeof(*s));
    s->result = result;
    s->now = g_now;
    s->lastTick = g_side ? g_dwSerialModemTick : *(DWORD *)(g_ann + 0x001d5188);
    s->eventCount = g_eventCount;
    memcpy(s->events, g_events, sizeof(g_events));
    memcpy(s->object, g_storage, sizeof(SerialPort));
    memcpy(s->queue, g_queue, sizeof(g_queue));
    memcpy(s->output, g_output, sizeof(g_output));
}

static LONG WINAPI Crash(EXCEPTION_POINTERS *p)
{
    fprintf(stderr, "Modem probe crash: side=%d kind=%d case=%d pc=%p code=%lx\n",
            g_side, g_kind, g_case, p->ExceptionRecord->ExceptionAddress, p->ExceptionRecord->ExceptionCode);
    ExitProcess(3);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main(int argc, char **argv)
{
    int i;
    if (argc != 2) Fail("Usage: MODEMPROBE anniversary.exe");
    SetUnhandledExceptionFilter(Crash);
    g_ann = MapTestImage(argv[1], 0);
    if (memcmp(g_ann + 0x001a44d8, "OK\r", 4)) Fail("Secondary modem response differs");
    g_realTick = (DWORD (WINAPI *)(void))GetProcAddress(GetModuleHandle("kernel32.dll"), "GetTickCount");
    g_realSleep = (void (WINAPI *)(DWORD))GetProcAddress(GetModuleHandle("kernel32.dll"), "Sleep");
    Import("GetTickCount", Tick);
    Import("Sleep", SleepProbe);
    HookImport("GetTickCount", (void *)Tick);
    HookImport("Sleep", (void *)SleepProbe);
    Patch(0x00402c98, IgnoreCookie);
    Patch(0x0040283d, _strnicmp);
    Patch(0x00405e70, strncmp);
    Patch(0x00405006, memcpy);
    Patch(0x004784e0, CheckSerialData);
    Patch(0x00478620, ReferenceWrite);
    for (g_kind = 0; g_kind < 12; ++g_kind) {
        for (g_case = 0; g_case < 450; ++g_case) {
            g_side = 0; Run(g_results);
            g_side = 1; Run(g_results + 1);
            if (memcmp(g_results, g_results + 1, sizeof(*g_results))) {
                fprintf(stderr, "Modem mismatch kind=%d case=%d returns=%lx/%lx events=%d/%d ticks=%lu/%lu\n",
                        g_kind, g_case, g_results[0].result, g_results[1].result,
                        g_results[0].eventCount, g_results[1].eventCount,
                        g_results[0].lastTick, g_results[1].lastTick);
                for (i = 0; i < g_results[0].eventCount && i < g_results[1].eventCount; ++i)
                    if (g_results[0].events[i] != g_results[1].events[i]) {
                        fprintf(stderr, "First event difference at %d: %d / %d\n", i,
                                g_results[0].events[i], g_results[1].events[i]);
                        break;
                    }
                Fail("Secondary binary and modem hypothesis disagree");
            }
            ++g_cases;
        }
    }
    printf("PASS: %d paired secondary/modem cases, including replies, bounds, timeouts and tick wrap.\n", g_cases);
    return 0;
}
