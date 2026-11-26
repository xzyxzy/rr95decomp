#include "RETAIL.H"
#include "../src/SAVEGAME.H"
#include <stdarg.h>

DWORD g_aSaveFileImage[SAVE_IMAGE_WORDS], g_dwGameMode;
BYTE g_abLocalPlayer[SAVE_STATE_BYTES], g_abBikeSpecDataTable[5160], g_bUnsavedChanges;
BYTE g_bHasJoinedNetwork, g_bIsNetworkHost;
char g_szSaveFilePath[260], g_szGamePath[256];
char g_abRaceSelection[2];
#include "../src/RACESELECT.H"
char **g_pLocaleStrings;
HWND g_dwMainWindow, g_hActiveDialog;

static BYTE *g_retail;
static BOOL (WINAPI *g_pfnWriteFile)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
static BOOL (WINAPI *g_pfnCloseHandle)(HANDLE);
static HANDLE (WINAPI *g_pfnCreateFile)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static HANDLE g_hActualFile = INVALID_HANDLE_VALUE;
static int g_actualIo;
static int g_side, g_case, g_count, g_tests, g_kind;
static int g_choice, g_dialogAccept, g_dialogEmpty, g_createFail, g_writeFail, g_shortWrite;
static int g_depth;
static DWORD g_seed;
static char g_filter[80];
static char *g_strings[0x180];
static MenuControl g_control;
static RECT g_rect;
static struct Snapshot {
    DWORD image[SAVE_IMAGE_WORDS];
    BYTE flags[SAVE_STATE_BYTES];
    char path[260], filter[80];
    OPENFILENAME dialog;
    DWORD dirty, firstUse, mode, parent, result;
    int events[512], count, depth;
} g_results[2];
static int g_events[512];

static DWORD Next(void) { g_seed = g_seed * 1664525UL + 1013904223UL; return g_seed; }
static void Event(int n)
{
    if (g_count == sizeof(g_events) / sizeof(g_events[0])) Fail("Save event trace overflow");
    g_events[g_count++] = n;
}
static void Patch(DWORD address, void *pFunction)
{
    BYTE *p = g_retail + address - 0x400000;
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)pFunction - (DWORD)(p + 5);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void Import(const char *pszName, void *pFunction)
{
    IMAGE_NT_HEADERS *pNt = (IMAGE_NT_HEADERS *)(g_retail + ((IMAGE_DOS_HEADER *)g_retail)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *pDll = (IMAGE_IMPORT_DESCRIPTOR *)(g_retail + pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    DWORD *pNames, *pSlots;
    for (; pDll->Name; ++pDll) {
        pNames = (DWORD *)(g_retail + (DWORD)pDll->OriginalFirstThunk);
        pSlots = (DWORD *)(g_retail + (DWORD)pDll->FirstThunk);
        for (; *pNames; ++pNames, ++pSlots) {
            if (!(*pNames & IMAGE_ORDINAL_FLAG) && !strcmp((char *)(g_retail + *pNames + 2), pszName)) {
                *pSlots = (DWORD)pFunction;
                HookImport(pszName, pFunction);
                return;
            }
        }
    }
    Fail("Save import not found");
}
static char *SavePath(void) { return g_side ? g_szSaveFilePath : (char *)(g_retail + 0xb8900); }
static BYTE *Dirty(void) { return g_side ? &g_bUnsavedChanges : g_retail + 0x753ac; }
static OPENFILENAME *Dialog(void) { return g_side ? &g_SaveFileDialog : (OPENFILENAME *)(g_retail + 0x9e038); }

static HANDLE WINAPI Create(LPCSTR pszPath, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition, DWORD flags, HANDLE templateFile)
{
    if (pszPath != SavePath() || access != GENERIC_WRITE || share || security || disposition != OPEN_ALWAYS ||
        flags != FILE_FLAG_SEQUENTIAL_SCAN || templateFile) Fail("Save CreateFile arguments differ");
    Event(1); Event(pszPath[0]);
    if (g_actualIo) {
        g_hActualFile = g_pfnCreateFile(pszPath, access, share, security, disposition, flags, templateFile);
        return g_hActualFile;
    }
    return g_createFail ? INVALID_HANDLE_VALUE : (HANDLE)0x1234;
}
static BOOL WINAPI Write(HANDLE file, LPCVOID bytes, DWORD size, LPDWORD written, LPOVERLAPPED overlapped)
{
    DWORD *expected = g_side ? g_aSaveFileImage : (DWORD *)(g_retail + 0x97090);
    if (file != (HANDLE)0x1234 && file != g_hActualFile) return g_pfnWriteFile(file, bytes, size, written, overlapped);
    if (bytes != expected || size != sizeof(g_aSaveFileImage) || !written || overlapped)
        Fail("Save WriteFile arguments differ");
    Event(2); Event(size);
    if (g_actualIo) return g_pfnWriteFile(file, bytes, size, written, overlapped);
    *written = g_shortWrite ? 37 : size;
    return !g_writeFail;
}
static BOOL WINAPI Close(HANDLE file)
{
    if (file != (HANDLE)0x1234 && file != g_hActualFile) return g_pfnCloseHandle(file);
    Event(3);
    if (g_actualIo) return g_pfnCloseHandle(file);
    return g_case & 1;
}
static DWORD WINAPI LastError(void) { Event(4); return ERROR_ACCESS_DENIED; }
void __cdecl ShowErrorMessage(const char *pszCaption, const char *pszText, ...)
{
    va_list args;
    const char *path, *error;
    if (pszCaption || pszText != g_strings[SAVE_WRITE_ERROR_TEXT]) Fail("Save error text differs");
    va_start(args, pszText);
    path = va_arg(args, const char *);
    error = va_arg(args, const char *);
    va_end(args);
    if (path != SavePath() || strcmp(error, strerror(ERROR_ACCESS_DENIED))) Fail("Save error substitutions differ");
    Event(5);
}
void PushDialogCursor(void) { Event(6); ++g_depth; }
void PopDialogCursor(void)
{
    Event(7); if (--g_depth < 0) Fail("Unbalanced save cursor");
}
static int WINAPI Message(HWND hWnd, LPCSTR text, LPCSTR caption, UINT flags)
{
    if (hWnd != g_dwMainWindow || caption != g_strings[8]) Fail("Save confirmation owner differs");
    if (text == g_strings[12] && flags == (MB_YESNOCANCEL | MB_ICONQUESTION)) Event(8);
    else if (text == g_strings[0xff] && flags == (MB_OKCANCEL | MB_ICONQUESTION)) Event(9);
    else Fail("Save confirmation flags differ");
    if (g_depth != 1) Fail("Confirmation cursor depth differs");
    return g_choice;
}
static void ValidateDialog(OPENFILENAME *pDialog)
{
    if (pDialog != Dialog() || pDialog->lStructSize != 0x4c || pDialog->hwndOwner != g_dwMainWindow ||
        pDialog->lpstrFile != SavePath() || pDialog->nMaxFile != 0x103 || pDialog->lpstrFilter != g_filter ||
        strcmp(pDialog->lpstrDefExt, "RRS") || strcmp(g_filter, "Road Rash Save Files") ||
        strcmp(g_filter + 21, "*.RRS") || g_filter[27]) {
        fprintf(stderr, "Dialog kind=%d case=%d side=%d size=%lx owner=%p path=%p/%p max=%lx filter=%p/%p ext=%s filter=%s pattern=%s end=%d\n",
                g_kind, g_case, g_side, pDialog->lStructSize, pDialog->hwndOwner, pDialog->lpstrFile, SavePath(),
                pDialog->nMaxFile, pDialog->lpstrFilter, g_filter, pDialog->lpstrDefExt, g_filter, g_filter + 21, g_filter[27]);
        Fail("Save file dialog definition differs");
    }
    if (pDialog->lpfnHook != (g_side ? SaveFileDialogHookProc : (LPOFNHOOKPROC)(g_retail + 0x45290)))
        Fail("Save file dialog hook differs");
}
static BOOL WINAPI OpenDialog(OPENFILENAME *pDialog)
{
    ValidateDialog(pDialog);
    if (pDialog->Flags != (OFN_FILEMUSTEXIST | SAVE_DIALOG_FLAGS)) Fail("Load dialog flags differ");
    Event(10); Event(g_depth);
    strcpy(pDialog->lpstrFile, g_dialogEmpty ? "" : "paired-test.RRS");
    return g_dialogAccept;
}
static BOOL WINAPI SaveDialog(OPENFILENAME *pDialog)
{
    ValidateDialog(pDialog);
    if (pDialog->Flags != (OFN_OVERWRITEPROMPT | SAVE_DIALOG_FLAGS)) Fail("Save dialog flags differ");
    Event(11); Event(g_depth);
    strcpy(pDialog->lpstrFile, g_dialogEmpty ? "" : "paired-test.RRS");
    return g_dialogAccept;
}
static HCURSOR WINAPI CursorLoad(HINSTANCE instance, LPCSTR name)
{
    if (instance || name != IDC_ARROW) Fail("Save cursor resource differs");
    Event(12); return (HCURSOR)0x5678;
}
static HCURSOR WINAPI CursorSet(HCURSOR cursor)
{
    if (cursor != (HCURSOR)0x5678) Fail("Save cursor differs");
    Event(13); return 0;
}
void LoadUserSaveData(void)
{
    Event(14); Event(SavePath()[0]);
    *Dirty() = 0;
}
void __fastcall SetGameMode(int nMode)
{
    Event(15); Event(nMode);
    if (g_side) g_dwGameMode = nMode;
    else *(DWORD *)(g_retail + 0x753b0) = nMode;
}
void __fastcall CloseDialogSession(int nReset) { Event(16); Event(nReset); }
void __fastcall StagePendingScreen(int nSelector, int nScreen)
{
    Event(17); Event(nSelector); Event(nScreen);
    g_control.nNextScreen += 100;
}
DWORD __fastcall AdvanceLevelOrGetModeScreen(MenuControl *pControl)
{
    if (pControl != &g_control) Fail("Done callback argument differs");
    Event(18); return pControl->nNextScreen;
}
static HWND WINAPI Parent(HWND hWnd)
{
    if (hWnd != (HWND)0x4321) Fail("Save hook window differs");
    Event(19); return (HWND)0x8765;
}
static BOOL WINAPI WindowRect(HWND hWnd, LPRECT rect)
{
    if (hWnd != (HWND)0x8765) Fail("Save hook parent differs");
    Event(20); *rect = g_rect; return 1;
}
static BOOL WINAPI WindowMove(HWND hWnd, int x, int y, int width, int height, BOOL repaint)
{
    if (hWnd != (HWND)0x8765 || repaint) Fail("Save hook move flags differ");
    Event(21); Event(x); Event(y); Event(width); Event(height); return 1;
}

static void Reset(void)
{
    int i;
    g_seed = g_case + 1; g_count = g_depth = 0;
    memset(g_events, 0, sizeof(g_events));
    memset(&g_control, 0, sizeof(g_control));
    g_control.nNextScreen = g_case % 36;
    g_dwMainWindow = (HWND)0x123456;
    g_hActiveDialog = (HWND)0x9876;
    g_dwGameMode = g_case % 4;
    g_bUnsavedChanges = (BYTE)((g_case >> 2) & 3);
    g_bHasJoinedNetwork = (BYTE)((g_case >> 4) & 1);
    g_bIsNetworkHost = (BYTE)((g_case >> 5) & 1);
    g_bSaveDialogUsed = (BYTE)((g_case >> 6) & 3);
    g_bSelectedRacerIndex = (char)(g_case % 16);
    strcpy(g_szSaveFilePath, (g_case & 1) ? "prior-test.RRS" : "");
    strcpy(g_szGamePath, "fixture-folder");
    memset(g_filter, 0x61, sizeof(g_filter));
    strcpy(g_filter, "Road Rash Save Files:*.RRS=");
    memset(&g_SaveFileDialog, 0, sizeof(g_SaveFileDialog));
    for (i = 0; i < SAVE_IMAGE_WORDS; ++i) g_aSaveFileImage[i] = Next();
    for (i = 0; i < sizeof(g_abLocalPlayer); ++i) g_abLocalPlayer[i] = (BYTE)Next();
    g_abLocalPlayer[1] = (g_case & 8) ? (BYTE)(1 + g_case % 15) : 0;
    for (i = 0; i < sizeof(g_abBikeSpecDataTable); ++i) g_abBikeSpecDataTable[i] = (BYTE)(Next() >> 24);
    g_choice = g_case % 8;
    g_dialogAccept = (g_case >> 3) & 1;
    g_dialogEmpty = (g_case >> 4) & 1;
    g_createFail = g_case % 7 == 0;
    g_writeFail = g_case % 5 == 0;
    g_shortWrite = (g_case >> 5) & 1;
    g_rect.left = -15; g_rect.top = 20;
    g_rect.right = g_rect.left + 299 + g_case % 700;
    g_rect.bottom = g_rect.top + 199 + g_case % 500;
    *(DWORD *)(g_retail + 0x753b0) = g_dwGameMode;
    g_retail[0x753ac] = g_bUnsavedChanges;
    g_retail[0xc5b00] = g_bHasJoinedNetwork; g_retail[0xc5af9] = g_bIsNetworkHost;
    g_retail[0x735b8] = g_bSaveDialogUsed; g_retail[0x67a6c] = g_bSelectedRacerIndex;
    *(HWND *)(g_retail + 0x753dc) = g_dwMainWindow;
    *(HWND *)(g_retail + 0xba17c) = g_hActiveDialog;
    *(char ***)(g_retail + 0x75378) = g_strings;
    memcpy(g_retail + 0x97090, g_aSaveFileImage, sizeof(g_aSaveFileImage));
    memcpy(g_retail + 0xb8a10, g_abLocalPlayer, sizeof(g_abLocalPlayer));
    memcpy(g_retail + 0xb8900, g_szSaveFilePath, sizeof(g_szSaveFilePath));
    memcpy(g_retail + 0xb7f30, g_szGamePath, sizeof(g_szGamePath));
    memcpy(g_retail + 0xc6b40, g_abBikeSpecDataTable, sizeof(g_abBikeSpecDataTable));
    memset(g_retail + 0x9e038, 0, sizeof(OPENFILENAME));
}
static void Capture(DWORD result)
{
    struct Snapshot *p = &g_results[g_side];
    OPENFILENAME *dialog = Dialog();
    memset(p, 0, sizeof(*p));
    memcpy(p->image, g_side ? (BYTE *)g_aSaveFileImage : g_retail + 0x97090, sizeof(p->image));
    memcpy(p->flags, g_side ? g_abLocalPlayer : g_retail + 0xb8a10, sizeof(p->flags));
    memcpy(p->path, SavePath(), sizeof(p->path));
    memcpy(p->filter, g_filter, sizeof(p->filter));
    p->dialog = *dialog;
    if (p->dialog.lStructSize) {
        if (dialog->lpstrFile != SavePath()) Fail("Save file buffer not retained");
        if (dialog->lpstrInitialDir && dialog->lpstrInitialDir != (g_side ? g_szGamePath : (char *)(g_retail + 0xb7f30)))
            Fail("Save initial directory differs");
        p->dialog.lpstrFile = (LPSTR)1;
        p->dialog.lpstrInitialDir = dialog->lpstrInitialDir ? (LPCSTR)1 : 0;
        p->dialog.lpfnHook = (LPOFNHOOKPROC)1;
        p->dialog.lpstrDefExt = (LPCSTR)1;
    }
    p->dirty = *Dirty();
    p->firstUse = g_side ? g_bSaveDialogUsed : g_retail[0x735b8];
    p->mode = g_side ? g_dwGameMode : *(DWORD *)(g_retail + 0x753b0);
    p->parent = (DWORD)(g_side ? g_hActiveDialog : *(HWND *)(g_retail + 0xba17c));
    p->result = result;
    p->count = g_count; p->depth = g_depth;
    memcpy(p->events, g_events, sizeof(p->events));
}
static void Cases(void)
{
    DWORD result;
    int i;
    for (g_kind = 0; g_kind < 10; ++g_kind) {
        for (g_case = 0; g_case < 4096; ++g_case) {
            for (g_side = 0; g_side < 2; ++g_side) {
                Reset(); result = 0;
                switch (g_kind) {
                case 0:
                    if (g_side) SaveGameData(); else ((void (*)(void))(g_retail + 0x2f000))();
                    break;
                case 1:
                    if (g_side) result = (BYTE)ConfirmSaveBeforeLeaving(); else result = (BYTE)((char (*)(void))(g_retail + 0x450e0))();
                    break;
                case 2:
                    if (g_side) result = RestroomLoadGame(&g_control); else result = ((DWORD (__fastcall *)(MenuControl *))(g_retail + 0x45150))(&g_control);
                    break;
                case 3:
                    if (g_side) result = SaveGameToFile(&g_control); else result = ((DWORD (__fastcall *)(MenuControl *))(g_retail + 0x45310))(&g_control);
                    break;
                case 4:
                    if (g_side) result = SaveCurrentGame(&g_control); else result = ((DWORD (__fastcall *)(MenuControl *))(g_retail + 0x45370))(&g_control);
                    break;
                case 5:
                    if (g_side) result = RestroomGoHome(&g_control); else result = ((DWORD (__fastcall *)(MenuControl *))(g_retail + 0x1f4f0))(&g_control);
                    break;
                case 6:
                    if (g_side) result = ConfirmAndStartRace(&g_control); else result = ((DWORD (__fastcall *)(MenuControl *))(g_retail + 0x45390))(&g_control);
                    break;
                case 7:
                    if (g_side) result = RestroomDone(&g_control); else result = ((DWORD (__fastcall *)(MenuControl *))(g_retail + 0x453c0))(&g_control);
                    break;
                case 8:
                    if (g_side) InitializeSaveFileDialog(g_case); else ((void (__fastcall *)(DWORD))(g_retail + 0x451a0))(g_case);
                    ValidateDialog(Dialog());
                    if (g_case & 1) {
                        Dialog()->nFilterIndex = 7;
                        Dialog()->nFileOffset = 11;
                        Dialog()->nFileExtension = 19;
                        if (g_side) g_bSaveDialogUsed = 1; else g_retail[0x735b8] = 1;
                        if (g_side) InitializeSaveFileDialog(~g_case); else ((void (__fastcall *)(DWORD))(g_retail + 0x451a0))(~g_case);
                    }
                    break;
                case 9:
                    if (g_side) result = SaveFileDialogHookProc((HWND)0x4321, (g_case & 1) ? WM_WINDOWPOSCHANGING : WM_INITDIALOG, 0, 0);
                    else result = ((UINT (CALLBACK *)(HWND, UINT, WPARAM, LPARAM))(g_retail + 0x45290))((HWND)0x4321, (g_case & 1) ? WM_WINDOWPOSCHANGING : WM_INITDIALOG, 0, 0);
                    break;
                }
                Capture(result);
            }
            if (memcmp(g_results, g_results + 1, sizeof(g_results[0]))) {
                for (i = 0; i < sizeof(g_results[0]); ++i) if (((BYTE *)g_results)[i] != ((BYTE *)(g_results + 1))[i]) break;
                fprintf(stderr, "Save kind %d case %d differs at byte %d; events %d/%d\n", g_kind, g_case, i, g_results[0].count, g_results[1].count);
                Fail("Save chain differs");
            }
            ++g_tests;
        }
    }
}
static void FileCases(void)
{
    BYTE bytes[192];
    char path[MAX_PATH];
    HANDLE file;
    DWORD written, size;
    int i;

    for (g_side = 0; g_side < 2; ++g_side) {
        g_case = 3;
        Reset();
        if (!GetTempFileName(".", "rrs", 0, path)) Fail("Cannot create save fixture name");
        file = g_pfnCreateFile(path, GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
        if (file == INVALID_HANDLE_VALUE) Fail("Cannot open save fixture");
        memset(bytes, 0xa7, sizeof(bytes));
        if (!g_pfnWriteFile(file, bytes, sizeof(bytes), &written, 0) || written != sizeof(bytes)) Fail("Cannot seed save fixture");
        g_pfnCloseHandle(file);
        strcpy(SavePath(), path);
        *Dirty() = 1;
        g_actualIo = 1;
        if (g_side) SaveGameData(); else ((void (*)(void))(g_retail + 0x2f000))();
        g_actualIo = 0;
        g_hActualFile = INVALID_HANDLE_VALUE;
        file = g_pfnCreateFile(path, GENERIC_READ, 0, 0, OPEN_EXISTING, 0, 0);
        if (file == INVALID_HANDLE_VALUE) Fail("Cannot reopen saved fixture");
        size = GetFileSize(file, 0);
        if (!ReadFile(file, bytes, sizeof(bytes), &written, 0)) Fail("Cannot read saved fixture");
        g_pfnCloseHandle(file);
        if (!DeleteFile(path)) Fail("Cannot delete save fixture");
        if (size != sizeof(bytes) || written != sizeof(bytes) || *Dirty()) Fail("Saved file extent or dirty flag differs");
        if (memcmp(bytes, g_side ? (BYTE *)g_aSaveFileImage : g_retail + 0x97090, sizeof(g_aSaveFileImage))) Fail("Saved file payload differs");
        for (i = sizeof(g_aSaveFileImage); i < sizeof(bytes); ++i) if (bytes[i] != 0xa7) Fail("Save truncated or changed trailing bytes");
    }
    puts("Save file roundtrips: retail and C preserve trailing bytes and clear the dirty flag");
}

int main(int argc, char **argv)
{
    if (argc != 2) Fail("Usage: SAVEPROBE retail.exe");
    g_retail = MapRetail(argv[1]);
    g_pfnWriteFile = WriteFile;
    g_pfnCloseHandle = CloseHandle;
    g_pfnCreateFile = CreateFile;
    g_pLocaleStrings = g_strings;
    g_strings[8] = "Road Rash"; g_strings[12] = "Save game?"; g_strings[0xff] = "Leave network?";
    g_strings[SAVE_FILTER_TEXT] = g_filter;
    g_strings[SAVE_WRITE_ERROR_TEXT] = "Save failed: %s";
    Patch(0x0041f490, PushDialogCursor); Patch(0x0041f4c0, PopDialogCursor);
    Patch(0x0042f110, LoadUserSaveData); Patch(0x00444fb0, SetGameMode);
    Patch(0x00431600, CloseDialogSession); Patch(0x0041f6b0, StagePendingScreen);
    Patch(0x0041f6d0, AdvanceLevelOrGetModeScreen); Patch(0x00443120, ShowErrorMessage);
    Patch(0x00457b50, strerror);
    Import("CreateFileA", Create); Import("WriteFile", Write); Import("CloseHandle", Close);
    Import("GetLastError", LastError); Import("MessageBoxA", Message);
    Import("GetOpenFileNameA", OpenDialog); Import("GetSaveFileNameA", SaveDialog);
    Import("LoadCursorA", CursorLoad); Import("SetCursor", CursorSet);
    Import("GetParent", Parent); Import("GetWindowRect", WindowRect); Import("MoveWindow", WindowMove);
    Cases();
    FileCases();
    printf("Save, confirmation, and file dialogs: %d paired retail/C cases passed\n", g_tests);
    return 0;
}
