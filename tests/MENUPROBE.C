#include "RETAIL.H"
#include "../src/MENU.H"

void __fastcall SetGameMode(int);
void __fastcall RefreshDialogFocus(HWND);
int HandleRaceTransition(void);
int __fastcall CheckNetworkTimeout(int);
extern DWORD g_dwModemMode;
DWORD g_adwRxIdleTicks[8];
extern int g_nNetworkTransport;
extern BYTE g_bRaceChallengeInProgress, g_bPlayerFinishOrder;
extern char *g_pRestroomEnableMasks[8];
extern int g_nDialogControlBase;
extern HWND g_ahDlgWindows[DIALOG_WINDOW_COUNT];
extern BYTE g_bRefreshingDialogFocus;
extern MenuControl *g_pFocusedDialogItem;
extern int g_dwDialogControlCount;
extern MenuControl *g_apDialogControls[DIALOG_WINDOW_COUNT];

MenuControl g_restroomControls[RESTROOM_CONTROL_COUNT];
BYTE g_abLocalPlayer[32];
char g_szSaveFilePath[260];
BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;
DWORD g_dwGameMode, g_dwMainThreadId;
DWORD g_dwNetworkIdleTimeoutTicks;
int g_nGameRaceState;
signed char g_bChatState, g_bMiniDash;
BYTE g_bOpponentList;
HWND g_dwMainWindow;

typedef struct Event {
    DWORD dwKind, dwA, dwB, dwC, dwD;
} Event;

static Event g_events[2][128];
static int g_nEvents[2];
static MenuControl g_controls[2][DIALOG_WINDOW_COUNT];
static BYTE *g_pRetail;
static int g_nSide, g_nScenario;
static int g_nRegistryCase;

typedef void (__fastcall *ModeFn)(int);
typedef void (__fastcall *FocusFn)(HWND);
typedef int (__fastcall *TimeoutFn)(int);
typedef int (__cdecl *TransitionFn)(void);

static BYTE Busy(void)
{
    return g_nSide ? g_bRefreshingDialogFocus : g_pRetail[0x96128];
}

static void Record(DWORD dwKind, DWORD dwA, DWORD dwB, DWORD dwC, DWORD dwD)
{
    Event *pEvent;
    if (g_nEvents[g_nSide] == 128) Fail("Menu event trace overflow");
    pEvent = &g_events[g_nSide][g_nEvents[g_nSide]++];
    pEvent->dwKind = dwKind;
    pEvent->dwA = dwA;
    pEvent->dwB = dwB;
    pEvent->dwC = dwC;
    pEvent->dwD = dwD;
}

static DWORD WINAPI CurrentThread(void)
{
    Record(1, Busy(), 0, 0, 0);
    return 0x1234;
}

static BOOL WINAPI Enable(HWND hWnd, BOOL bEnabled)
{
    Record(2, (DWORD)hWnd, bEnabled, Busy(), 0);
    return TRUE;
}

static HWND WINAPI Focus(HWND hWnd)
{
    Record(3, (DWORD)hWnd, Busy(), 0, 0);
    return 0;
}

static BOOL WINAPI Post(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam)
{
    Record(4, (DWORD)hWnd, nMessage, wParam, lParam);
    return TRUE;
}

void __fastcall RenderDialogItem(MenuControl *pControl, MenuControl *pFocused)
{
    Record(5, pControl->dwCtrlId, pFocused ? pFocused->dwCtrlId : 0, Busy(), 0);
    if (g_nScenario == 7 && pControl == &g_controls[g_nSide][0]) {
        if (g_nSide) g_dwDialogControlCount = 2;
        else *(int *)(g_pRetail + 0x96c18) = 2;
    }
    if (g_nScenario == 8 && pControl == &g_controls[g_nSide][0]) {
        if (g_nSide) g_pFocusedDialogItem = &g_controls[1][4];
        else *(MenuControl **)(g_pRetail + 0x961f8) = &g_controls[0][4];
    }
}

static void CompareEvents(void)
{
    if (g_nEvents[0] != g_nEvents[1] ||
        memcmp(g_events[0], g_events[1], g_nEvents[0] * sizeof(Event))) {
        Fail("Retail and C menu call traces differ");
    }
}

static void ResetFocus(int nScenario)
{
    int i, nCount = 6, nBase = 0, nFocused = 0;
    DWORD dwThread = 0x1234;
    g_nScenario = nScenario;
    memset(g_nEvents, 0, sizeof(g_nEvents));
    memset(g_events, 0, sizeof(g_events));
    memset(g_controls, 0, sizeof(g_controls));
    for (i = 0; i < DIALOG_WINDOW_COUNT; ++i) {
        g_controls[0][i].dwCtrlId = 100 + i;
        g_controls[0][i].hWnd = (HWND)(0x1000 + i);
        g_controls[0][i].bEnabled = 1;
        g_controls[0][i].abNav[4] = (BYTE)((i + 1) % DIALOG_WINDOW_COUNT);
        g_ahDlgWindows[i] = g_controls[0][i].hWnd;
        ((HWND *)(g_pRetail + 0x96028))[i] = g_ahDlgWindows[i];
    }
    if (nScenario == 0) dwThread = 0x4321;
    if (nScenario == 1 || nScenario == -1) { nCount = 0; nFocused = -1; }
    if (nScenario == 10) { nCount = -1; nFocused = -1; }
    if (nScenario == 11) nFocused = -1;
    if (nScenario == 4 || nScenario == 6) {
        nBase = nScenario == 6 ? 2 : 0;
        g_controls[0][0].bEnabled = 0;
        g_controls[0][1 + nBase].bEnabled = 0;
        g_controls[0][1 + nBase].abNav[4] = 2;
        g_controls[0][2 + nBase].dwFlags = CONTROL_NO_FOCUS;
        g_controls[0][2 + nBase].abNav[4] = 3;
    }
    if (nScenario == 9) g_controls[0][0].bEnabled = 0xff;
    memcpy(g_controls[1], g_controls[0], sizeof(g_controls[0]));
    for (i = 0; i < DIALOG_WINDOW_COUNT; ++i) {
        g_apDialogControls[i] = &g_controls[1][i];
        ((MenuControl **)(g_pRetail + 0x96c20))[i] = &g_controls[0][i];
    }
    if (nScenario == 5) {
        g_apDialogControls[1] = 0;
        ((MenuControl **)(g_pRetail + 0x96c20))[1] = 0;
    }
    g_pFocusedDialogItem = nFocused < 0 ? 0 : &g_controls[1][nFocused];
    *(MenuControl **)(g_pRetail + 0x961f8) = nFocused < 0 ? 0 : &g_controls[0][nFocused];
    *(DWORD *)(g_pRetail + 0x753f0) = g_dwMainThreadId = dwThread;
    *(HWND *)(g_pRetail + 0x753dc) = g_dwMainWindow = (HWND)0x2000;
    *(int *)(g_pRetail + 0x96c18) = g_dwDialogControlCount = nCount;
    *(int *)(g_pRetail + 0x96020) = g_nDialogControlBase = nBase;
    g_pRetail[0x96128] = g_bRefreshingDialogFocus = 0x7e;
}

static void HookRetail(DWORD dwRva, void *pFunction)
{
    g_pRetail[dwRva] = 0xe9;
    *(DWORD *)(g_pRetail + dwRva + 1) = (DWORD)pFunction - (DWORD)(g_pRetail + dwRva + 5);
    FlushInstructionCache(GetCurrentProcess(), g_pRetail + dwRva, 5);
}

void __fastcall ShutdownAudioOutput(int nRelease)
{
    Record(10, nRelease, 0, 0, 0);
}

void ShutdownRace(void)
{
    Record(11, 0, 0, 0, 0);
}

void __fastcall CaptureJoystick(HWND hWnd, UINT nJoystick)
{
    Record(12, (DWORD)hWnd, nJoystick, 0, 0);
}

void __fastcall CloseDialogSession(int nReset)
{
    Record(13, nReset, 0, 0, 0);
}

void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal)
{
    if (pszName) Fail("Unexpected race-result name");
    Record(14, nRacer, nResult, dwTime, bLocal);
}

static LONG WINAPI OpenKey(HKEY hKey, LPCSTR pszName, DWORD dwOptions, REGSAM access, PHKEY phResult)
{
    if (hKey != HKEY_LOCAL_MACHINE || strcmp(pszName, "SOFTWARE\\Electronic Arts\\RoadRash 95") ||
        dwOptions || access != KEY_ALL_ACCESS) Fail("Incorrect transition registry open");
    Record(15, (DWORD)hKey, access, 0, 0);
    if (g_nRegistryCase == 1) return ERROR_ACCESS_DENIED;
    *phResult = (HKEY)0x11223344;
    return ERROR_SUCCESS;
}

static LONG WINAPI SetValue(HKEY hKey, LPCSTR pszName, DWORD dwReserved, DWORD dwType,
                            const BYTE *pData, DWORD nBytes)
{
    DWORD nField;
    if (hKey != (HKEY)0x11223344 || dwReserved || dwType != REG_BINARY || nBytes != 1) {
        Fail("Incorrect transition registry value");
    }
    if (!strcmp(pszName, "ChatState")) nField = 1;
    else if (!strcmp(pszName, "MiniDash")) nField = 2;
    else if (!strcmp(pszName, "OpponentList")) nField = 3;
    else Fail("Unexpected transition registry value name");
    Record(16, nField, *pData, 0, 0);
    return g_nRegistryCase == 2 ? ERROR_ACCESS_DENIED : ERROR_SUCCESS;
}

static LONG WINAPI CloseKey(HKEY hKey)
{
    if (hKey != (HKEY)0x11223344) Fail("Incorrect transition registry close");
    Record(17, (DWORD)hKey, 0, 0, 0);
    return ERROR_SUCCESS;
}

static int TestTimeouts(void)
{
    DWORD aValues[] = {0, 1, 30, 0x7fffffff, 0x80000000, 0xfffffffe, 0xffffffff};
    TimeoutFn pTimeout = (TimeoutFn)(g_pRetail + 0x3b320);
    int nEnabled, nThreshold, nValue, nClient, nExpected, nCases = 0;
    for (nEnabled = 0; nEnabled < 2; ++nEnabled) {
        *(DWORD *)(g_pRetail + 0x666c8) = g_dwModemMode = nEnabled;
        for (nThreshold = 0; nThreshold < 7; ++nThreshold) {
            *(DWORD *)(g_pRetail + 0x977c8) = g_dwNetworkIdleTimeoutTicks = aValues[nThreshold];
            for (nValue = 0; nValue < 7; ++nValue) {
                for (nClient = 0; nClient < 8; ++nClient) {
                    ((DWORD *)(g_pRetail + 0x97860))[nClient] = g_adwRxIdleTicks[nClient] = aValues[nValue];
                    nExpected = nEnabled && aValues[nThreshold] && aValues[nThreshold] < aValues[nValue];
                    if (pTimeout(nClient) != nExpected || CheckNetworkTimeout(nClient) != nExpected) {
                        Fail("Retail and C timeout result differs");
                    }
                    ++nCases;
                }
            }
        }
    }
    return nCases;
}

static int TestTransitions(void)
{
    TransitionFn pTransition = (TransitionFn)(g_pRetail + 0x16120);
    int anSerial[] = {0, 1, 7};
    int nRegistry, nChallenge, nSerial, nIpx, nTransport, nMode, nState, nTimeout;
    int nOriginal, nCurrent, nCases = 0;

    *(void **)(g_pRetail + 0xca58c) = OpenKey;
    *(void **)(g_pRetail + 0xca598) = SetValue;
    *(void **)(g_pRetail + 0xca594) = CloseKey;
    HookImport("RegOpenKeyExA", OpenKey);
    HookImport("RegSetValueExA", SetValue);
    HookImport("RegCloseKey", CloseKey);
    HookRetail(0x361f0, ShutdownAudioOutput);
    HookRetail(0x42c00, ShutdownRace);
    HookRetail(0x1f430, CaptureJoystick);
    HookRetail(0x31600, CloseDialogSession);
    HookRetail(0x210a0, RecordRaceResult);

    for (nRegistry = 0; nRegistry < 3; ++nRegistry)
    for (nChallenge = 0; nChallenge < 2; ++nChallenge)
    for (nSerial = 0; nSerial < 3; ++nSerial)
    for (nIpx = 0; nIpx < 2; ++nIpx)
    for (nTransport = 0; nTransport < 2; ++nTransport)
    for (nMode = 0; nMode < 4; ++nMode)
    for (nState = -1; nState < 6; ++nState)
    for (nTimeout = 0; nTimeout < 3; ++nTimeout) {
        memset(g_nEvents, 0, sizeof(g_nEvents));
        memset(g_events, 0, sizeof(g_events));
        memset(g_abLocalPlayer, 0xa5, sizeof(g_abLocalPlayer));
        g_abLocalPlayer[0] = 7;
        memcpy(g_pRetail + 0xb8a10, g_abLocalPlayer, sizeof(g_abLocalPlayer));
        g_nRegistryCase = nRegistry;
        g_pRetail[0x74f48] = (BYTE)(g_bChatState = -17);
        g_pRetail[0x67a98] = (BYTE)(g_bMiniDash = 2);
        g_pRetail[0x753a8] = g_bOpponentList = 0x56;
        g_pRetail[0xc5d70] = g_bRaceChallengeInProgress = (BYTE)nChallenge;
        g_pRetail[0xc5d78] = g_bPlayerFinishOrder = 0x34;
        g_pRetail[0xc5af9] = g_bIsNetworkHost = (BYTE)anSerial[nSerial];
        g_pRetail[0xc5b00] = g_bHasJoinedNetwork = nIpx ? 0xff : 0;
        *(DWORD *)(g_pRetail + 0x753b0) = g_dwGameMode = nMode;
        *(int *)(g_pRetail + 0xc5d7c) = g_nGameRaceState = nState;
        *(int *)(g_pRetail + 0x6c4cc) = g_nNetworkTransport = nTransport ? 0x184 : 0;
        *(HWND *)(g_pRetail + 0x753dc) = g_dwMainWindow = (HWND)0x2000;
        *(DWORD *)(g_pRetail + 0x666c8) = g_dwModemMode = 1;
        *(DWORD *)(g_pRetail + 0x977c8) = g_dwNetworkIdleTimeoutTicks = 30;
        ((DWORD *)(g_pRetail + 0x97860))[anSerial[nSerial]] = g_adwRxIdleTicks[anSerial[nSerial]] = 29 + nTimeout;
        g_nSide = 0;
        nOriginal = pTransition();
        g_nSide = 1;
        nCurrent = HandleRaceTransition();
        CompareEvents();
        if (nOriginal != nCurrent || g_pRetail[0xc5d70] != g_bRaceChallengeInProgress ||
            memcmp(g_pRetail + 0xb8a10, g_abLocalPlayer, sizeof(g_abLocalPlayer))) {
            Fail("Retail and C transition state or return differs");
        }
        ++nCases;
    }
    return nCases;
}

int main(int argc, char **argv)
{
    int anModes[] = {-2147483647 - 1, -1, 0, 1, 2, 3, 4, 2147483647};
    BYTE abValues[] = {0, 1, 0xff};
    ModeFn pMode;
    FocusFn pFocus;
    int nMode, nCharacter, nSave, nSerial, nIpx, nCase, nCases = 0;
    int nTimeoutCases, nTransitionCases;
    MenuControl *pOriginalControls;
    HWND hWnd;

    if (argc != 2) Fail("Usage: MENUPROBE retail.exe");
    g_pRetail = MapRetail(argv[1]);
    pMode = (ModeFn)(g_pRetail + 0x44fb0);
    pFocus = (FocusFn)(g_pRetail + 0x21cf0);
    pOriginalControls = (MenuControl *)(g_pRetail + 0x73860);
    *(void **)(g_pRetail + 0xca6b8) = CurrentThread;
    *(void **)(g_pRetail + 0xca87c) = Enable;
    *(void **)(g_pRetail + 0xca868) = Focus;
    *(void **)(g_pRetail + 0xca884) = Post;
    HookRetail(0x1fc90, RenderDialogItem);
    HookImport("GetCurrentThreadId", CurrentThread);
    HookImport("EnableWindow", Enable);
    HookImport("SetFocus", Focus);
    HookImport("PostMessageA", Post);

    for (nMode = 0; nMode < (int)(sizeof(anModes) / sizeof(anModes[0])); ++nMode) {
        for (nCharacter = 0; nCharacter < 3; ++nCharacter) {
            for (nSave = 0; nSave < 2; ++nSave) {
                for (nSerial = 0; nSerial < 3; ++nSerial) {
                    for (nIpx = 0; nIpx < 3; ++nIpx) {
                        ResetFocus(-1);
                        memset(g_restroomControls, 0xa5, sizeof(g_restroomControls));
                        memcpy(pOriginalControls, g_restroomControls, sizeof(g_restroomControls));
                        g_pRetail[0xb8a11] = g_abLocalPlayer[1] = abValues[nCharacter];
                        g_pRetail[0xb8900] = g_szSaveFilePath[0] = nSave ? 'S' : 0;
                        g_pRetail[0xc5af9] = g_bIsNetworkHost = abValues[nSerial];
                        g_pRetail[0xc5b00] = g_bHasJoinedNetwork = abValues[nIpx];
                        g_nSide = 0;
                        pMode(anModes[nMode]);
                        g_nSide = 1;
                        SetGameMode(anModes[nMode]);
                        CompareEvents();
                        if (memcmp(pOriginalControls, g_restroomControls, sizeof(g_restroomControls)) ||
                            *(DWORD *)(g_pRetail + 0x753b0) != g_dwGameMode || g_dwGameMode != (DWORD)anModes[nMode] ||
                            g_pRetail[0x96128] != g_bRefreshingDialogFocus) Fail("Retail and C mode state differs");
                        ++nCases;
                    }
                }
            }
        }
    }
    for (nCase = 0; nCase < 12; ++nCase) {
        ResetFocus(nCase);
        hWnd = nCase == 2 ? (HWND)0x9999 : 0;
        g_nSide = 0;
        pFocus(hWnd);
        g_nSide = 1;
        RefreshDialogFocus(hWnd);
        CompareEvents();
        if (g_pRetail[0x96128] != g_bRefreshingDialogFocus || *(int *)(g_pRetail + 0x96c18) != g_dwDialogControlCount) {
            Fail("Retail and C focus state differs");
        }
        ++nCases;
    }
    nTimeoutCases = TestTimeouts();
    nTransitionCases = TestTransitions();
    printf("PASS: %d paired menu, %d timeout and %d race-transition runs; state, return values and call traces agree\n",
           nCases, nTimeoutCases, nTransitionCases);
    VirtualFree(g_pRetail, 0, MEM_RELEASE);
    return 0;
}
