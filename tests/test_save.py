import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys

from test_huffman import DECOMP, EXPECTED_HASH, msvc400
from forcedlink import run_pinned_link

sys.path.insert(0, str(DECOMP / 'tools/filecheck'))
from pecoff import EXTERNAL, FUNCTION_TYPE, Obj

SAVE_CORE_FUNCTIONS = (
    ('@CalculateChecksum@8', 60), ('_SaveGameData', 260), ('_LoadUserSaveData', 342),
)


# For each pinned probe: the symbols LINK leaves unresolved, which link to stubs forcedlink.py generates, then the
# symbols the probe defines ahead of an object's own definition, which link with -force:multiple. A probe not listed
# links as it is. The driver fails if either set changes.
FORCED_LINKS = {
    'SAVEPROBE.exe': ((
        '@BuildAssetPath@12', '@CreateRiderDataPacket@8', '@DispatchKeyCommand@4', '@FormatFraction@12',
        '@FormatHeight@4', '@FormatWeight@4', '@GetResultScreenArtName@12', '@GetSceneName@8', '@GetScreenArtName@12',
        '@HandleDialogKeyboard@12', '@InitControlConfigDialog@4', '@InitializeDialogState@4',
        '@InitializeTextInput@12', '@LoadLocalizedStrings@12', '@PlayVideoClip@12', '@RebindControls@4',
        '@RestoreBackBuffer@8', '@RestoreLostSurface@4', '@RestroomOpenSoundMixDialog@4', '@SelectRiderSlot@4',
        '@SendRiderPacket@4', '@SendRiderStatusMessage@20', '@SetPoolArenaEnabled@4', '_CaptureScreen@0',
        '_GetFinishBannerName', '_GetPlayerDisplayName', '_GetPoolArenaEnabled', '_HandleRosterFinalize',
        '_InitializeRacerSpecs', '_IsMetricUnits', '_PauseGameLoop', '__imp__CreateFontA@56',
        '__imp__CreateRectRgn@16', '__imp__CreateRectRgnIndirect@4', '__imp__DeleteObject@4',
        '__imp__GetRegionData@12', '__imp__GetTextExtentPoint32A@16', '__imp__RegCloseKey@4',
        '__imp__RegOpenKeyExA@20', '__imp__RegSetValueExA@24', '__imp__SelectObject@8', '__imp__SetBkMode@8',
        '__imp__SetTextColor@8', '__imp__TextOutA@20', '__imp__joyReleaseCapture@4', '__imp__joySetCapture@16',
        '__imp__timeKillEvent@4', '__imp__timeSetEvent@20', '_g_DialogRedrawRegion', '_g_LastCursorScreenPos',
        '_g_aFadePalette', '_g_abBikeTypeTable', '_g_abHalfBrightPalette', '_g_abJoystickPresent',
        '_g_abNetworkChatControls', '_g_abRiderStatsTable', '_g_ahDlgWindows', '_g_apDialogControls',
        '_g_aszResultRowLines', '_g_aszRiderBios', '_g_auMusicMessageIds', '_g_bAltHeld', '_g_bAlternateArtwork',
        '_g_bBindingAnyButtonPressed', '_g_bChatState', '_g_bCtrlHeld', '_g_bDemoMode', '_g_bDirtyScreenFlags',
        '_g_bHiRes', '_g_bHiResBikers', '_g_bHudPanelRestoreDue', '_g_bInset', '_g_bLoadingFinishedFlags',
        '_g_bMiniDash', '_g_bOpponentList', '_g_bPopupBoxVisible', '_g_bRaceMessageIsPinned', '_g_bRaceShiftHeld',
        '_g_bRefreshingDialogFocus', '_g_bScreenShiftHeld', '_g_bSkipJoystickButtonsUp', '_g_bSnapshotRequest',
        '_g_bSplashScrollingInProgress', '_g_bTrackPanelRepaintPending', '_g_dwCurrentSongIndex',
        '_g_dwDialogControlCount', '_g_dwFlatPolygonMask', '_g_dwHudWindow', '_g_dwMainThreadId',
        '_g_dwMusicThreadId', '_g_dwPendingNextScreen', '_g_dwSplashLineFormat', '_g_dwTrackNameWindow',
        '_g_dwVideoMode', '_g_hAltTabKeyboardHook', '_g_hFontAltText', '_g_hFontControlText',
        '_g_hFontPopupMessageLarge', '_g_hFontQualifiedStamp', '_g_hFontSchmoozeText', '_g_hInstance',
        '_g_hJoyPressedWindow', '_g_hMousePressedWindow', '_g_hPaintUpdateRegion', '_g_hPopupMessageWindow',
        '_g_hPopupPreviousFocus', '_g_hSplashScrollTextClipRegion', '_g_inputControls', '_g_manoControls',
        '_g_nCountdownRemaining', '_g_nCountdownStart', '_g_nDialogControlBase', '_g_nDialogCursorDepth',
        '_g_nDialogExtent', '_g_nDialogLastControl', '_g_nGameRaceState', '_g_nInputControlCount',
        '_g_nManoControlCount', '_g_nMaxRacerCount', '_g_nNetworkChatControlCount', '_g_nPaletteFadeStepsLeft',
        '_g_nPopupMessageEraseSkips', '_g_nQuickChatControlCount', '_g_nSelectedMusicGroup', '_g_nSplashLineFirst',
        '_g_nSplashScrollY', '_g_nSplashTextTickCount', '_g_pBackBuffer', '_g_pFocusedDialogItem', '_g_pFontHeader',
        '_g_pFontItemBold', '_g_pFontPrimary', '_g_pFontShadow', '_g_pFontSmallArial', '_g_pMenuFrontSurface',
        '_g_pOverlaySurface', '_g_pPlayerRacer', '_g_pPrimarySurface', '_g_pScreenPalette',
        '_g_pSplashScrollStringTable', '_g_pVersionString', '_g_pfnPopupApply', '_g_quickChatControls',
        '_g_szBikerFileExt', '_g_szChatDraftText', '_g_szChatLog', '_g_szDebugMsgBuffer', '_g_szDlgMessage',
        '_g_szDynamicText', '_g_szEmpty', '_g_szHotkeyPrefix', '_g_szHudRaceMessage', '_g_szJessieVideoLabel',
        '_g_szSplashScrollStringBuffer', '_g_szTextInputBuffer', '_g_szTrackDisplayBuf',
    ), (
        '@AdvanceLevelOrGetModeScreen@4', '@SetGameMode@4', '@StagePendingScreen@8', '_LoadUserSaveData',
        '_PopDialogCursor', '_PushDialogCursor',
    )),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = dict(os.environ, INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/save-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    obj = Obj(DECOMP / 'build/SAVELOAD.obj')
    functions = tuple((s.name, obj.sections[s.section - 1].size) for s in obj.symbols
                      if s.storage == EXTERNAL and s.type == FUNCTION_TYPE and s.section > 0)
    assert functions == SAVE_CORE_FUNCTIONS, 'SAVELOAD native function inventory or extents changed'
    assert not any(s.name == '.data' and s.raw for s in obj.sections), 'SAVELOAD absorbed initialized data'
    print('PASS: checksum and both file-I/O bodies in SAVELOAD; dialog/storage owners remain separate.', flush=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'SAVEPROBE.obj'), str(DECOMP / 'tests/SAVEPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'SAVEPROBE.exe'), str(out / 'SAVEPROBE.obj')]
                    + [str(DECOMP / 'build' / (name + '.obj')) for name in ['SAVELOAD', 'RESTROOM', 'MENUSCREENS', 'RACEFADE', 'SAVELOADBSS', 'RESTROOMBSS']]
                    + ['kernel32.lib', 'user32.lib', 'comdlg32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'SAVEPROBE.exe'), str(retail)], cwd=out, check=True, timeout=180)


if __name__ == '__main__':
    main()
