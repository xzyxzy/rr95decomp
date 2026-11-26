#include "RETAIL.H"
#include "../src/INPUT.H"

int __fastcall BeginControlRebind(MenuControl *);
int __fastcall ApplyControlDefaults(MenuControl *);
int __fastcall InitControlConfigDialog(MenuControl *);
extern BYTE g_aKeyboardDefaultBindings[22], g_aJoystickDefaultBindings[22];
extern BYTE g_bBindingAnyButtonPressed, g_bSkipJoystickButtonsUp;
BYTE g_aControlBindings[40], g_abJoystickPresent[2], g_abControlByVk[256];
extern char g_szHotkeyPrefix[2];
char **g_pLocaleStrings;
HWND g_dwMainWindow = (HWND)0x1234;

enum { PEEK = 1, KEYS, JOYSTICK, FOCUS, OPEN_KEY, SAVE_KEY, CLOSE_KEY, CAPS };
typedef struct Event { DWORD kind, a, b, c; } Event;
typedef struct Snapshot {
    int result, selected;
    BYTE bindings[40], labels[9][64], enabled[22], keySeen, joySeen;
    int locale[9];
} Snapshot;
static BYTE *g_image;
static int g_side, g_count[2], g_cases, g_binding, g_scenario, g_step, g_drain;
static Event g_events[2][512];
static BYTE g_initial[40];
static MenuControl g_controls[22];
static char g_text[0x200][12];
static char *g_strings[0x200];
static int g_keys[8], g_joys[8], g_steps;
static int g_regFail, g_keyFail, g_axisFail, g_buttonFail, g_enabled, g_raw;
static DWORD g_caps, g_preset;
static JOYINFOEX g_info;

static DWORD Hash(const void *p, DWORD n)
{
    const BYTE *b = (const BYTE *)p;
    DWORD h = 2166136261UL;
    while (n--) { h ^= *b++; h *= 16777619UL; }
    return h;
}
static void Trace(DWORD kind, DWORD a, DWORD b, DWORD c)
{
    Event *e;
    if (g_count[g_side] == 512) Fail("Input loop exceeded fixture trace limit");
    e = &g_events[g_side][g_count[g_side]++];
    e->kind = kind; e->a = a; e->b = b; e->c = c;
}
void __fastcall RefreshDialogFocus(HWND hWnd) { Trace(FOCUS, (DWORD)hWnd, 0, 0); }
static BOOL WINAPI Peek(MSG *msg, HWND window, UINT first, UINT last, UINT remove)
{
    if (window != g_dwMainWindow || first != WM_KEYDOWN || last != WM_SYSKEYUP || remove != PM_REMOVE) {
        Fail("Wrong keyboard message drain");
    }
    memset(msg, 0, sizeof(*msg));
    Trace(PEEK, g_drain, 0, 0);
    if (g_drain) { --g_drain; return 1; }
    return 0;
}
static BOOL WINAPI Keyboard(BYTE *keys)
{
    int i;
    for (i = 0; i < 256; ++i) if (keys[i]) Fail("Keyboard state was not zeroed");
    if (++g_step >= g_steps) Fail("Input capture did not terminate within the script");
    Trace(KEYS, g_step, g_keys[g_step], g_keyFail);
    if (g_keyFail) return 0;
    if (g_keys[g_step]) keys[g_keys[g_step]] = 0x80;
    return 1;
}
static MMRESULT WINAPI Joystick(UINT id, JOYINFOEX *info)
{
    DWORD flags = info->dwFlags;
    int input = g_joys[g_step < 0 ? 0 : g_step];
    if (id || info->dwSize != sizeof(*info) || (flags != 0x80f && flags != 0xc0)) Fail("Wrong joystick request");
    Trace(JOYSTICK, flags, input, g_step);
    if ((flags == 0x80f && g_axisFail) || (flags == 0xc0 && g_buttonFail)) return JOYERR_UNPLUGGED;
    if (g_raw) {
        *info = g_info;
    } else {
        memset(info, 0, sizeof(*info));
        info->dwXpos = info->dwYpos = info->dwRpos = 30000;
        info->dwPOV = 0xffff;
        if (input >= 1 && input <= 32) info->dwButtons = 1UL << (input - 1);
        switch (input) {
        case 0x21: info->dwPOV = 0; break;
        case 0x22: info->dwPOV = 9000; break;
        case 0x23: info->dwPOV = 18000; break;
        case 0x24: info->dwPOV = 27000; break;
        case 0x25: info->dwYpos = 0; break;
        case 0x26: info->dwXpos = 60000; break;
        case 0x27: info->dwYpos = 60000; break;
        case 0x28: info->dwXpos = 0; break;
        case 0x29: info->dwRpos = 60000; break;
        case 0x2a: info->dwRpos = 0; break;
        }
    }
    info->dwSize = sizeof(*info); info->dwFlags = flags;
    return JOYERR_NOERROR;
}
static MMRESULT WINAPI Capabilities(UINT id, JOYCAPS *caps, UINT size)
{
    if (id || size != 0x194) Fail("Wrong joystick capability request");
    Trace(CAPS, id, size, 0);
    memset(caps, 0, size);
    caps->wCaps = g_caps;
    return 0;
}
static LONG WINAPI OpenKey(HKEY key, const char *name, DWORD options, REGSAM access, HKEY *out)
{
    if (key != HKEY_LOCAL_MACHINE || strcmp(name, "SOFTWARE\\Electronic Arts\\RoadRash 95") || options || access != KEY_ALL_ACCESS) {
        Fail("Wrong control registry key");
    }
    Trace(OPEN_KEY, options, access, g_regFail);
    *out = (HKEY)0x4567;
    return g_regFail ? ERROR_ACCESS_DENIED : ERROR_SUCCESS;
}
static LONG WINAPI SaveKey(HKEY key, const char *name, DWORD reserved, DWORD type, const BYTE *bytes, DWORD size)
{
    if (key != (HKEY)0x4567 || strcmp(name, "Controls") || reserved || type != REG_BINARY || size != 22) Fail("Wrong binding persistence");
    Trace(SAVE_KEY, Hash(bytes, size), size, type);
    return ERROR_SUCCESS;
}
static LONG WINAPI CloseKey(HKEY key)
{
    if (key != (HKEY)0x4567) Fail("Wrong registry key close");
    Trace(CLOSE_KEY, 0, 0, 0);
    return ERROR_SUCCESS;
}
static void Hook(DWORD rva, void *fn)
{
    g_image[rva] = 0xe9;
    *(DWORD *)(g_image + rva + 1) = (DWORD)fn - (DWORD)(g_image + rva + 5);
}
static void Import(const char *name, void *fn)
{
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)g_image;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(g_image + dos->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *dll = (IMAGE_IMPORT_DESCRIPTOR *)(g_image + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    DWORD *names, *slots;
    HookImport(name, fn);
    for (; dll->Name; ++dll) {
        names = (DWORD *)(g_image + (DWORD)dll->OriginalFirstThunk);
        slots = (DWORD *)(g_image + (DWORD)dll->FirstThunk);
        for (; *names; ++names, ++slots) {
            if (*names & IMAGE_ORDINAL_FLAG) continue;
            if (!strcmp((char *)(g_image + *names + 2), name)) { *slots = (DWORD)fn; return; }
        }
    }
    Fail("Retail import not found");
}
static void Initialize(void)
{
    int i;
    MenuControl *controls = g_side ? g_inputControls : (MenuControl *)(g_image + 0x65ae0);
    BYTE *bindings = g_side ? g_aControlBindings : g_image + 0x65fb8;
    char *labels = g_side ? g_aszControlLabels[0] : (char *)(g_image + 0x81bc8);
    JOYCAPS *caps = g_side ? &g_JoystickCaps : (JOYCAPS *)(g_image + 0x81e10);
    g_count[g_side] = 0; g_step = -1; g_drain = 2;
    memcpy(controls, g_controls, sizeof(g_controls));
    memcpy(bindings, g_initial, sizeof(g_initial));
    memset(labels, 0xcd, 576);
    for (i = 0; i < 9; ++i) strcpy(labels + i * 64, "seed ");
    for (i = 0; i < 0x200; ++i) g_strings[i] = g_text[i];
    memset(caps, 0, sizeof(*caps)); caps->wCaps = g_caps;
    if (g_side) {
        g_pRebindingItem = controls + 13 + (g_binding < 9 ? g_binding : 0);
        g_abJoystickPresent[0] = (BYTE)g_enabled;
        g_bBindingAnyButtonPressed = g_bSkipJoystickButtonsUp = 0;
        g_pLocaleStrings = g_strings;
    } else {
        *(MenuControl **)(g_image + 0x81e08) = controls + 13 + (g_binding < 9 ? g_binding : 0);
        g_image[0x65fe0] = (BYTE)g_enabled;
        g_image[0xc5ba2] = g_image[0xc5ba3] = 0;
        *(char ***)(g_image + 0x75378) = g_strings;
        *(HWND *)(g_image + 0x753dc) = g_dwMainWindow;
    }
}
static void Run(int kind, Snapshot *s)
{
    ControlBinding *binding;
    MenuControl *controls, row;
    char *labels;
    int i;
    Initialize();
    memset(s, 0, sizeof(*s));
    binding = (ControlBinding *)(g_side ? g_aControlBindings : g_image + 0x65fb8) + g_binding;
    controls = g_side ? g_inputControls : (MenuControl *)(g_image + 0x65ae0);
    labels = g_side ? g_aszControlLabels[0] : (char *)(g_image + 0x81bc8);
    switch (kind) {
    case 0:
        if (g_side) FormatControlBindingLabel(binding);
        else ((void (__fastcall *)(ControlBinding *))(g_image + 0xe7b0))(binding);
        break;
    case 1:
        if (g_side) ClearControlBinding(binding);
        else ((void (__fastcall *)(ControlBinding *))(g_image + 0xfbf0))(binding);
        break;
    case 2:
        if (g_side) CaptureControlInput(binding);
        else ((void (__fastcall *)(ControlBinding *))(g_image + 0xe760))(binding);
        break;
    case 3:
        if (g_side) WaitForControlInput(binding);
        else ((void (__fastcall *)(ControlBinding *))(g_image + 0xfc70))(binding);
        break;
    case 4:
        if (g_side) RebindControls(controls + 13 + g_binding);
        else ((void (__fastcall *)(MenuControl *))(g_image + 0xe690))(controls + 13 + g_binding);
        break;
    case 5:
        if (g_side) EnableControlRebind();
        else ((void (*)(void))(g_image + 0xe6d0))();
        break;
    case 6:
        s->result = g_side ? BeginControlRebind(controls + g_binding) :
            ((int (__fastcall *)(MenuControl *))(g_image + 0xe580))(controls + g_binding);
        break;
    case 7:
        row.nNextScreen = 0x134;
        s->result = g_side ? InitControlConfigDialog(&row) :
            ((int (__fastcall *)(MenuControl *))(g_image + 0xfd90))(&row);
        break;
    case 8:
        row.dwCtrlId = g_preset;
        s->result = g_side ? ApplyControlDefaults(&row) :
            ((int (__fastcall *)(MenuControl *))(g_image + 0xfdf0))(&row);
        break;
    case 9: s->result = g_side ? ScanKeyboardInput() : ((int (*)(void))(g_image + 0xfb50))(); break;
    case 10: s->result = g_side ? PollJoystickAxis() : ((int (*)(void))(g_image + 0xf6d0))(); break;
    case 11: s->result = g_side ? PollJoystickButtons() : ((int (*)(void))(g_image + 0xf7a0))(); break;
    }
    memcpy(s->bindings, g_side ? g_aControlBindings : g_image + 0x65fb8, sizeof(s->bindings));
    memcpy(s->labels, labels, sizeof(s->labels));
    for (i = 0; i < 22; ++i) s->enabled[i] = controls[i].bEnabled;
    for (i = 0; i < 9; ++i) s->locale[i] = g_strings[0xa0 + i] == g_text[0xa0 + i] ? -1 : (g_strings[0xa0 + i] - labels) / 64;
    s->selected = (g_side ? g_pRebindingItem : *(MenuControl **)(g_image + 0x81e08)) - controls;
    s->keySeen = g_side ? g_bBindingAnyButtonPressed : g_image[0xc5ba2];
    s->joySeen = g_side ? g_bSkipJoystickButtonsUp : g_image[0xc5ba3];
}
static void Check(int kind)
{
    Snapshot s[2];
    g_side = 0; Run(kind, s);
    g_side = 1; Run(kind, s + 1);
    if (memcmp(s, s + 1, sizeof(*s)) || g_count[0] != g_count[1] ||
        memcmp(g_events[0], g_events[1], g_count[0] * sizeof(Event))) {
        fprintf(stderr, "Input mismatch kind=%d binding=%d scenario=%d cases=%d result=%d/%d events=%d/%d\n",
                kind, g_binding, g_scenario, g_cases, s[0].result, s[1].result, g_count[0], g_count[1]);
        Fail("Retail and C input behavior differ");
    }
    ++g_cases;
}
static void Script(int scenario)
{
    memset(g_keys, 0, sizeof(g_keys)); memset(g_joys, 0, sizeof(g_joys)); g_steps = 6;
    g_keys[5] = CONTROL_ESCAPE;
    switch (scenario) {
    case 0: g_keys[0] = CONTROL_ESCAPE; break;
    case 1: g_keys[0] = 'a'; g_keys[1] = 'a'; g_keys[2] = 'b'; break;
    case 2: g_keys[0] = 0x93; break;
    case 3: g_joys[0] = 0x24; break;
    case 4: g_joys[0] = 0x28; break;
    case 5: g_joys[0] = 0x29; break;
    case 6: g_joys[0] = 1; g_joys[1] = 1; g_joys[2] = 2; break;
    case 7: g_keys[2] = 'c'; g_keys[3] = 'd'; break;
    case 8: g_keys[0] = 'a'; g_keys[1] = CONTROL_ESCAPE; break;
    case 9: g_joys[0] = 1; g_keys[1] = CONTROL_ESCAPE; break;
    case 10: g_joys[0] = 1; g_keys[1] = 'z'; g_joys[1] = 2; break;
    case 11: g_keys[0] = 'a'; g_joys[0] = 1; g_keys[1] = 'b'; break;
    }
}
int main(int argc, char **argv)
{
    int i, j, type, kind, fail, axis;
    BYTE imageBindings[40];
    MenuControl copy;
    DWORD positions[] = {0, 14999, 15000, 15001, 44999, 45000, 45001, 65535};
    DWORD povs[] = {0, 1, 8999, 9000, 9001, 17999, 18000, 18001, 26999, 27000, 27001, 0xffff};
    if (argc != 2) Fail("Usage: INPUTPROBE retail.exe");
    g_image = MapRetail(argv[1]);
    memcpy(imageBindings, g_image + 0x65fb8, 40);
    if (memcmp(g_aKeyboardDefaultBindings, g_image + 0x66618, 22) || memcmp(g_aJoystickDefaultBindings, g_image + 0x66630, 22)) Fail("Control presets differ from image");
    for (i = 0; i < 22; ++i) {
        copy = ((MenuControl *)(g_image + 0x65ae0))[i]; copy.pCallback = g_inputControls[i].pCallback;
        if (memcmp(&copy, g_inputControls + i, sizeof(copy))) Fail("Control table differs from image");
        if (i < 9 && g_inputControls[i].pCallback != (void *)BeginControlRebind) Fail("Wrong binding callback");
        if ((i == 9 || i == 10) && g_inputControls[i].pCallback != (void *)ApplyControlDefaults) Fail("Wrong preset callback");
    }
    memcpy(g_controls, g_inputControls, sizeof(g_controls));
    for (i = 0; i < 22; ++i) g_controls[i].hWnd = (HWND)(0x2000 + i);
    for (i = 0; i < 0x200; ++i) sprintf(g_text[i], "L%03x", i);
    for (i = 0; i < 256; ++i) g_abControlByVk[i] = g_image[0xc5d90 + i] = (BYTE)i;
    Import("PeekMessageA", Peek); Import("GetKeyboardState", Keyboard);
    Import("joyGetPosEx", Joystick); Import("joyGetDevCapsA", Capabilities);
    Import("RegOpenKeyExA", OpenKey); Import("RegSetValueExA", SaveKey); Import("RegCloseKey", CloseKey);
    Hook(0x21cf0, RefreshDialogFocus); Hook(0x55e30, sprintf);
    g_enabled = 1; g_caps = JOYCAPS_HASR | JOYCAPS_HASPOV;
    for (g_binding = 0; g_binding < 11; ++g_binding) {
        for (i = 0; i < 256; ++i) {
            for (type = 0; type < 2; ++type) {
                memcpy(g_initial, imageBindings, 40);
                g_initial[g_binding * 2] = type ? 0x29 : 0;
                g_initial[g_binding * 2 + 1] = (BYTE)i;
                g_scenario = i; Check(0);
            }
        }
        for (i = 0; i < 256; ++i) {
            memcpy(g_initial, imageBindings, 40);
            g_initial[g_binding * 2] = (BYTE)i; g_initial[g_binding * 2 + 1] = 0;
            g_scenario = i; Check(0);
        }
        for (i = 0; i < 11; ++i) {
            if (i == g_binding) continue;
            for (type = 0; type < 2; ++type) {
                memcpy(g_initial, imageBindings, 40);
                for (j = 0; j < 11; ++j) {
                    g_initial[j * 2] = type ? (BYTE)(j + 1) : 0;
                    g_initial[j * 2 + 1] = type ? 0 : (BYTE)('A' + j);
                }
                memcpy(g_initial + g_binding * 2, g_initial + i * 2, 2);
                g_scenario = i; Check(1);
            }
        }
    }
    memcpy(g_initial, imageBindings, 40);
    for (g_binding = 0; g_binding < 9; ++g_binding) {
        Check(5); Check(6);
        for (g_scenario = 0; g_scenario < 12; ++g_scenario) {
            Script(g_scenario);
            for (g_regFail = 0; g_regFail < 2; ++g_regFail) {
                Check(2);
                if (g_binding == 2 || g_binding == 3) Check(3);
                Check(4);
            }
        }
    }
    g_binding = 0;
    for (g_regFail = 0; g_regFail < 2; ++g_regFail) {
        for (g_preset = 0x17d; g_preset <= 0x180; ++g_preset) Check(8);
        Check(7);
    }
    for (g_keyFail = 0; g_keyFail < 2; ++g_keyFail) {
        for (i = 0; i < 256; ++i) { g_keys[0] = i; g_steps = 1; Check(9); }
    }
    g_keyFail = 0; g_raw = 1; g_steps = 1;
    for (g_enabled = 0; g_enabled < 2; ++g_enabled) {
        for (type = 0; type < 4; ++type) {
            g_caps = (type & 1 ? JOYCAPS_HASR : 0) | (type & 2 ? JOYCAPS_HASPOV : 0);
            for (fail = 0; fail < 4; ++fail) {
                g_axisFail = fail & 1; g_buttonFail = fail & 2;
                memset(&g_info, 0, sizeof(g_info));
                g_info.dwXpos = g_info.dwYpos = g_info.dwRpos = 30000;
                g_info.dwPOV = 0xffff;
                for (axis = 0; axis < 3; ++axis) {
                    for (i = 0; i < 8; ++i) {
                        g_info.dwXpos = g_info.dwYpos = g_info.dwRpos = 30000;
                        if (axis == 0) g_info.dwXpos = positions[i];
                        if (axis == 1) g_info.dwYpos = positions[i];
                        if (axis == 2) g_info.dwRpos = positions[i];
                        Check(10);
                    }
                }
                g_info.dwXpos = g_info.dwYpos = g_info.dwRpos = 30000;
                for (i = 0; i < 12; ++i) {
                    g_info.dwPOV = povs[i];
                    for (j = 0; j < 34; ++j) {
                        g_info.dwButtons = j < 32 ? 1UL << j : j == 32 ? 0 : 3;
                        for (kind = 10; kind <= 11; ++kind) Check(kind);
                    }
                }
            }
        }
    }
    printf("Input: %d paired retail/C cases passed\n", g_cases);
    return 0;
}
