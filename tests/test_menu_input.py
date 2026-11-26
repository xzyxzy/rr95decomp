import hashlib
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, build_environment, msvc400
from forcedlink import run_pinned_link, read_object

# For each pinned probe: the symbols LINK leaves unresolved, which link to stubs forcedlink.py generates, then the
# symbols the probe defines ahead of an object's own definition, which link with -force:multiple. A probe not listed
# links as it is. The driver fails if either set changes.
#
# SESSION, the lobby and session unit, supplies the chat popup; TAPIKEY supplies the TAPI registry value name
# together with the line-device helpers that share its object, and TAPISESSION the TAPI application name together with
# the answer setup and telephony state that share its object. Every unresolved symbol is referenced only by those objects' other
# functions and control tables, none of which the probe's cases reach. The probe's own AppendChatLog and
# RouteNetworkMessage are the first definitions.
FORCED_LINKS = {
    'MENUINPUTPROBE.exe': ((
        '@BuildAssetPath@12', '@CharacterToRacerIndex@4', '@CheckNetworkTimeout@4', '@CloseNetworkSocket@4',
        '@CreateDirectConnection@4', '@CreateSerialConnection@4', '@DeactivateNetworkRacer@4',
        '@DispatchKeyCommand@4', '@EncodeHexString@12', '@EndMessageDialog@4', '@FormatNumberedPlayerName@4',
        '@GetLocalAddress@8', '@GetNetworkPlayerData@4', '@HandleRaceCommands@4', '@InitializeNetworkClient@8',
        '@LoadMixerSettings@4', '@OnBigGameModeSelected@4', '@OnThrashModeSelected@4', '@OpenNetworkSocket@4',
        '@PlayVideoClip@12', '@PoolAlloc@4', '@PoolFree@4', '@ProcessNetworkMessage@20', '@ProcessRaceSyncPacket@4',
        '@ReadAssetHeader@8', '@ReceiveNetworkPacket@16', '@ReceiveUdpPacket@8', '@RecordDialogWidthForMode@8',
        '@ReleaseClientRacerAssignments@4', '@ReservePoolScratch@4', '@ResetAllNetworkClients@8',
        '@ResetClientConnection@4', '@ScheduleClientClose@4', '@SelectPlayerLevel@4', '@SendBroadcastPacket@8',
        '@SendNetworkDatagram@16', '@SendNetworkMessage@24', '@SendNetworkPacket@12', '@SetGameMode@4',
        '@SetNetworkTimeout@4', '@SetPoolArenaEnabled@4', '@SetRandomSeed@4', '@StartRaceFromCourseSelect@4',
        '@StopMusicThread@4', '@jpeg_create_decompress@4', '@jpeg_destroy_decompress@4', '@jpeg_finish_decompress@4',
        '@jpeg_read_header@8', '@jpeg_read_scanlines@12', '@jpeg_start_decompress@4', '@jpeg_std_error@4',
        '@jpeg_stdio_src@8', '_CloseBroadcastSocket', '_CloseReceiveSocket', '_CloseSerialConnection',
        '_ConfirmSaveBeforeLeaving', '_DirectDrawCreate@12', '_FindGameCdRoot', '_GetFinishBannerName',
        '_GetPlayerDisplayName', '_GetPoolArenaEnabled', '_GetRandomInt', '_HandleRaceTransition',
        '_InitializeNetworkLayer', '_InitializePoolArena', '_InitializeRacerSpecs', '_LoadDashBackground',
        '_LoadUserSaveData', '_PauseGameLoop', '_ProcessActiveRacers', '_ProcessNetworkTransmit',
        '_ProcessSerialNetwork', '_RegisterMusicThreadMessages', '_ReleasePoolArena', '_ResetGlobalNetworkState',
        '_RestorePoolScratchMark', '_RosterDialogProc@16', '_RunGameLoop', '_SetupRaceEnvironment',
        '_ShowMessageDialog', '_ShutdownNetworkSockets', '_ShutdownRaceState', '_StartTimerEvent', '_StopTimerEvent',
        '__imp__InitCommonControls@0', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8',
        '__imp__joyReleaseCapture@4', '__imp__joySetCapture@16', '_g_CurrentPhonebookEntry', '_g_DialogRedrawRegion',
        '_g_JoystickCaps', '_g_NetSendLock', '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_ScreenImageCache',
        '_g_SelectedHostEntry', '_g_aInitialBlankPalette', '_g_abBikeSpecDataTable', '_g_abBikeTypeTable',
        '_g_abControlByVk', '_g_abFullBrightPalette', '_g_abHalfBrightPalette', '_g_abLineDeviceRetired',
        '_g_abRaceSelection', '_g_abRiderStatsTable', '_g_aszControlLabels', '_g_aszResultRowLines',
        '_g_auMusicMessageIds', '_g_bAltHeld', '_g_bChatState', '_g_bCtrlHeld', '_g_bDirtyScreenFlags',
        '_g_bHudPanelRestoreDue', '_g_bMiniDash', '_g_bRaceChallengeInProgress', '_g_bRaceMessageIsPinned',
        '_g_bRefreshingDialogFocus', '_g_bScreenSaverWasActive', '_g_bSkipJoystickButtonsUp', '_g_bSnapshotRequest',
        '_g_bSplashScrollingInProgress', '_g_dwFlatPolygonMask', '_g_dwHudWindow', '_g_dwLineDevConfigSize',
        '_g_dwNetPublishBits', '_g_dwPendingNextScreen', '_g_dwSplashLineFormat', '_g_dwTrackNameWindow',
        '_g_graphicsControls', '_g_hActiveDialog', '_g_hAltTabKeyboardHook', '_g_hAudioSyncSemaphore',
        '_g_hFontPopupMessageLarge', '_g_hFontSchmoozeText', '_g_hJoyPressedWindow', '_g_hPaintUpdateRegion',
        '_g_hPopupMessageWindow', '_g_hSplashScrollTextClipRegion', '_g_hTapiInstance', '_g_jukeboxControls',
        '_g_nAwaitedLineRequest', '_g_nCallStateChanged', '_g_nCallStateWaitDone', '_g_nDialogExtent',
        '_g_nGameRaceState', '_g_nGraphicsControlCount', '_g_nHorizonHeight', '_g_nJukeboxControlCount',
        '_g_nLineReplyReceived', '_g_nLineReplyWaitDone', '_g_nLineRequestResult', '_g_nMaxRacerCount',
        '_g_nNetworkBikerMode', '_g_nNetworkTrafficEnabled', '_g_nPopupMessageEraseSkips', '_g_nRestroomControlCount',
        '_g_nSplashLineFirst', '_g_nSplashScrollY', '_g_nSplashTextTickCount', '_g_pBackupBuffer', '_g_pDirectDraw',
        '_g_pFontHeader', '_g_pFontItemBold', '_g_pFontPrimary', '_g_pFontShadow', '_g_pPhonebookHead',
        '_g_pPlayerRacer', '_g_pRebindingItem', '_g_pSplashScrollStringTable', '_g_pszLocaleBuffer',
        '_g_restroomControls', '_g_szChatDraftText', '_g_szChatLog', '_g_szDebugMsgBuffer', '_g_szDlgMessage',
        '_g_szDynamicText', '_g_szFractionText', '_g_szFuturaBoldFile', '_g_szFuturaDemiFile',
        '_g_szFuturaRegularFile', '_g_szGamePath', '_g_szHeightFormatString', '_g_szHeightText',
        '_g_szHudRaceMessage', '_g_szLocalHostName', '_g_szLocaleDecimalSep', '_g_szLocaleMeasurement',
        '_g_szLocalizedString', '_g_szQuickChatValueName', '_g_szSaveFilePath', '_g_szSplashScrollStringBuffer',
        '_g_szTrackDisplayBuf', '_g_szWeightFormat', '_g_szWeightString', '_lineAnswer@12', '_lineClose@4',
        '_lineDeallocateCall@4', '_lineDial@12', '_lineDrop@12', '_lineGetAddressCaps@24', '_lineGetAddressStatus@12',
        '_lineGetCallStatus@8', '_lineGetCountry@12', '_lineGetDevCaps@20', '_lineGetID@24', '_lineGetIcon@12',
        '_lineGetTranslateCaps@12', '_lineInitialize@20', '_lineMakeCall@20', '_lineNegotiateAPIVersion@24',
        '_lineOpen@36', '_lineSetCurrentLocation@8', '_lineSetDevConfig@16', '_lineSetStatusMessages@12',
        '_lineShutdown@4', '_lineTranslateAddress@28', '_lineTranslateDialog@20',
    ), (
        '@RefreshDialogFocus@4', '@RenderDialogItem@8', '@RestoreBackBuffer@8', '@RouteNetworkMessage@16',
        '@SwitchScreen@4', '_AppendChatLog', '_CaptureScreen@0', '_PopDialogCursor', '_PushDialogCursor',
        '_RefreshDialogMessage', '_ResetDialogFocus', '_rand',
    )),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = build_environment()
    out = DECOMP / 'build/menu-input-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    for name, expected in (
        ('MENUSCREENS', {'_MainDialogProc@16': 2600, '@HandleDialogCommand@4': 26, '@SetControlFont@4': 20,
                      '_IsRaceActive': 20, '_KeyboardHookProc@12': 62, '_RashRootWndProc@16': 3537,
                      '_HandleMusicChangeMessage@12': 186, '@ShowSplashScreen@4': 160, '@CloseSplashScreen@4': 79,
                      '_AnimateSplashScreen': 268, '@DrawSplashText@16': 415}),
    ):
        obj = read_object(str(DECOMP / ('build/' + name + '.obj')))
        functions = {s.name: obj.sections[s.section - 1].size for s in obj.symbols
                     if s.storage == 2 and s.section > 0 and s.type == 32}
        assert {k: functions.get(k) for k in expected} == expected, name + ' dialog-procedure extents changed'
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'MENUINPUTPROBE.obj'), str(DECOMP / 'tests/MENUINPUTPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['TEXTINPUT', 'SESSION', 'SCREENIMAGE', 'TAPIKEY', 'TAPISESSION', 'INPUT', 'LOCLIB', 'GAMEFREE', 'VERSIONSTR', 'MENUSCREENS', 'TEXTINPUTBSS', 'TEXTINPUTBSS2', 'SCREENARTBSS', 'SCREENARTBSS2', 'ROOTWINDOWBSS4', 'ROOTWINDOWBSS5', 'NETMSGBSS']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'MENUINPUTPROBE.exe'), str(out / 'MENUINPUTPROBE.obj'),
                    *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                    'kernel32.lib', 'user32.lib', 'gdi32.lib', 'advapi32.lib', 'libcmt.lib'],
                   FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'MENUINPUTPROBE.exe'), str(retail)], cwd=out, check=True, timeout=90)


if __name__ == '__main__':
    main()
