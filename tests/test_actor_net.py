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
    'ACTORNETPROBE.exe': ((
        '@AddRaceResult@24', '@ArrangeDialogControls@12', '@BeginRaceLoading@4', '@CheckAudioStreamStatus@4',
        '@CheckNetworkTimeout@4', '@CloseNetworkSocket@4', '@ComputeRacerViewAngles@12', '@ControlAudioStream@16',
        '@DrawBikeSpritePasses@8', '@DrawRiderSpriteAndHazardEffect@8', '@EncodeHexString@12', '@EndMessageDialog@4',
        '@FormatNumberedPlayerName@4', '@FreeBikerSheetBuffer@4', '@FreeLocalizedStrings@8', '@GetBikerName@4',
        '@GetLocalAddress@8', '@GetNetworkPlayerData@4', '@HandleBikeCollisionResponse@4', '@HandleMusicPlayback@8',
        '@HandlePlayerRacerInput@4', '@HandleRiderCollisionResponse@4', '@InitRacerAnimChannel@8',
        '@InitializeAudioPlayback@4', '@InitializeNetworkClient@8', '@InitializePixelFormatTable@4',
        '@InitializeTextInput@12', '@LoadLocalizedString@4', '@LoadLocalizedStrings@12', '@LoadMixerSettings@4',
        '@LoadSoundEffect@4', '@LoadSpriteSheetMip@12', '@OpenIndexedArchive@12', '@OpenNetworkSocket@4',
        '@PlaceNodeAtNativeScale@12', '@PlayAudioStream@20', '@PlayVideoClip@12', '@ProcessNetworkMessage@20',
        '@ReadAssetHeader@8', '@ReceiveNetworkPacket@16', '@ReceiveUdpPacket@8', '@RefreshDialogFocus@4',
        '@RenderDialogItem@8', '@ResetAllNetworkClients@8', '@ResetClientConnection@4', '@RestoreBackBuffer@8',
        '@ScheduleClientClose@4', '@SelectPackRiderNameSet@4', '@SelectPlayerLevel@4', '@SendBroadcastPacket@8',
        '@SendNetworkDatagram@16', '@SendNetworkMessage@24', '@SendNetworkPacket@12', '@SetControlFont@4',
        '@SetGameMode@4', '@SetNetworkTimeout@4', '@StagePendingScreen@8', '@StartRaceFromCourseSelect@4',
        '@StopAudioStream@4', '@StopMusicThread@4', '@SwitchScreen@4', '_ClearRacerAnimChunks',
        '_CloseBroadcastSocket', '_CloseReceiveSocket', '_DAT_004c4300', '_DirectDrawCreate@12', '_FindGameCdRoot',
        '_GetPlayerDisplayName', '_GetSelectedPhonebookName', '_HandleRaceTransition', '_InitializeNetworkLayer',
        '_InitializePoolArena', '_InitializeScreenScratchBuffers', '_InitiateNetworkConnection', '_IsRaceActive',
        '_LoadBikerFrameTables', '_LoadLocaleFonts', '_LoadLocaleLibrary', '_MainDialogProc@16', '_PopDialogCursor',
        '_ProcessNetworkTransmit', '_ProcessSerialNetwork', '_PushDialogCursor', '_RashInfoWndProc@16',
        '_RashRootWndProc@16', '_RasterizeQuadQueue', '_RegisterMusicThreadMessages', '_ReleaseBikerFrameTables',
        '_ReleaseLocaleFonts', '_ReleasePoolArena', '_ReleaseSoundEffectStreams', '_ResetDialogFocus',
        '_ResetGlobalNetworkState', '_RosterDialogProc@16', '_RunGameLoop', '_SetupRaceEnvironment',
        '_ShowErrorMessage', '_ShowMessageDialog', '_ShowNetworkSetupDialog', '_ShutdownMidiMusic',
        '_ShutdownNetworkSockets', '_ShutdownRaceState', '_ShutdownSubsystems', '_StartTimerEvent', '_StopTimerEvent',
        '_TeardownTelephonyLine', '_UpdateNetworkCounters', '__imp__CreateFontA@56', '__imp__CreateWindowExA@48',
        '__imp__DestroyWindow@4', '__imp__DialogBoxParamA@20', '__imp__DispatchMessageA@4', '__imp__DrawTextA@20',
        '__imp__EndDialog@8', '__imp__GetDlgItem@8', '__imp__GetKeyboardLayoutNameA@4', '__imp__GetKeyboardState@4',
        '__imp__GetMessageA@16', '__imp__GetStockObject@4', '__imp__InitCommonControls@0',
        '__imp__IsDlgButtonChecked@8', '__imp__KillTimer@8', '__imp__LoadCursorA@8', '__imp__LoadIconA@8',
        '__imp__MoveWindow@24', '__imp__PeekMessageA@20', '__imp__PostMessageA@16', '__imp__RegCloseKey@4',
        '__imp__RegEnumKeyExA@32', '__imp__RegEnumValueA@32', '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24',
        '__imp__RegSetValueExA@24', '__imp__RegisterClassA@4', '__imp__SelectObject@8', '__imp__SetBkMode@8',
        '__imp__SetCursor@4', '__imp__SetTextColor@8', '__imp__SetTimer@16', '__imp__SetWindowTextA@8',
        '__imp__ShowCursor@4', '__imp__ShowWindow@8', '__imp__SystemParametersInfoA@16', '__imp__TranslateMessage@4',
        '__imp__UpdateWindow@4', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '__imp__timeKillEvent@4',
        '__imp__timeSetEvent@20', '_g_JoystickCaps', '_g_PendingCopAnnouncement', '_g_RaceStateCritSec',
        '_g_SoundEffectTable', '_g_aBikerSheetAlloc', '_g_aCameraScrollBases', '_g_aFadePalette', '_g_aMixerRows',
        '_g_aRaceCommandSlots', '_g_aSaveFileImage', '_g_abFlatColorTextureChunk', '_g_abFullBrightPalette',
        '_g_abHalfBrightPalette', '_g_abNetBikeMountState', '_g_abNetLightRecords', '_g_abNetPaceRecords',
        '_g_abNetQueueDirtyTraffic', '_g_abNetQueueHazard', '_g_abNetQueueLight', '_g_abNetQueueTrafficSnapshots',
        '_g_abNetRecvBikePos', '_g_abNetRecvDamagePackets', '_g_abNetRecvInput', '_g_abNetRecvRiderPos',
        '_g_abNetRelayDirtyCopState', '_g_abNetRelayEjections', '_g_abNetRelayRacerStatusCopies',
        '_g_abNetSendBikePos', '_g_abNetSendDamage', '_g_abNetSendEjection', '_g_abNetSendInputRecords',
        '_g_abNetSendRemount', '_g_abNetSendRiderPos', '_g_adwRaceMixLevels', '_g_apBikeTypeSpecChunks',
        '_g_aszControlLabels', '_g_bChatState', '_g_bMiniDash', '_g_bRaceSfxReady', '_g_dwLatencyProbeFrame',
        '_g_dwNetRemoteFrame', '_g_dwNetTrafficPending', '_g_dwPlayerVoiceOffset', '_g_dwRenderNodeCoordShift',
        '_g_dwRenderNodeCoordSnapMask', '_g_hAudioSyncSemaphore', '_g_nPaletteFadeStepsLeft', '_g_pBikeSpecArchive',
        '_g_pBikerSpriteFrameSheet', '_g_pCourseTree', '_g_pDirectDraw', '_g_pDirectSound', '_g_pRacePrimaryBuffer',
        '_g_pRacePrimaryFormat', '_g_pRebindingItem', '_g_pSceneRenderListHead', '_g_szGamePath',
        '_g_szLocalHostName', '_g_szQuickChatValueName',
    ), (
        '@CalculateCorneringSpeed@4', '@CalculateRacerSpeed@4', '@FindCopInBustRange@4', '@GetCameraScrollBase@4',
        '@HandleRacerStateCombatFollow@4', '@IntegrateBikeLeanAngle@12', '@LoadRacerPositionData@8',
        '@PredictRemoteRacerState@8', '@PublishWeaponHandover@8', '@ReleaseGameResources@4',
        '@SelectRacerAnimFrame@8', '@SendForkChoice@12', '@SendHazardSnapshot@8', '@SendTrafficLightSnapshot@16',
        '@SendTrafficSnapshot@8', '@SetLaneCruiseTargets@4', '@SetRacerStartPosition@8', '@SpawnCopRacer@8',
        '@TakeReceivedRacerInput@4', '@UpdateOpponentBehavior@4', '@UpdateRacerFinishDistance@4',
        '@UpdateRacerSteering@4', '@UpdateRacerVerticalMotion@4', '@UpdateRemoteFallenRiderWalk@4',
        '@UpdateTrafficVehicle@4', '@ValidateCombatHit@16', '_AdjustRacerPacingByPlace', '_ResetCopAfterBust',
    )),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('\"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = os.environ.copy()
    env.update(INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/actor-net-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'ACTORNETPROBE.obj'), str(DECOMP / 'tests/ACTORNETPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['TRAFFICLIGHT', 'ACTORNET', 'RACESOUND', 'TRAFFIC', 'SESSION', 'RENDERLIST', 'BIKEMOVE', 'RACEOWNERS', 'CAMSCROLL', 'RACEREPLICATION',
               'SAVELOAD', 'RACEFADE', 'CARANIM',
               'OBJSCHED', 'RACERS', 'OBJLIST', 'BIKEPHYSICS', 'RANDOM', 'COURSETREE', 'COURSETREEBSS', 'GAMEFREE',
               'RIVALAI', 'AISTATE', 'PEDSTRN', 'MAF', 'INPUT', 'OBJQUERY', 'FIXMATH', 'RACEINPUT', 'RACEINPUTBSS',
               'NETMSGBSS', 'AUDIOEVTBSS', 'OBJSCHEDBSS', 'NETSTAGEQUEUEBSS', 'NETSTAGEQUEUEBSS2', 'NETSTAGEQUEUEBSS3', 'NETSTAGEQUEUEBSS4', 'NETSTAGEQUEUEBSS5', 'NETSTAGEQUEUEBSS6', 'NETDIRTYBSS', 'NETRELAYBSS', 'NETSTAGEQUEUEBSS7', 'COURSEBSS', 'GAMEFREEBSS', 'MAFBSS', 'MAFBSS2', 'MAFBSS3', 'HUDDRAWBSS', 'HUDCOMMON3', 'TEXVIEWCOMMON', 'NETQUEUEINCOMMON3', 'NETQUEUEINCOMMON2', 'OBJSCHEDCOMMON4', 'OBJSCHEDCOMMON3', 'OBJSCHEDCOMMON2', 'OBJSCHEDCOMMON', 'PEDSTRNCOMMON', 'CARANIMCOMMON', 'HUDCOMMON', 'BIKEMOVECOMMON', 'FRAMEPUBLISHCOMMON', 'MAFCOMMON', 'AIDRIVECOMMON', 'TRAFFICCOMMON5', 'TRAFFICCOMMON4', 'TRAFFICCOMMON3', 'TRAFFICCOMMON2', 'TRAFFICCOMMON', 'TILEBUILDCOMMON3', 'TILEBUILDCOMMON2']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'ACTORNETPROBE.exe'), str(out / 'ACTORNETPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'ACTORNETPROBE.exe'), str(retail)], cwd=out, check=True,
                   timeout=int(os.environ.get('RR95_ACTOR_NET_TIMEOUT', 900)))


if __name__ == '__main__':
    main()
