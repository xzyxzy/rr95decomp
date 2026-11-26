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
FORCED_LINKS = {
    'MENUPROBE.exe': ((
        '@BuildAssetPath@12', '@BuildNetworkPacket@4', '@CharacterToRacerIndex@4', '@ClearNetworkFlag@4',
        '@CloseNetworkSocket@4', '@ConfirmPacketReceive@8', '@CreateDirectConnection@4', '@CreatePhonebookEntry@12',
        '@CreateSerialConnection@4', '@DeactivateNetworkRacer@4', '@DeletePhonebookEntry@8', '@DispatchKeyCommand@4',
        '@EncodeHexString@12', '@EndMessageDialog@4', '@EnumerateLocations@16', '@FindPhonebookEntry@4',
        '@FormatFraction@12', '@FormatHeight@4', '@FormatNumberedPlayerName@4', '@FormatWeight@4', '@GetBikerName@4',
        '@GetLocalAddress@8', '@GetNetworkPlayerData@4', '@GetResultScreenArtName@12', '@GetSceneName@8',
        '@GetScreenArtName@12', '@HandleDialogKeyboard@12', '@HandleGameplayFrame@8', '@HandlePacketHandshake@8',
        '@HandleRaceCommands@4', '@InitializeNetworkClient@8', '@InitializeNetworkInfo@8', '@InitializeTextInput@12',
        '@LoadHorizonBitmap@4', '@LoadHudBitmap@4', '@LoadLocalizedStrings@12', '@LoadMeterBitmap@4',
        '@LoadPhonebookRegistry@4', '@OpenNetworkSocket@4', '@PlayVideoClip@12', '@PopulateLineDeviceList@4',
        '@ProcessGameFrame@4', '@ProcessNetworkMessage@20', '@ProcessNetworkPacket@8', '@ProcessRaceSyncPacket@4',
        '@ReadNetworkSocket@12', '@ReceiveNetworkPacket@16', '@ReceiveUdpPacket@8',
        '@ReleaseClientRacerAssignments@4', '@ResetNetworkClient@4', '@RestoreBackBuffer@8', '@RestoreLostSurface@4',
        '@RestroomOpenSoundMixDialog@4', '@RunPaletteFade@4', '@SavePhonebookEntry@4', '@SendBroadcastPacket@8',
        '@SendNetworkData@12', '@SendNetworkDatagram@16', '@SendNetworkMessage@24', '@SendNetworkStatus@4',
        '@SendPriorityPacket@4', '@SetPoolArenaEnabled@4', '@SetRandomSeed@4', '@ShutdownNetworkClient@4',
        '@StepRaceFrame@4', '@StopMusicThread@4', '@TranslatePhoneNumber@4', '@UpdateRedialFields@8',
        '@ValidateLineDevice@4', '_AnimatePaletteFade@20', '_AnimatePaletteFadeOut@20', '_CaptureScreen@0',
        '_CloseBroadcastSocket', '_CloseReceiveSocket', '_CloseSerialConnection', '_DAT_004977cc',
        '_FreeNetworkPacketPool', '_FreePhonebookEntries', '_GetFinishBannerName', '_GetOpenFileNameA@4',
        '_GetPlayerDisplayName', '_GetPoolArenaEnabled', '_GetRandomInt', '_GetSaveFileNameA@4',
        '_InitializeGameTimer', '_InitializeNetworkLayer', '_InitializeRaceAudio', '_InitializeRacerSpecs',
        '_IsMetricUnits', '_LoadRace', '_LoadUserSaveData', '_PauseGameLoop', '_PhonebookDialogProc@16',
        '_ProcessActiveRacers', '_RenderGameScreen', '_RosterDialogProc@16', '_SaveGameData', '_ShowErrorMessage',
        '_ShowMessageDialog', '_ShutdownNetworkSockets', '__imp__CreateFontA@56', '__imp__CreateRectRgn@16',
        '__imp__CreateRectRgnIndirect@4', '__imp__DeleteObject@4', '__imp__GetRegionData@12',
        '__imp__GetTextExtentPoint32A@16', '__imp__SelectObject@8', '__imp__SetBkMode@8', '__imp__SetTextColor@8',
        '__imp__TextOutA@20', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '__imp__joyReleaseCapture@4',
        '__imp__joySetCapture@16', '__imp__timeKillEvent@4', '__imp__timeSetEvent@20', '_g_CurrentPhonebookEntry',
        '_g_DialogRedrawRegion', '_g_JoystickCaps', '_g_SaveFileDialog', '_g_SelectedHostEntry', '_g_aBlackPalette',
        '_g_abBikeSpecDataTable', '_g_abBikeTypeTable', '_g_abClientCloseScheduled', '_g_abHalfBrightPalette',
        '_g_abLineDeviceRetired', '_g_abRaceSelection', '_g_abResendTicks', '_g_abRiderStatsTable', '_g_adwLinkState',
        '_g_adwRxFrameCounts', '_g_adwSendMsgActive', '_g_adwSerialReceiveStage', '_g_adwTxIdleTicks',
        '_g_aszControlLabels', '_g_bAltHeld', '_g_bAlternateArtwork', '_g_bBindingAnyButtonPressed', '_g_bDemoMode',
        '_g_bHiRes', '_g_bHiResBikers', '_g_bInset', '_g_bLinkLatencyFrames', '_g_bNetTick', '_g_bPopupBoxVisible',
        '_g_bRaceMessageIsPinned', '_g_bRaceOver', '_g_bSkipJoystickButtonsUp', '_g_bSkipRaceFades',
        '_g_bSnapshotRequest', '_g_bSplashScrollingInProgress', '_g_bSuppressFramesCatchUp', '_g_bTapiRxPacketType',
        '_g_bUnsavedChanges', '_g_dwCurrentSongIndex', '_g_dwFlatPolygonMask', '_g_dwLineDevConfigSize',
        '_g_dwMusicThreadId', '_g_dwNetPublishBits', '_g_dwNetRemoteFrame', '_g_dwPendingNextScreen',
        '_g_dwRaceLoopActive', '_g_dwSavedNetworkTimeout', '_g_dwSessionCounter', '_g_dwSplashLineFormat',
        '_g_dwVideoMode', '_g_hActiveDialog', '_g_hFontAltText', '_g_hFontQualifiedStamp', '_g_hFontSchmoozeText',
        '_g_hInstance', '_g_hJoyPressedWindow', '_g_hPaintUpdateRegion', '_g_hPopupPreviousFocus', '_g_hTapiInstance',
        '_g_liPerfFrequency', '_g_liRaceClockOrigin', '_g_nActiveSerialRxFrameBytes', '_g_nAwaitedLineRequest',
        '_g_nCallStateChanged', '_g_nCallStateWaitDone', '_g_nCountdownRemaining', '_g_nCountdownStart',
        '_g_nDialogCursorDepth', '_g_nDialogExtent', '_g_nLineReplyReceived', '_g_nLineReplyWaitDone',
        '_g_nLineRequestResult', '_g_nMaxRacerCount', '_g_nNetworkBikerMode', '_g_nNetworkTrafficEnabled',
        '_g_nRaceEndDelay', '_g_nRaceTickCount', '_g_nSelectedMusicGroup', '_g_nSerialRxMarkerCount',
        '_g_nSplashLineFirst', '_g_nSplashScrollY', '_g_nSplashTextTickCount', '_g_pBackBuffer', '_g_pFontHeader',
        '_g_pFontShadow', '_g_pLocaleStrings', '_g_pMenuFrontSurface', '_g_pOverlaySurface', '_g_pPhonebookHead',
        '_g_pPlayerRacer', '_g_pPrimarySurface', '_g_pRebindingItem', '_g_pScreenPalette', '_g_pSerialPort',
        '_g_pVersionString', '_g_pfnPopupApply', '_g_szBikerFileExt', '_g_szChatDraftText', '_g_szChatLog',
        '_g_szDebugMsgBuffer', '_g_szDlgMessage', '_g_szDuelVideoLabel', '_g_szGamePath', '_g_szHudRaceMessage',
        '_g_szJessieVideoLabel', '_g_szLocalHostName', '_g_szQuickChatValueName', '_g_szRegTapi',
        '_g_szTextInputBuffer', '_g_uNetworkTimer', '_lineAnswer@12', '_lineClose@4', '_lineDeallocateCall@4',
        '_lineDial@12', '_lineDrop@12', '_lineGetAddressCaps@24', '_lineGetAddressStatus@12', '_lineGetCallStatus@8',
        '_lineGetDevCaps@20', '_lineGetID@24', '_lineInitialize@20', '_lineMakeCall@20',
        '_lineNegotiateAPIVersion@24', '_lineOpen@36', '_lineSetDevConfig@16', '_lineSetStatusMessages@12',
        '_lineShutdown@4', '_lineTranslateDialog@20',
    ), ('@CaptureJoystick@8', '@CloseDialogSession@4', '@RecordRaceResult@20', '@RenderDialogItem@8')),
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
    out = DECOMP / 'build/menu-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'MENUPROBE.obj'), str(DECOMP / 'tests/MENUPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'MENUPROBE.exe'), str(out / 'MENUPROBE.obj'),
                     str(DECOMP / 'build/RESTROOM.obj'), str(DECOMP / 'build/MENUSCREENS.obj'), str(DECOMP / 'build/ROOTWINDOWBSS3.obj'), str(DECOMP / 'build/ROOTWINDOWBSS5.obj'),
                     str(DECOMP / 'build/ROOTWINDOWBSS.obj'),
                     str(DECOMP / 'build/SCREENFLOWBSS.obj'),
                     str(DECOMP / 'build/INPUT.obj'), str(DECOMP / 'build/RACESTART.obj'), str(DECOMP / 'build/SESSION.obj'), str(DECOMP / 'build/AIDRIVECOMMON.obj'), str(DECOMP / 'build/HUDCOMMON3.obj'), str(DECOMP / 'build/NETQUEUEINCOMMON2.obj'),
                     str(DECOMP / 'build/NETMSGBSS.obj'), str(DECOMP / 'build/NETSEND.obj'), str(DECOMP / 'build/SERIAL.obj'), str(DECOMP / 'build/SERIALIO.obj'), str(DECOMP / 'build/TAPISESSION.obj'),
                     str(DECOMP / 'build/TEXVIEWCOMMON.obj'),
                     'kernel32.lib', 'user32.lib', 'advapi32.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'MENUPROBE.exe'), str(retail)], cwd=out, check=True, timeout=30)


if __name__ == '__main__':
    main()
