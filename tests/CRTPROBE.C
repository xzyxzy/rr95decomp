#include "RETAIL.H"
#include <errno.h>
#include <tapi.h>
#include <unknwn.h>
#include "../src/ARCHIVE.H"
#include "../src/OBJPOOL.H"

extern int DAT_004660e8, DAT_004661f0, DAT_004662f8, DAT_00466400, DAT_00466508, DAT_00466610;
extern BYTE g_bBackBufferDDLocked;
extern int g_dwCurrentScreen;
extern unsigned g_dwMafLoaderThreadId;
extern DWORD g_dwRaceLoopActive;
extern char g_szEmpty[1];

extern int g_nLineInitBusy, g_nTelephonyActive, g_nCallState, g_nCallConnected, g_nUseCanonicalNumber;
extern HCALL g_hCall;
extern HLINE g_hLine;
extern DWORD g_dwLineDeviceId, g_dwLineApiVersion;
extern HLOCAL g_hLineDevConfig;

void DetectKeyboardLayout(void);
extern BYTE g_abControlByVk[256];
void __cdecl _dosmaperr(unsigned long);
int __cdecl __crtMessageBoxA(LPCSTR, LPCSTR, UINT);

static BYTE *g_image;
static char g_layout[9];
static int g_cases, g_side, g_load, g_message, g_active, g_popup, g_parent, g_result;
typedef struct Event { DWORD kind, value; } Event;
static Event g_events[2][32];
static int g_count[2];

static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static void Trace(DWORD kind, DWORD value)
{
    Event *e;
    if (g_count[g_side] == 32) Fail("CRT API trace overflow");
    e = &g_events[g_side][g_count[g_side]++]; e->kind = kind; e->value = value;
}
static BOOL WINAPI Layout(LPSTR text) { strcpy(text, g_layout); return TRUE; }
static HMODULE WINAPI Load(LPCSTR name)
{
    if (strcmp(name, "user32.dll")) Fail("Wrong CRT library name");
    Trace(1, 0); return g_load ? (HMODULE)0x1234 : 0;
}
static HWND WINAPI Active(void) { Trace(3, 0); return g_parent ? (HWND)0x5678 : 0; }
static HWND WINAPI Popup(HWND window)
{
    if (window != (HWND)0x5678) Fail("Wrong CRT popup owner");
    Trace(4, (DWORD)window); return (HWND)0x9abc;
}
static int WINAPI Message(HWND owner, LPCSTR text, LPCSTR caption, UINT flags)
{
    if (strcmp(text, "test text") || strcmp(caption, "test caption") || flags != 0x30) Fail("Wrong CRT message arguments");
    Trace(5, (DWORD)owner); return g_result;
}
static FARPROC WINAPI Resolve(HMODULE module, LPCSTR name)
{
    if (module != (HMODULE)0x1234) Fail("Wrong CRT module handle");
    if (!strcmp(name, "MessageBoxA")) { Trace(2, 1); return g_message ? (FARPROC)Message : 0; }
    if (!strcmp(name, "GetActiveWindow")) { Trace(2, 2); return g_active ? (FARPROC)Active : 0; }
    if (!strcmp(name, "GetLastActivePopup")) { Trace(2, 3); return g_popup ? (FARPROC)Popup : 0; }
    Fail("Unexpected CRT procedure lookup"); return 0;
}
static void CheckParse(const char *text, int base, int withEnd)
{
    long result[2];
    int errors[2], i;
    char *end[2];
    for (i = 0; i < 2; ++i) {
        errno = 87; end[i] = 0;
        result[i] = i ? strtol(text, withEnd ? end + i : 0, base) :
            ((long (__cdecl *)(const char *,char **,int))(g_image + 0x562e0))(text, withEnd ? end + i : 0, base);
        errors[i] = errno;
    }
    if (result[0] != result[1] || errors[0] != errors[1] || end[0] != end[1]) {
        fprintf(stderr,"strtol mismatch text='%s' base=%d result=%ld/%ld errno=%d/%d\n",text,base,result[0],result[1],errors[0],errors[1]);
        Fail("Retail and LIBCMT strtol differ");
    }
    ++g_cases;
}
static void CheckKeyboard(void)
{
    BYTE expected[256];
    memset(g_image + 0xc5d90, 0x5a, 256);
    memset(g_abControlByVk, 0x5a, 256);
    ((void (*)(void))(g_image + 0xe5f0))();
    memcpy(expected, g_image + 0xc5d90, 256);
    DetectKeyboardLayout();
    if (memcmp(expected, g_abControlByVk, 256)) {
        fprintf(stderr,"Keyboard map mismatch for %s\n",g_layout);
        Fail("Signed CRT parser caller differs");
    }
    ++g_cases;
}
// Keep the original TAPI-state isolation cases after those words return to
// native placement. Keyboard lookup must still ignore and preserve them.
// No telephony API is called with these fixture values.
static void CheckKeyboardWithState(DWORD pattern)
{
    DWORD *words[] = {
        (DWORD *)&g_nLineInitBusy, (DWORD *)&g_nTelephonyActive,
        (DWORD *)&g_hCall, (DWORD *)&g_hLine,
        &g_dwLineDeviceId, &g_dwLineApiVersion,
        (DWORD *)&g_nCallState, (DWORD *)&g_nCallConnected,
        (DWORD *)&g_hLineDevConfig, (DWORD *)&g_nUseCanonicalNumber
    };
    DWORD rvas[] = {0x666e0,0x666e4,0x666e8,0x666ec,0x666f0,0x666f4,0x666f8,0x67300,0x67304,0x6753c};
    unsigned i;
    for (i = 0; i < sizeof(words) / sizeof(words[0]); ++i)
        *words[i] = *(DWORD *)(g_image + rvas[i]) = pattern ^ (i * 0x10203UL);
    CheckKeyboard();
    for (i = 0; i < sizeof(words) / sizeof(words[0]); ++i) {
        DWORD expected = pattern ^ (i * 0x10203UL);
        if (*words[i] != expected || *(DWORD *)(g_image + rvas[i]) != expected)
            Fail("Keyboard lookup overwrote independent telephony state");
        *words[i] = *(DWORD *)(g_image + rvas[i]) = 0;
    }
}
// The current inter-map allocations mix pointers, DWORDs and bytes. Exercise
// their real widths without writing compiler alignment bytes, and restore the
// fixture values afterwards. No API consumes the temporary pointer patterns.
static void CheckKeyboardGapData(DWORD pattern)
{
    BYTE *slots[] = {
        (BYTE *)&DAT_004660e8, (BYTE *)&DAT_00466610,
        (BYTE *)&DAT_00466508, (BYTE *)&DAT_004661f0,
        (BYTE *)&DAT_004662f8, &g_bBackBufferDDLocked,
        (BYTE *)&DAT_00466400,
        (BYTE *)&g_dwCurrentScreen, (BYTE *)g_szEmpty, (BYTE *)&g_dwMafLoaderThreadId,
        (BYTE *)&g_dwRaceLoopActive
    };
    DWORD rvas[] = {0x660e8,0x66610,0x66508,0x661f0,0x662f8,0x75620,0x66400,0x6a660,0x67614,0x755ec,0x66680};
    BYTE widths[] = {4,4,4,4,4,1,4,4,1,4,4};
    BYTE saved[2][11][4];
    unsigned i, j;
    for (i = 0; i < sizeof(slots) / sizeof(slots[0]); ++i) {
        memcpy(saved[0][i], g_image + rvas[i], widths[i]);
        memcpy(saved[1][i], slots[i], widths[i]);
        for (j = 0; j < widths[i]; ++j)
            slots[i][j] = g_image[rvas[i] + j] = (BYTE)((pattern >> (j * 8)) ^ (i * 13));
    }
    CheckKeyboard();
    for (i = 0; i < sizeof(slots) / sizeof(slots[0]); ++i) {
        for (j = 0; j < widths[i]; ++j) {
            BYTE expected = (BYTE)((pattern >> (j * 8)) ^ (i * 13));
            if (slots[i][j] != expected || g_image[rvas[i] + j] != expected)
                Fail("Keyboard lookup overwrote independent inter-map data");
        }
        memcpy(g_image + rvas[i], saved[0][i], widths[i]);
        memcpy(slots[i], saved[1][i], widths[i]);
    }
}
static void CheckDosError(DWORD code)
{
    int error;
    unsigned long dosError;
    errno = 123; _doserrno = 456;
    ((void (__cdecl *)(unsigned long))(g_image + 0x59a70))(code);
    error = errno; dosError = _doserrno;
    errno = 123; _doserrno = 456; _dosmaperr(code);
    if (errno != error || _doserrno != dosError) Fail("Retail and LIBCMT DOS error mapping differ");
    ++g_cases;
}
static void CheckMessageBox(void)
{
    int results[2][2], i;
    BYTE *entry;
    for (g_side = 0; g_side < 2; ++g_side) {
        entry = g_side ? (BYTE *)__crtMessageBoxA : g_image + 0x5fc50;
        if (entry[5] != 0x39 || entry[6] != 0x35) Fail("Unexpected period CRT cache instruction");
        // The shipped library has no PDB symbol for this function-local static.
        **(DWORD **)(entry + 7) = 0;
        g_count[g_side] = 0; memset(g_events[g_side], 0, sizeof(g_events[g_side]));
        for (i = 0; i < 2; ++i) results[g_side][i] =
            ((int (__cdecl *)(LPCSTR,LPCSTR,UINT))entry)("test text","test caption",0x30);
    }
    if (memcmp(results[0], results[1], sizeof(results[0])) || g_count[0] != g_count[1] ||
        memcmp(g_events[0], g_events[1], g_count[0] * sizeof(Event))) Fail("Retail and LIBCMT dynamic message-box behavior differ");
    ++g_cases;
}
int main(int argc, char **argv)
{
    const char *texts[] = {
        "", " ", "\t\n+", "-", "+", "0", "-0", "00000407", "0000040c", "7fffffff", "80000000", "ffffffff",
        "-80000000", "-80000001", "2147483647", "2147483648", "-2147483648", "-2147483649", "4294967295",
        "4294967296", "18446744073709551615", "-18446744073709551616", "  +0x7fffffff!", "-0X80000000z",
        "0x", "0xg", "09", "0777", "0b101", "zZ", "123tail", "\t\n\r\f\v -123", "999999999999999999999999999999999999"
    };
    DWORD codes[] = {0,0xffffffff,0x80000000,0x7fffffff,0xffff,0x10000};
    DWORD prefixes[] = {0,0x7fff0000,0x80000000,0xf0000000};
    int languages[] = {7,9,10,11,12,16,0,0x3ff};
    unsigned i, j;
    int base, withEnd, mode;
    if (argc != 2) Fail("Usage: CRTPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    Hook(0x59af0, _errno); Hook(0x59b00, __doserrno);
    HookImport("GetKeyboardLayoutNameA", Layout); *(void **)(g_image + 0xca888) = Layout;
    HookImport("LoadLibraryA", Load); *(void **)(g_image + 0xca664) = Load;
    HookImport("GetProcAddress", Resolve); *(void **)(g_image + 0xca75c) = Resolve;
    for (i = 0; i < sizeof(texts) / sizeof(texts[0]); ++i)
        for (base = -1; base <= 37; ++base) for (withEnd = 0; withEnd < 2; ++withEnd) CheckParse(texts[i], base, withEnd);
    for (i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i)
        for (j = 0; j < sizeof(languages) / sizeof(languages[0]); ++j) {
            sprintf(g_layout,"%08lx",prefixes[i] | languages[j]); CheckKeyboard();
        }
    for (i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i)
        for (j = 0; j < sizeof(languages) / sizeof(languages[0]); ++j) {
            sprintf(g_layout,"%08lx",prefixes[i] | languages[j]);
            CheckKeyboardWithState(0xa5a5a5a5UL);
            CheckKeyboardWithState(0x5a5a5a5aUL);
        }
    for (i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i)
        for (j = 0; j < sizeof(languages) / sizeof(languages[0]); ++j) {
            sprintf(g_layout,"%08lx",prefixes[i] | languages[j]);
            CheckKeyboardGapData(0xa5a5a5a5UL);
            CheckKeyboardGapData(0x5a5a5a5aUL);
        }
    for (i = 0; i < 512; ++i) CheckDosError(i);
    for (i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i) CheckDosError(codes[i]);
    for (mode = 0; mode < 64; ++mode) {
        g_load = mode & 1; g_message = mode & 2; g_active = mode & 4; g_popup = mode & 8;
        g_parent = mode & 16; g_result = mode & 32 ? -1 : 7; CheckMessageBox();
    }
    printf("CRT: %d paired retail/LIBCMT cases passed (errno and Win32 API boundaries controlled)\n",g_cases);
    return 0;
}
