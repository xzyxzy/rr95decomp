#include "RETAIL.H"
#include "../src/NETXMIT.H"
#include "../src/SERIAL.H"

int g_nNetworkTransport;
DWORD *g_pSerialPort;
DWORD g_adwTxIdleTicks[8];

static BYTE *g_image;
static DWORD g_portStorage[(sizeof(SerialPort) + 3) / 4];
#define g_port (*(SerialPort *)g_portStorage)
static BYTE g_data[32768];
static int g_side, g_cases, g_kind, g_code, g_length, g_client, g_transport;
static DWORD g_unused, g_writeResult;
static BOOL (WINAPI *g_realWriteFile)(HANDLE,LPCVOID,DWORD,LPDWORD,LPOVERLAPPED);
typedef struct Event { DWORD kind, size, hash; } Event;
typedef struct Snapshot {
    DWORD result, timers[8];
    BYTE port[sizeof(SerialPort)];
    BYTE data[512];
} Snapshot;
static Event g_events[2][8];
static int g_count[2];

static DWORD Hash(const void *data, DWORD size)
{
    const BYTE *p = (const BYTE *)data;
    DWORD value = 2166136261UL;
    while (size--) { value ^= *p++; value *= 16777619UL; }
    return value;
}
static void Trace(DWORD kind, DWORD size, DWORD hash)
{
    Event *e;
    if (g_count[g_side] == 8) Fail("Serial trace overflow");
    e = &g_events[g_side][g_count[g_side]++]; e->kind = kind; e->size = size; e->hash = hash;
}
static BOOL WINAPI Write(HANDLE file, LPCVOID data, DWORD size, LPDWORD written, LPOVERLAPPED overlapped)
{
    if (file == GetStdHandle(STD_OUTPUT_HANDLE) || file == GetStdHandle(STD_ERROR_HANDLE)) {
        return g_realWriteFile(file, data, size, written, overlapped);
    }
    if (file != (HANDLE)0x1357 || !written || !overlapped || g_port.nError != 0) Fail("Wrong serial WriteFile arguments");
    if (g_kind == 1 && data != g_data) Fail("Serial buffer stack argument differs");
    Trace(1, size, size <= sizeof(g_data) ? Hash(data, size) : 0);
    *written = size;
    return (BOOL)g_writeResult;
}
void __fastcall SendNetworkData(int client, const char *data, int size)
{
    if (client != g_client || data != (const char *)g_data || size != g_length) Fail("Wrong socket-send arguments");
    Trace(2, size, Hash(data, size));
}
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static void Initialize(void)
{
    int i;
    DWORD *timers = g_side ? g_adwTxIdleTicks : (DWORD *)(g_image + 0x97800);
    memset(&g_port, 0xa6, sizeof(g_port)); g_port.hPort = (HANDLE)0x1357;
    for (i = 0; i < 512; ++i) g_data[i] = (BYTE)(i * 73 + g_code);
    for (i = 0; i < 8; ++i) timers[i] = 0xdead0000 + i;
    g_count[g_side] = 0; memset(g_events[g_side], 0, sizeof(g_events[g_side]));
    if (g_side) { g_nNetworkTransport = g_transport; g_pSerialPort = (DWORD *)&g_port; }
    else { *(int *)(g_image + 0x6c4cc) = g_transport; *(DWORD **)(g_image + 0x97650) = (DWORD *)&g_port; }
}
static void Run(Snapshot *s)
{
    Initialize(); memset(s, 0, sizeof(*s));
    switch (g_kind) {
    case 0:
        if (g_side) g_port.GetCommErrorText((short)g_code);
        else ((void (__fastcall *)(SerialPort *,DWORD,short))(g_image + 0x33650))(&g_port,g_unused,(short)g_code);
        break;
    case 1:
        s->result = g_side ? g_port.WriteSerialData(g_data,(short)g_length) :
            ((short (__fastcall *)(SerialPort *,DWORD,LPCVOID,short))(g_image + 0x336b0))(&g_port,g_unused,g_data,(short)g_length);
        break;
    case 2:
        s->result = g_side ? SendNetworkPacket(g_client,g_data,g_length) :
            ((DWORD (__fastcall *)(int,BYTE *,DWORD))(g_image + 0x3b830))(g_client,g_data,g_length);
        break;
    case 3:
        s->result = g_side ? ComputeChecksum(g_data,g_length) :
            ((WORD (__fastcall *)(const BYTE *,int))(g_image + 0x33980))(g_data,g_length);
        break;
    }
    memcpy(s->timers, g_side ? g_adwTxIdleTicks : (DWORD *)(g_image + 0x97800), 32);
    memcpy(&s->port, &g_port, sizeof(g_port)); memcpy(s->data, g_data, sizeof(s->data));
}
static void Check(int kind)
{
    Snapshot s[2];
    g_kind = kind; g_side = 0; Run(s); g_side = 1; Run(s + 1);
    if (memcmp(s,s+1,sizeof(*s)) || g_count[0] != g_count[1] ||
        memcmp(g_events[0],g_events[1],g_count[0]*sizeof(Event))) {
        fprintf(stderr,"Serial mismatch kind=%d case=%d code=%d length=%d client=%d transport=%d WriteFile=%lx EDX=%lx result=%lx/%lx\n",
            kind,g_cases,g_code,g_length,g_client,g_transport,g_writeResult,g_unused,s[0].result,s[1].result);
        Fail("Retail and C serial behavior differ");
    }
    ++g_cases;
}
int main(int argc, char **argv)
{
    int i, j, k;
    int lengths[] = {-32768,-1,0,1,2,6,76,510,32767};
    int frameSizes[] = {3,4,6,8,63,74,76,128,254,510};
    DWORD returns[] = {0,1,2,0x7fff,0x8000,0xffff,0xffffffff,0x80000001,0x10001};
    DWORD unused[] = {0,0x12345678,0xffffffff};
    BYTE *entry;
    if (argc != 2) Fail("Usage: SERTXPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    if (memcmp(g_awCrc16Table,g_image+0x6d648,512)) Fail("Serial CRC table differs from image");
    for (i = 0; i < 14; ++i) {
        entry = g_image + 0x6d5c8 + i * 8;
        if (g_aCommErrors[i].wCode != *(WORD *)entry || g_aCommErrors[i].wReserved != *(WORD *)(entry+2) ||
            strcmp(g_aCommErrors[i].pszText,*(char **)(entry+4))) Fail("Serial error table differs from image");
    }
    *(void **)(g_image + 0xca624) = (void *)lstrcpy;
    g_realWriteFile = (BOOL (WINAPI *)(HANDLE,LPCVOID,DWORD,LPDWORD,LPOVERLAPPED))
        GetProcAddress(GetModuleHandle("kernel32.dll"), "WriteFile");
    if (!g_realWriteFile) Fail("Cannot resolve WriteFile for probe output");
    *(void **)(g_image + 0xca6c0) = (void *)Write; HookImport("WriteFile",(void *)Write);
    Hook(0x428a0,(void *)SendNetworkData);
    for (i = 0; i < 3; ++i) {
        g_unused = unused[i];
        for (g_code = -32768; g_code <= 32767; ++g_code) Check(0);
        for (j = 0; j < 9; ++j) for (k = 0; k < 9; ++k) {
            g_length = lengths[j]; g_writeResult = returns[k]; Check(1);
        }
    }
    for (g_code = 0; g_code < 3; ++g_code) for (g_length = 1; g_length <= 510; ++g_length) Check(3);
    g_code = 71;
    for (g_client = 0; g_client < 8; ++g_client) for (i = 0; i < 3; ++i) {
        g_transport = NETWORK_TRANSPORT_TAPI + i;
        for (j = 0; j < 10; ++j) for (k = 0; k < 9; ++k) {
            g_length = frameSizes[j]; g_writeResult = returns[k]; Check(2);
        }
    }
    printf("Serial transmit: %d paired retail/C cases passed (WriteFile and socket-send boundaries controlled)\n",g_cases);
    return 0;
}
