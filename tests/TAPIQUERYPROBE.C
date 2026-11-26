#include "RETAIL.H"
#include "../src/TAPIQUERY.H"

HLINEAPP g_hLineApp;
LPLINECALLSTATUS __fastcall GetCallStatus(LPLINECALLSTATUS pStatus, HCALL hCall);
static BYTE *g_retail;
static int g_side, g_kind, g_case, g_count, g_allocs, g_calls;
static DWORD g_buffer[2048];
static int g_events[256];
static struct Result {
    int result, count, events[256], allocs, calls;
    DWORD total, needed, marker;
} g_results[2];

static void Event(int value)
{
    if (g_count == 256) Fail("TAPI query trace overflow");
    g_events[g_count++] = value;
}
static void Patch(DWORD address, void *function)
{
    BYTE *p = g_retail + address - 0x400000;
    p[0] = 0xe9; *(DWORD *)(p + 1) = (DWORD)function - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void Import(const char *name, void *function, int self)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(g_retail + ((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll = (IMAGE_IMPORT_DESCRIPTOR *)(g_retail + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; dll->Name; ++dll) {
        DWORD *names = (DWORD *)(g_retail + (DWORD)dll->OriginalFirstThunk);
        DWORD *slots = (DWORD *)(g_retail + (DWORD)dll->FirstThunk);
        for (; *names; ++names, ++slots) if (!(*names & IMAGE_ORDINAL_FLAG) && !strcmp((char *)(g_retail + *names + 2), name)) {
            *slots = (DWORD)function;
            if (self) HookImport(name, function);
            return;
        }
    }
    Fail("TAPI query import absent");
}
DWORD *__fastcall AllocOrClearLocalBuffer(DWORD *buffer, DWORD size, const char *context)
{
    static const char *contexts[] = {"", "lineGetDevCaps", "lineGetAddressStatus", "lineGetAddressCaps", "lineGetCallStatus"};
    Event(1); Event(buffer != 0); Event(size);
    if (strcmp(context, contexts[g_kind])) Fail("TAPI query allocation context differs");
    if (size > sizeof(g_buffer) || ++g_allocs > 4) Fail("TAPI query allocation loop");
    if (g_case % 8 == 3 || (g_case % 8 == 5 && g_allocs == 2)) return 0;
    memset(g_buffer, 0, sizeof(g_buffer)); g_buffer[0] = size;
    return g_buffer;
}
int __fastcall HandleLineError(LONG result)
{
    Event(2); Event(result);
    if (!g_kind && result && (g_case & 16)) {
        g_hLineApp = (HLINEAPP)((DWORD)g_hLineApp + 0x100);
        *(HLINEAPP *)(g_retail + 0x666cc) = g_hLineApp;
    }
    return result && g_case % 8 == 2 ? 0 : 1;
}
static HLOCAL WINAPI Free(HLOCAL buffer)
{
    Event(3);
    if (buffer != g_buffer) Fail("TAPI query freed the wrong buffer");
    return g_case % 8 == 7 ? buffer : 0;
}
static LONG Fill(DWORD *buffer)
{
    int scenario = g_case % 8;
    if (++g_calls > 10) Fail("TAPI query retry loop");
    if (buffer != g_buffer) Fail("TAPI query uses the wrong buffer");
    Event(buffer[0]);
    buffer[2] = 0x12340000 + g_case;
    buffer[1] = scenario == 4 || scenario == 5 || scenario == 6 ? sizeof(g_buffer) : buffer[0];
    if (scenario == 2 || ((scenario == 1 || scenario == 6) && g_calls < 3)) return LINEERR_OPERATIONFAILED;
    return 0;
}
LONG WINAPI lineNegotiateAPIVersion(HLINEAPP app, DWORD device, DWORD low, DWORD high, LPDWORD version, LPLINEEXTENSIONID extension)
{
    Event(4); Event((int)app); Event(device); Event(low); Event(high);
    if (app != g_hLineApp) Fail("TAPI version retry used a stale application handle");
    if (++g_calls > 4) Fail("TAPI version retry loop");
    *version = 0x10004 + g_case;
    memset(extension, 0, sizeof(*extension));
    if (g_case % 8 == 3) return LINEERR_INCOMPATIBLEAPIVERSION;
    if (g_case % 8 == 2 || (g_case % 8 == 1 && g_calls < 3)) return LINEERR_OPERATIONFAILED;
    return 0;
}
LONG WINAPI lineGetDevCaps(HLINEAPP app, DWORD device, DWORD version, DWORD extension, LPLINEDEVCAPS caps)
{ Event(5); Event((int)app); Event(device); Event(version); Event(extension); return Fill((DWORD *)caps); }
LONG WINAPI lineGetAddressStatus(HLINE line, DWORD address, LPLINEADDRESSSTATUS status)
{ Event(6); Event((int)line); Event(address); return Fill((DWORD *)status); }
LONG WINAPI lineGetAddressCaps(HLINEAPP app, DWORD device, DWORD address, DWORD version, DWORD extension, LPLINEADDRESSCAPS caps)
{ Event(7); Event((int)app); Event(device); Event(address); Event(version); Event(extension); return Fill((DWORD *)caps); }
LONG WINAPI lineGetCallStatus(HCALL call, LPLINECALLSTATUS status)
{ Event(8); Event((int)call); return Fill((DWORD *)status); }

int main(int argc, char **argv)
{
    static DWORD addresses[] = {0x4116f0,0x411750,0x4117d0,0x4118a0,0x411840};
    int i, tests = 0;
    if (argc != 2) Fail("Usage: TAPIQUERYPROBE original.exe");
    g_retail = MapRetail(argv[1]);
    Patch(0x411670, AllocOrClearLocalBuffer); Patch(0x411920, HandleLineError);
    Import("LocalFree", Free, 1);
    Import("lineNegotiateAPIVersion", lineNegotiateAPIVersion, 0);
    Import("lineGetDevCaps", lineGetDevCaps, 0);
    Import("lineGetAddressStatus", lineGetAddressStatus, 0);
    Import("lineGetAddressCaps", lineGetAddressCaps, 0);
    Import("lineGetCallStatus", lineGetCallStatus, 0);
    for (g_kind = 0; g_kind < 5; ++g_kind) for (g_case = 0; g_case < 2048; ++g_case) {
        for (g_side = 0; g_side < 2; ++g_side) {
            void *f = g_retail + addresses[g_kind] - 0x400000;
            DWORD *buffer = g_case & 8 ? g_buffer : 0;
            DWORD device = (DWORD)g_case * 0x1020304, version = 0x10004 + g_case, extension = g_case * 3;
            int result = 0;
            struct Result *out = &g_results[g_side];
            g_count = g_calls = g_allocs = 0; memset(g_events, 0, sizeof(g_events));
            memset(g_buffer, 0x5a, sizeof(g_buffer)); g_buffer[0] = 4096;
            g_hLineApp = (HLINEAPP)0x3344; *(HLINEAPP *)(g_retail + 0x666cc) = g_hLineApp;
            switch (g_kind) {
            case 0: result = g_side ? NegotiateApiVersion(device) : ((DWORD (__fastcall *)(DWORD))f)(device); break;
            case 1: result = (int)(g_side ? GetLineDeviceCaps((LPLINEDEVCAPS)buffer, device, version) :
                ((LPLINEDEVCAPS (__fastcall *)(LPLINEDEVCAPS,DWORD,DWORD))f)((LPLINEDEVCAPS)buffer,device,version)); break;
            case 2: result = (int)(g_side ? GetLineAddressStatus((LPLINEADDRESSSTATUS)buffer, (HLINE)device, version) :
                ((LPLINEADDRESSSTATUS (__fastcall *)(LPLINEADDRESSSTATUS,HLINE,DWORD))f)((LPLINEADDRESSSTATUS)buffer,(HLINE)device,version)); break;
            case 3: result = (int)(g_side ? GetLineAddressCaps((LPLINEADDRESSCAPS)buffer, device, g_case, version, extension) :
                ((LPLINEADDRESSCAPS (__fastcall *)(LPLINEADDRESSCAPS,DWORD,DWORD,DWORD,DWORD))f)((LPLINEADDRESSCAPS)buffer,device,g_case,version,extension)); break;
            case 4: result = (int)(g_side ? GetCallStatus((LPLINECALLSTATUS)buffer, (HCALL)device) :
                ((LPLINECALLSTATUS (__fastcall *)(LPLINECALLSTATUS,HCALL))f)((LPLINECALLSTATUS)buffer,(HCALL)device)); break;
            }
            memset(out, 0, sizeof(*out)); out->result = result; out->count = g_count;
            out->allocs = g_allocs; out->calls = g_calls; memcpy(out->events, g_events, sizeof(g_events));
            out->total = g_buffer[0]; out->needed = g_buffer[1]; out->marker = g_buffer[2];
        }
        if (memcmp(g_results, g_results + 1, sizeof(g_results[0]))) {
            fprintf(stderr, "TAPI kind=%d case=%d result=%d/%d events=%d/%d\n", g_kind, g_case,
                    g_results[0].result, g_results[1].result, g_results[0].count, g_results[1].count);
            for (i = 0; i < g_results[0].count || i < g_results[1].count; ++i)
                if (g_results[0].events[i] != g_results[1].events[i])
                    fprintf(stderr, "event %d: %d/%d\n", i, g_results[0].events[i], g_results[1].events[i]);
            Fail("TAPI query differs from original");
        }
        ++tests;
    }
    printf("PASS: %d paired TAPI query cases; allocation, retry, growth and rejected-error paths\n", tests);
    return 0;
}
