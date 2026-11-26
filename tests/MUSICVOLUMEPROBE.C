#include "RETAIL.H"
#include <mmsystem.h>

#define POISON 0x0badf00d

extern LONG g_alMusicVolumeCurve[];
extern DWORD g_bMusicMixerRunning;
extern void *g_pMusicBuffer;
extern BYTE g_MusicStream[72];
int StartMusicStream(void);
void __fastcall ApplyMusicSliders(HWND hDlg);
void UpdateMusicVolume(void);

DWORD g_aMixerRows[7][6];
HWND g_dwMainWindow;
BYTE g_nDialogCursorDepth;
int g_dwCurrentSongIndex;
DWORD g_dwMusicThreadId;
HANDLE g_hMusicStreamThread, g_hAudioSyncSemaphore;
UINT g_auMusicMessageIds[10];
IUnknown *g_pDirectSound;
void ShutdownDirectSoundDevice(void) { Fail("Unexpected device shutdown"); }
char *__fastcall BuildAssetPath(const char *pszDir, const char *pszName, const char *pszExt) { Fail("Unexpected song path"); return 0; }
int __fastcall OpenWaveFile(char *pszFile, HMMIO *phmmio, WAVEFORMATEX **ppwfx, MMCKINFO *pck) { Fail("Unexpected song open"); return 0; }
int __fastcall StartWaveDataRead(HMMIO *phmmio, MMCKINFO *pck, MMCKINFO *pckRiff) { Fail("Unexpected song read"); return 0; }
int __fastcall ReadWaveFile(HMMIO hmmio, UINT cb, BYTE *pb, MMCKINFO *pck, UINT *pcb) { Fail("Unexpected song read"); return 0; }
int __fastcall CloseWaveFile(HMMIO *phmmio, WAVEFORMATEX **ppwfx) { Fail("Unexpected song close"); return 0; }

static BYTE *g_retail;
static void *g_vtable[20];
static void **g_buffer = g_vtable;
static LONG g_lVolume;
static int g_nVolumeCalls, g_nSongPosition;

static HRESULT WINAPI SetVolume(void *pBuffer, LONG lVolume) { g_lVolume = lVolume; ++g_nVolumeCalls; return 0; }
static HRESULT WINAPI SetPosition(void *pBuffer, DWORD dwPosition) { return 0; }
static HRESULT WINAPI Play(void *pBuffer, DWORD dwReserved, DWORD dwPriority, DWORD dwFlags) { return 1; }
static HWND WINAPI Item(HWND hDlg, int nId) { return (HWND)nId; }
static LRESULT WINAPI Send(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg != WM_USER) Fail("Unexpected slider message");
    if ((int)hWnd == 3008) return g_nSongPosition;
    if ((int)hWnd == 3003) return 0;
    Fail("Unexpected slider");
    return 0;
}

static LONG Volume(int nPath, int nLevel)
{
    memset(g_aMixerRows, 0, sizeof(g_aMixerRows));
    g_aMixerRows[0][4] = 100;
    g_aMixerRows[1][4] = nLevel;
    g_bMusicMixerRunning = 1;
    g_nSongPosition = 100 - nLevel;
    g_nVolumeCalls = 0;
    if (nPath == 0) UpdateMusicVolume();
    else if (nPath == 1) ApplyMusicSliders((HWND)1);
    else if (StartMusicStream() != 1) Fail("StartMusicStream ignored the failed Play");
    if (g_nVolumeCalls != 1) Fail("The volume path did not set the volume once");
    return g_lVolume;
}

int main(int argc, char **argv)
{
    static const char *names[3] = {"UpdateMusicVolume", "ApplyMusicSliders", "StartMusicStream"};
    LONG *pBefore = g_alMusicVolumeCurve - 1;
    LONG lSaved;
    int nPath, nLevel;
    if (argc != 2) Fail("Usage: MUSICVOLUMEPROBE retail.exe");
    g_retail = MapRetail(argv[1]);
    HookImport("GetDlgItem", Item);
    HookImport("SendMessageA", Send);
    g_vtable[12] = Play;
    g_vtable[13] = SetPosition;
    g_vtable[15] = SetVolume;
    g_pMusicBuffer = &g_buffer;
    *(void **)(g_MusicStream + 0x30) = &g_buffer;
    if (*(LONG *)(g_retail + 0x636ec)) Fail("Retail's word before the curve is not zero");

    for (nPath = 0; nPath < 3; ++nPath)
        for (nLevel = 0; nLevel < 100; ++nLevel) {
            LONG lRetail = -*(LONG *)(g_retail + 0x638ec + 4 * ((nLevel << 7) / -100));
            if (Volume(nPath, nLevel) != lRetail) {
                fprintf(stderr, "%s level %d: %ld, retail %ld\n", names[nPath], nLevel, g_lVolume, lRetail);
                Fail("Music volume differs from retail's curve");
            }
        }

    lSaved = *pBefore;
    *pBefore = POISON;
    for (nPath = 0; nPath < 3; ++nPath) {
        for (nLevel = 0; nLevel < 100; ++nLevel)
            if (Volume(nPath, nLevel) == -POISON) Fail("A level below 100 read the word before the curve");
        if (Volume(nPath, 100) != -POISON) {
            *pBefore = lSaved;
            fprintf(stderr, "%s level 100: %ld, poison %ld\n", names[nPath], g_lVolume, -(LONG)POISON);
            Fail("Volume 100 did not read the word before the curve");
        }
    }
    *pBefore = lSaved;
    if (*pBefore != lSaved) Fail("The word before the curve was not restored");
    for (nPath = 0; nPath < 3; ++nPath)
        if (Volume(nPath, 100) != -lSaved) Fail("Volume 100 no longer reads the restored word");

    printf("music volume: levels 0..99 match retail's curve on 3 paths; level 100 read the poisoned word before it\n");
    return 0;
}
