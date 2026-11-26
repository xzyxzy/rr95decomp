import hashlib
import os
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, msvc400
from forcedlink import run_pinned_link

# For each pinned probe: the symbols LINK leaves unresolved, which link to stubs forcedlink.py generates, then the
# symbols the probe defines ahead of an object's own definition, which link with -force:multiple. A probe not listed
# links as it is. The driver fails if either set changes.
#
# SESSION supplies quick-chat controls; MENU supplies the front-end/result controls, state and selection callbacks.
# Their uncalled functions and table callbacks carry the unresolved references. The probe's CloseDialogSession,
# CreateRiderDataPacket, InitializeDialogState and quick-chat pointer remain the first definitions.
FORCED_LINKS = {
    'FRONTPROBE.exe': ((
        '@CheckNetworkTimeout@4', '@CloseNetworkSocket@4', '@DeactivateNetworkRacer@4', '@DispatchKeyCommand@4',
        '@EncodeHexString@12', '@EndMessageDialog@4', '@FormatFraction@12', '@FormatHeight@4',
        '@FormatNumberedPlayerName@4', '@FormatWeight@4', '@GetBikerName@4', '@GetLocalAddress@8',
        '@GetNetworkPlayerData@4', '@GetResultScreenArtName@12', '@GetSceneName@8', '@GetScreenArtName@12',
        '@HandleDialogKeyboard@12', '@HandleRaceCommands@4', '@InitializeNetworkClient@8', '@LoadLocalizedStrings@12',
        '@OnBigGameModeSelected@4', '@OnThrashModeSelected@4', '@OpenNetworkSocket@4', '@ProcessNetworkMessage@20',
        '@ProcessRaceSyncPacket@4', '@RebindControls@4', '@ReceiveNetworkPacket@16', '@ReceiveUdpPacket@8',
        '@RecordDialogWidthForMode@8', '@ReleaseClientRacerAssignments@4', '@ResetAllNetworkClients@8',
        '@ResetClientConnection@4', '@RestoreBackBuffer@8', '@RestoreLostSurface@4', '@ScheduleClientClose@4',
        '@SelectPlayerLevel@4', '@SendBroadcastPacket@8', '@SendNetworkDatagram@16', '@SendNetworkMessage@24',
        '@SendNetworkPacket@12', '@SetPoolArenaEnabled@4', '@SetRandomSeed@4', '_CaptureScreen@0',
        '_CloseBroadcastSocket', '_CloseReceiveSocket', '_ConfirmSaveBeforeLeaving', '_GetFinishBannerName',
        '_GetPlayerDisplayName', '_GetPoolArenaEnabled', '_GetRandomInt', '_GetSelectedPhonebookName',
        '_InitializeNetworkLayer', '_InitiateNetworkConnection', '_IsMetricUnits', '_PauseGameLoop',
        '_ProcessActiveRacers', '_ProcessNetworkTransmit', '_ProcessSerialNetwork', '_ResetGlobalNetworkState',
        '_RosterDialogProc@16', '_ShowErrorMessage', '_ShowMessageDialog', '_ShowNetworkSetupDialog',
        '_ShutdownNetworkSockets', '_TeardownTelephonyLine', '__imp__CreateFontA@56', '__imp__CreateRectRgn@16',
        '__imp__CreateRectRgnIndirect@4', '__imp__DeleteObject@4', '__imp__GetRegionData@12',
        '__imp__GetTextExtentPoint32A@16', '__imp__SelectObject@8', '__imp__SetBkMode@8', '__imp__SetTextColor@8',
        '__imp__TextOutA@20', '__imp__joyReleaseCapture@4', '__imp__joySetCapture@16', '_g_DialogRedrawRegion',
        '_g_LastCursorScreenPos', '_g_SelectedHostEntry', '_g_abBikeSpecDataTable', '_g_abClientRaceFinished',
        '_g_abJoystickPresent', '_g_abRiderStatsTable', '_g_ahDlgWindows', '_g_apDialogControls',
        '_g_aszResultRowLines', '_g_aszRiderBios', '_g_auMusicMessageIds', '_g_awClientAddressPorts', '_g_bAltHeld',
        '_g_bAlternateArtwork', '_g_bBindingAnyButtonPressed', '_g_bChatState', '_g_bCtrlHeld', '_g_bDemoMode',
        '_g_bDialogTimerActive', '_g_bDirtyScreenFlags', '_g_bHudPanelRestoreDue', '_g_bLoadingFinishedFlags',
        '_g_bMiniDash', '_g_bNetworkRaceEntered', '_g_bOpponentList', '_g_bPeerConnected', '_g_bPopupBoxVisible',
        '_g_bRaceChallengeInProgress', '_g_bRaceMessageIsPinned', '_g_bRaceOver', '_g_bRaceShiftHeld',
        '_g_bRefreshingDialogFocus', '_g_bScreenShiftHeld', '_g_bSkipJoystickButtonsUp', '_g_bSnapshotRequest',
        '_g_bSplashScrollingInProgress', '_g_bTrackPanelRepaintPending', '_g_dwCurrentSongIndex',
        '_g_dwDialogControlCount', '_g_dwFlatPolygonMask', '_g_dwHudWindow', '_g_dwMainThreadId', '_g_dwMainWindow',
        '_g_dwNetPublishBits', '_g_dwSessionCounter', '_g_dwSplashLineFormat', '_g_dwTrackNameWindow',
        '_g_graphicsControls', '_g_hActiveDialog', '_g_hAltTabKeyboardHook', '_g_hFontAltText', '_g_hFontControlText',
        '_g_hFontPopupMessageLarge', '_g_hFontQualifiedStamp', '_g_hFontSchmoozeText', '_g_hInstance',
        '_g_hJoyPressedWindow', '_g_hMousePressedWindow', '_g_hPaintUpdateRegion', '_g_hPopupMessageWindow',
        '_g_hPopupPreviousFocus', '_g_hSplashScrollTextClipRegion', '_g_inputControls', '_g_jukeboxControls',
        '_g_nChatLogLines', '_g_nCountdownRemaining', '_g_nCountdownStart', '_g_nDialogControlBase',
        '_g_nDialogCursorDepth', '_g_nDialogExtent', '_g_nDialogLastControl', '_g_nGameRaceState',
        '_g_nGraphicsControlCount', '_g_nInputControlCount', '_g_nJukeboxControlCount', '_g_nMaxRacerCount',
        '_g_nNetworkBikerMode', '_g_nNetworkTrafficEnabled', '_g_nPopupMessageEraseSkips', '_g_nRestroomControlCount',
        '_g_nSelectedMusicGroup', '_g_nSplashLineFirst', '_g_nSplashScrollY', '_g_nSplashTextTickCount',
        '_g_pBackBuffer', '_g_pFocusedDialogItem', '_g_pFontHeader', '_g_pFontItemBold', '_g_pFontPrimary',
        '_g_pFontShadow', '_g_pFontSmallArial', '_g_pMenuFrontSurface', '_g_pOverlaySurface', '_g_pPlayerRacer',
        '_g_pPrimarySurface', '_g_pSplashScrollStringTable', '_g_pVersionString', '_g_pfnLobbyPopupApplySelection',
        '_g_restroomControls', '_g_szChatDraftText', '_g_szChatInput', '_g_szChatLog', '_g_szDlgMessage',
        '_g_szEmpty', '_g_szHotkeyPrefix', '_g_szHudRaceMessage', '_g_szLocalHostName', '_g_szQuickChatValueName',
        '_g_szSaveFilePath', '_g_szSplashScrollStringBuffer', '_g_szTextInputBuffer', '_g_szTrackDisplayBuf',
    ), (
        '@CloseDialogSession@4', '@CreateRiderDataPacket@8', '@DrawControlHelpText@4', '@DrawDialogMessage@8',
        '@InitializeDialogState@4', '@RefreshDialogFocus@4', '@RestroomGoHome@4', '@TranslateControlId@4',
        '_g_pQuickChatValueName',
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
    out = DECOMP / 'build/frontend-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'FRONTPROBE.obj'), str(DECOMP / 'tests/FRONTPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'FRONTPROBE.exe'), str(out / 'FRONTPROBE.obj')]
                   + [str(DECOMP / 'build' / (obj + '.obj')) for obj in ('MENUSCREENS', 'SESSION')]
                   + ['kernel32.lib', 'user32.lib', 'advapi32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'FRONTPROBE.exe'), str(retail)], cwd=out, check=True, timeout=180)


if __name__ == '__main__':
    main()
