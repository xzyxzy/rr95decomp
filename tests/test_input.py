import hashlib
import os
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, msvc400
from forcedlink import run_pinned_link


# MENU now owns the two joystick helpers. Its other callbacks and initialized
# control-table references are cold in this probe; unexpected calls still fail
# through forcedlink's stubs. Keep the exact unresolved set pinned.
# INPUTPROBE's initialized 0x1234 window-handle fixture precedes GAMEFREE's
# real definition; preserve that existing fixture as the first definition.
FORCED_LINKS = {
    'INPUTPROBE.exe': ((
        '@BuildAssetPath@12', '@CharacterToRacerIndex@4', '@CloseDialogSession@4', '@CreateRiderDataPacket@8',
        '@DispatchKeyCommand@4', '@FormatFraction@12', '@FormatHeight@4', '@FormatWeight@4',
        '@FreeLocalizedStrings@8', '@GetResultScreenArtName@12', '@GetSceneName@8', '@GetScreenArtName@12',
        '@HandleDialogKeyboard@12', '@InitializeDialogState@4', '@InitializePixelFormatTable@4',
        '@LoadChatMessages@4', '@LoadLocalizedString@4', '@LoadLocalizedStrings@12', '@LoadMixerSettings@4',
        '@OnBigGameModeSelected@4', '@OnThrashModeSelected@4', '@PlayVideoClip@12', '@ReadAssetHeader@8',
        '@RecordDialogWidthForMode@8', '@RestoreBackBuffer@8', '@RestoreLostSurface@4', '@SelectRiderSlot@4',
        '@SendRiderPacket@4', '@SendRiderStatusMessage@20', '@SetGameMode@4', '@SetNetworkTimeout@4',
        '@SetPoolArenaEnabled@4', '@StartRaceFromCourseSelect@4', '@StopMusicThread@4', '_CaptureScreen@0',
        '_ConfirmSaveBeforeLeaving', '_DirectDrawCreate@12', '_FindGameCdRoot', '_GetFinishBannerName',
        '_GetPlayerDisplayName', '_GetPoolArenaEnabled', '_HandleRaceTransition', '_HandleRosterFinalize',
        '_InitializePoolArena', '_InitializeRacerSpecs', '_InitializeScreenScratchBuffers', '_IsMetricUnits',
        '_LoadLocaleFonts', '_LoadLocaleLibrary', '_LoadUserSaveData', '_PauseGameLoop',
        '_RegisterMusicThreadMessages', '_ReleaseLocaleFonts', '_ReleasePoolArena', '_RunGameLoop',
        '_SetupRaceEnvironment', '_ShowErrorMessage', '_ShutdownRaceState', '_ShutdownSubsystems', '_StartTimerEvent',
        '_StopTimerEvent', '__imp__CreateFontA@56', '__imp__CreateRectRgn@16', '__imp__CreateRectRgnIndirect@4',
        '__imp__DeleteObject@4', '__imp__GetRegionData@12', '__imp__GetStockObject@4',
        '__imp__GetTextExtentPoint32A@16', '__imp__InitCommonControls@0', '__imp__SelectObject@8',
        '__imp__SetBkMode@8', '__imp__SetTextColor@8', '__imp__TextOutA@20', '_g_DialogRedrawRegion',
        '_g_LastCursorScreenPos', '_g_NetSendLock', '_g_RaceStateCritSec', '_g_RaceSyncLock',
        '_g_aInitialBlankPalette', '_g_abBikeSpecDataTable', '_g_abBikeTypeTable', '_g_abFullBrightPalette',
        '_g_abHalfBrightPalette', '_g_abLocalPlayer', '_g_abNetworkChatControls', '_g_abRaceSelection',
        '_g_abRiderStatsTable', '_g_ahDlgWindows', '_g_apDialogControls', '_g_aszResultRowLines', '_g_aszRiderBios',
        '_g_auMusicMessageIds', '_g_bAltHeld', '_g_bChatState', '_g_bCtrlHeld', '_g_bDirtyScreenFlags',
        '_g_bHudPanelRestoreDue', '_g_bLoadingFinishedFlags', '_g_bMiniDash', '_g_bRaceShiftHeld',
        '_g_bRefreshingDialogFocus', '_g_bScreenSaverWasActive', '_g_bScreenShiftHeld',
        '_g_bTrackPanelRepaintPending', '_g_dwDialogControlCount', '_g_dwFlatPolygonMask', '_g_dwHudWindow',
        '_g_dwPendingNextScreen', '_g_dwTrackNameWindow', '_g_graphicsControls', '_g_hActiveDialog',
        '_g_hAltTabKeyboardHook', '_g_hAudioSyncSemaphore', '_g_hFontAltText', '_g_hFontControlText',
        '_g_hFontPopupMessageLarge', '_g_hFontQualifiedStamp', '_g_hFontSchmoozeText', '_g_hJoyPressedWindow',
        '_g_hMousePressedWindow', '_g_hPaintUpdateRegion', '_g_hPopupMessageWindow', '_g_hPopupPreviousFocus',
        '_g_hSplashScrollTextClipRegion', '_g_jukeboxControls', '_g_manoControls', '_g_nDialogControlBase',
        '_g_nDialogLastControl', '_g_nGameRaceState', '_g_nGraphicsControlCount', '_g_nHorizonHeight',
        '_g_nJukeboxControlCount', '_g_nManoControlCount', '_g_nMaxRacerCount', '_g_nNetworkChatControlCount',
        '_g_nPopupMessageEraseSkips', '_g_nQuickChatControlCount', '_g_nRestroomControlCount', '_g_pDirectDraw',
        '_g_pFocusedDialogItem', '_g_pFontHeader', '_g_pFontItemBold', '_g_pFontPrimary', '_g_pFontShadow',
        '_g_pFontSmallArial', '_g_pPlayerRacer', '_g_pSplashScrollStringTable', '_g_pVersionString',
        '_g_pszLocaleBuffer', '_g_quickChatControls', '_g_restroomControls', '_g_szDynamicText', '_g_szEmpty',
        '_g_szGamePath', '_g_szSaveFilePath', '_g_szSplashScrollStringBuffer', '_g_szTextInputBuffer',
        '_g_szTrackDisplayBuf',
    ), ('@RefreshDialogFocus@4', '_g_dwMainWindow')),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = os.environ.copy()
    env.update(INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/input-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'INPUTPROBE.obj'), str(DECOMP / 'tests/INPUTPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = [str(DECOMP / 'build' / (name + '.obj'))
               for name in ('INPUT', 'GAMEFREE', 'MENUSCREENS', 'DECOMPRESS', 'HUFFMAN', 'IMPLODE', 'RACERSBSS', 'BINDUIBSS', 'NETQUEUEINCOMMON3')]
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'INPUTPROBE.exe'), str(out / 'INPUTPROBE.obj'), *objects,
                     'kernel32.lib', 'user32.lib', 'winmm.lib', 'advapi32.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'INPUTPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
