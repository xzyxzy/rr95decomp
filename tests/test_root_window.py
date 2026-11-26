import hashlib
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, build_environment, msvc400
from forcedlink import run_pinned_link

# For each pinned probe: the symbols LINK leaves unresolved, which link to stubs forcedlink.py generates, then the
# symbols the probe defines ahead of an object's own definition, which link with -force:multiple. A probe not listed
# links as it is. The driver fails if either set changes.
#
# SESSION supplies the mano and quick-chat counts; RESTROOM supplies the graphics count. Their other functions
# and INPUT's cold paths carry the unresolved references, none reached by these cases. The probe's SelectRiderSlot,
# SendRiderPacket and local Restroom/Jukebox counts remain the first definitions.
FORCED_LINKS = {
    'ROOTPROBE.exe': ((
        '@BuildAssetPath@12', '@CharacterToRacerIndex@4', '@CheckNetworkTimeout@4', '@CloseNetworkSocket@4',
        '@DeactivateNetworkRacer@4', '@EncodeHexString@12', '@EndMessageDialog@4', '@FormatNumberedPlayerName@4',
        '@GetBikerName@4', '@GetLocalAddress@8', '@GetNetworkPlayerData@4', '@GetResultScreenArtName@12',
        '@GetScreenArtName@12', '@HandleDialogKeyboard@12', '@HandleRaceCommands@4', '@InitializeNetworkClient@8',
        '@InitializeTextInput@12', '@OpenNetworkSocket@4', '@PoolAlloc@4', '@PoolFree@4', '@ProcessNetworkMessage@20',
        '@ProcessRaceSyncPacket@4', '@ReceiveNetworkPacket@16', '@ReceiveUdpPacket@8',
        '@ReleaseClientRacerAssignments@4', '@ResetAllNetworkClients@8', '@ResetClientConnection@4',
        '@RestoreLostSurface@4', '@RestroomOpenSoundMixDialog@4', '@ScheduleClientClose@4', '@SendBroadcastPacket@8',
        '@SendNetworkDatagram@16', '@SendNetworkMessage@24', '@SendNetworkPacket@12', '@SetPoolArenaEnabled@4',
        '@SetRandomSeed@4', '_CaptureScreen@0', '_CloseBroadcastSocket', '_CloseReceiveSocket',
        '_GetFinishBannerName', '_GetOpenFileNameA@4', '_GetPlayerDisplayName', '_GetPoolArenaEnabled',
        '_GetRandomInt', '_GetSaveFileNameA@4', '_GetSelectedPhonebookName', '_InitializeNetworkLayer',
        '_InitializeRacerSpecs', '_InitiateNetworkConnection', '_LoadUserSaveData', '_ProcessActiveRacers',
        '_ProcessNetworkTransmit', '_ProcessSerialNetwork', '_ResetGlobalNetworkState', '_RosterDialogProc@16',
        '_SaveGameData', '_ShowErrorMessage', '_ShowMessageDialog', '_ShowNetworkSetupDialog',
        '_ShutdownNetworkSockets', '_TeardownTelephonyLine', '__imp__RegCloseKey@4', '__imp__RegOpenKeyExA@20',
        '__imp__RegQueryValueExA@24', '__imp__RegSetValueExA@24', '_g_JoystickCaps', '_g_QuickChatRegistryState',
        '_g_SaveFileDialog', '_g_abBikeSpecDataTable', '_g_abBikeTypeTable', '_g_abClientRaceFinished',
        '_g_abControlByVk', '_g_abLocalPlayer', '_g_abRaceSelection', '_g_abRiderStatsTable', '_g_abSessionRoster',
        '_g_aszControlLabels', '_g_aszResultRowLines', '_g_auMusicMessageIds', '_g_awClientAddressPorts',
        '_g_bAlternateArtwork', '_g_bDialogTimerActive', '_g_bHiRes', '_g_bHiResBikers', '_g_bInset',
        '_g_bNetworkRaceEntered', '_g_bPeerConnected', '_g_bRaceChallengeInProgress', '_g_bRaceOver',
        '_g_bUnsavedChanges', '_g_dwCurrentSongIndex', '_g_dwDialogControlCount', '_g_dwMainThreadId',
        '_g_dwMainWindow', '_g_dwMusicThreadId', '_g_dwSessionCounter', '_g_dwVideoMode', '_g_hInstance',
        '_g_hSplashScrollTextClipRegion', '_g_nChatLogLines', '_g_nDialogCursorDepth', '_g_nMaxRacerCount',
        '_g_nNetworkBikerMode', '_g_nNetworkTrafficEnabled', '_g_nPopupMessageEraseSkips', '_g_nSelectedMusicGroup',
        '_g_pMenuFrontSurface', '_g_pOverlaySurface', '_g_pPlayerRacer', '_g_pPrimarySurface', '_g_pRebindingItem',
        '_g_pSplashScrollStringTable', '_g_pfnLobbyPopupApplySelection', '_g_pfnPopupApply', '_g_szBikerFileExt',
        '_g_szChatInput', '_g_szDuelVideoLabel', '_g_szEmpty', '_g_szFractionText', '_g_szFuturaBoldFile',
        '_g_szFuturaDemiFile', '_g_szFuturaRegularFile', '_g_szGamePath', '_g_szHeightFormatString',
        '_g_szHeightText', '_g_szJessieVideoLabel', '_g_szLocalHostName', '_g_szLocaleDecimalSep',
        '_g_szLocaleMeasurement', '_g_szLocalizedString', '_g_szQuickChatValueName', '_g_szSaveFilePath',
        '_g_szSplashScrollStringBuffer', '_g_szWeightFormat', '_g_szWeightString',
    ), (
        '@CaptureJoystick@8', '@HandleDialogCommand@4', '@PaintDialogWindow@4', '@RefreshDialogFocus@4',
        '@ReleaseJoystick@4', '@RenderDialogItem@8', '@ResetRaceResults@4', '@SelectRiderSlot@4',
        '@SendRiderPacket@4', '@SwitchScreen@4', '_AnimateSplashScreen', '_HandleMusicChangeMessage@12',
        '_g_nJukeboxControlCount', '_g_nRestroomControlCount',
    )),
    'PAUSEPROBE.exe': ((
        '@BuildAssetPath@12', '@FreeLocalizedStrings@8', '@InitializePixelFormatTable@4', '@LoadChatMessages@4',
        '@LoadControlSettings@4', '@LoadLocalizedString@4', '@LoadLocalizedStrings@12', '@LoadMixerSettings@4',
        '@PlayVideoClip@12', '@ReadAssetHeader@8', '@RestoreBackBuffer@8', '@SetControlFont@4',
        '@SetNetworkTimeout@4', '@StartRaceFromCourseSelect@4', '@StopMusicThread@4', '@SwitchScreen@4',
        '_DetectKeyboardLayout', '_DirectDrawCreate@12', '_FindGameCdRoot', '_HandleRaceTransition',
        '_InitializePoolArena', '_InitializeScreenScratchBuffers', '_LoadLocaleFonts', '_LoadLocaleLibrary',
        '_LoadUserSaveData', '_MainDialogProc@16', '_RashInfoWndProc@16', '_RashRootWndProc@16',
        '_RegisterMusicThreadMessages', '_ReleaseLocaleFonts', '_ReleasePoolArena', '_RunGameLoop',
        '_SetupRaceEnvironment', '_ShowErrorMessage', '_ShutdownRaceState', '_ShutdownSubsystems', '_StartTimerEvent',
        '_StopTimerEvent', '__imp__InitCommonControls@0', '__imp__RegCloseKey@4', '__imp__RegEnumKeyExA@32',
        '__imp__RegEnumValueA@32', '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24',
        '__imp__RegSetValueExA@24', '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_bChatState',
        '_g_hAudioSyncSemaphore', '_g_nHorizonHeight', '_g_pDirectDraw', '_g_szGamePath',
    ), ()),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = build_environment()
    out = DECOMP / 'build/root-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    for probe, objects in [('ROOTPROBE', ['INPUT', 'SESSION', 'MENUSCREENS', 'LOCLIB', 'RESTROOM', 'ROOTWINDOWBSS', 'ROOTWINDOWBSS2', 'ROOTWINDOWBSS3', 'DIALDRAWBSS', 'ROOTWINDOWBSS5', 'NETQUEUEINCOMMON3', 'RACERVISCOMMON31']), ('PAUSEPROBE', ['RACEPAUSE', 'GAMEFREE', 'GAMEFREEBSS', 'NETQUEUEINCOMMON3', 'BIKEMOVECOMMON', 'FRAMEPUBLISHCOMMON'])]:
        subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                        '-Fo' + str(out / (probe + '.obj')), str(DECOMP / ('tests/' + probe + '.C'))],
                       cwd=out, env=env, check=True)
        run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                         '-out:' + str(out / (probe + '.exe')), str(out / (probe + '.obj')),
                         *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                         'kernel32.lib', 'user32.lib', 'gdi32.lib', 'winmm.lib', 'libcmt.lib'],
                        FORCED_LINKS, cwd=out, env=env)
        subprocess.run([str(out / (probe + '.exe')), str(retail)], cwd=out, check=True, timeout=180)


if __name__ == '__main__':
    main()
