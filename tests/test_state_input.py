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
    'STATEINPROBE.exe': ((
        '@AddRaceResult@24', '@ApplyHazardPacket@4', '@ArrangeDialogControls@12', '@BeginRaceLoading@4',
        '@BuildAssetPath@12', '@CaptureJoystick@8', '@CheckAudioStreamStatus@4', '@CheckNetworkTimeout@4',
        '@CloseNetworkSocket@4', '@ComputeRacerViewAngles@12', '@ControlAudioStream@16', '@EncodeHexString@12',
        '@EndMessageDialog@4', '@FormatNumberedPlayerName@4', '@FreeAssetCache@4', '@FreeBikerSheetBuffer@4',
        '@FreeLocalizedStrings@8', '@GetBikerName@4', '@GetLocalAddress@8', '@GetNetworkPlayerData@4',
        '@HandleMusicPlayback@8', '@HandlePlayerRacerInput@4', '@InitRacerAnimChannel@8',
        '@InitializeAudioPlayback@4', '@InitializeNetworkClient@8', '@InitializePixelFormatTable@4',
        '@InitializeTextInput@12', '@LoadHorizonBitmap@4', '@LoadHudBitmap@4', '@LoadLocalizedString@4',
        '@LoadLocalizedStrings@12', '@LoadMafBankSync@8', '@LoadMeterBitmap@4', '@LoadMixerSettings@4',
        '@LoadSoundEffect@4', '@LoadSpriteSheetMip@12', '@LoadTaggedChunk@12', '@OpenIndexedArchive@12',
        '@OpenNetworkSocket@4', '@PlaceNodeAtNativeScale@12', '@PlayAudioStream@20', '@PlayVideoClip@12',
        '@PoolFree@4', '@PostMafBankRequest@12', '@PrependListNode@8', '@ProcessGameFrame@4',
        '@ProcessNetworkMessage@20', '@ReadAssetHeader@8', '@ReceiveNetworkPacket@16', '@ReceiveTrafficPacket@4',
        '@ReceiveUdpPacket@8', '@RefreshDialogFocus@4', '@ReleaseJoystick@4', '@RenderDialogItem@8',
        '@ResetAllNetworkClients@8', '@ResetClientConnection@4', '@ResolveAnimFrameCel@16', '@RestoreBackBuffer@8',
        '@ReturnAllNodesToPool@4', '@ScheduleClientClose@4', '@SelectPackRiderNameSet@4', '@SelectPlayerLevel@4',
        '@SendBroadcastPacket@8', '@SendNetworkDatagram@16', '@SendNetworkMessage@24', '@SendNetworkPacket@12',
        '@SetControlFont@4', '@SetGameMode@4', '@SetNetworkTimeout@4', '@SetTrafficSpacing@4',
        '@SpawnTrafficVehicle@20', '@StagePendingScreen@8', '@StepRaceFrame@4', '@StopAudioStream@4',
        '@StopMusicThread@4', '@SwitchScreen@4', '_ClearRacerAnimChunks', '_CloseBroadcastSocket',
        '_CloseReceiveSocket', '_DirectDrawCreate@12', '_FindGameCdRoot', '_GetNetworkTimeout',
        '_GetPlayerDisplayName', '_GetSelectedPhonebookName', '_InitializeGameTimer', '_InitializeNetworkLayer',
        '_InitializePoolArena', '_InitializeScreenScratchBuffers', '_InitiateNetworkConnection', '_IsMetricUnits',
        '_IsRaceActive', '_LoadBikerFrameTables', '_LoadLocaleFonts', '_LoadLocaleLibrary', '_LoadRace',
        '_MainDialogProc@16', '_PopDialogCursor', '_ProcessNetworkTransmit', '_ProcessSerialNetwork',
        '_PushDialogCursor', '_RashInfoWndProc@16', '_RashRootWndProc@16', '_RasterizeQuadQueue',
        '_RegisterMusicThreadMessages', '_ReleaseBikerFrameTables', '_ReleaseLocaleFonts', '_ReleasePoolArena',
        '_ReleaseSoundEffectStreams', '_RenderGameScreen', '_ResetDialogFocus', '_ResetGlobalNetworkState',
        '_RosterDialogProc@16', '_SetupRaceEnvironment', '_ShowErrorMessage', '_ShowMessageDialog',
        '_ShowNetworkSetupDialog', '_ShutdownMidiMusic', '_ShutdownNetworkSockets', '_ShutdownRace',
        '_ShutdownRaceState', '_ShutdownSubsystems', '_StartTimerEvent', '_StopTimerEvent', '_TeardownTelephonyLine',
        '__imp__CreateFontA@56', '__imp__CreateWindowExA@48', '__imp__DestroyWindow@4', '__imp__DialogBoxParamA@20',
        '__imp__DispatchMessageA@4', '__imp__DrawTextA@20', '__imp__EndDialog@8', '__imp__GetDlgItem@8',
        '__imp__GetKeyboardLayoutNameA@4', '__imp__GetKeyboardState@4', '__imp__GetMessageA@16',
        '__imp__GetStockObject@4', '__imp__InitCommonControls@0', '__imp__IsDlgButtonChecked@8', '__imp__KillTimer@8',
        '__imp__LoadCursorA@8', '__imp__LoadIconA@8', '__imp__MoveWindow@24', '__imp__PeekMessageA@20',
        '__imp__PostMessageA@16', '__imp__PostQuitMessage@4', '__imp__RegCloseKey@4', '__imp__RegEnumKeyExA@32',
        '__imp__RegEnumValueA@32', '__imp__RegFlushKey@4', '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24',
        '__imp__RegSetValueExA@24', '__imp__RegisterClassA@4', '__imp__SelectObject@8', '__imp__SetBkMode@8',
        '__imp__SetCursor@4', '__imp__SetTextColor@8', '__imp__SetTimer@16', '__imp__SetWindowTextA@8',
        '__imp__ShowCursor@4', '__imp__ShowWindow@8', '__imp__SystemParametersInfoA@16', '__imp__TranslateMessage@4',
        '__imp__UpdateWindow@4', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '__imp__timeKillEvent@4',
        '__imp__timeSetEvent@20', '_g_JoystickCaps', '_g_PendingCopAnnouncement', '_g_RaceStateCritSec',
        '_g_SoundEffectTable', '_g_aBikerSheetAlloc', '_g_aBlackPalette', '_g_aFadePalette', '_g_aMixerRows',
        '_g_aSaveFileImage', '_g_abFlatColorTextureChunk', '_g_abFullBrightPalette', '_g_abHalfBrightPalette',
        '_g_abNetLightRecords', '_g_abNetQueueDirtyTraffic', '_g_abNetQueueHazard', '_g_abNetQueueLight',
        '_g_abNetQueueTrafficSnapshots', '_g_abNetRelayDirtyCopState', '_g_abNetRelayEjections',
        '_g_abNetRelayRacerStatusCopies', '_g_abNetSendInputRecords', '_g_abNetSendRiderPos', '_g_adwRaceMixLevels',
        '_g_apBikeTypeSpecChunks', '_g_apRejoinEdges', '_g_aszControlLabels', '_g_bRaceSfxReady', '_g_bSkipRaceFades',
        '_g_dwNetRemoteFrame', '_g_dwNetTrafficPending', '_g_dwPlayerVoiceOffset', '_g_dwRenderNodeCoordShift',
        '_g_dwRenderNodeCoordSnapMask', '_g_dwSavedNetworkTimeout', '_g_hAudioSyncSemaphore', '_g_liRaceClockOrigin',
        '_g_nNetworkTrafficEnabled', '_g_nPaletteFadeStepsLeft', '_g_nRaceTickCount', '_g_pBikeSpecArchive',
        '_g_pBikerSpriteFrameSheet', '_g_pCourseTree', '_g_pDirectDraw', '_g_pDirectSound', '_g_pFinishWalkOrigin',
        '_g_pRacePrimaryBuffer', '_g_pRacePrimaryFormat', '_g_pRebindingItem', '_g_pRejoinEdgeNodePool',
        '_g_pSceneRenderListHead', '_g_szGamePath', '_g_szLocalHostName', '_g_szQuickChatValueName',
    ), (
        '@AdvanceEventState@8', '@AdvanceHazardState@8', '@AdvanceLaneState@8', '@AdvancePathState@8',
        '@AdvanceRejoinEdge@8', '@AdvanceResidencyState@8', '@AdvanceSceneryState@8', '@AdvanceShoulderState@8',
        '@AdvanceTileStrip@8', '@AdvanceTileTypeState@8', '@CreateBikeRiderPair@28', '@CreateEventState@8',
        '@CreateHazardState@8', '@CreateLaneState@8', '@CreatePathState@8', '@CreateResidencyState@12',
        '@CreateSceneryState@8', '@CreateShoulderState@8', '@CreateTileTypeState@8', '@FindCopInBustRange@4',
        '@FindNextTrackSegment@12', '@FlushNetworkQueue@4', '@FlushNetworkStageFrame@4', '@GetEventData@20',
        '@GetEventFlags@4', '@GetLaneCounts@12', '@GetPathCurveAndGrade@12', '@GetPathElevation@4',
        '@GetShoulderData@16', '@InitEventState@12', '@InitHazardState@16', '@InitLaneState@12', '@InitPathState@12',
        '@InitResidencyState@12', '@InitSceneryState@12', '@InitShoulderState@12', '@InitTileTypeState@12',
        '@PlaceTileHazards@8', '@PlaceTileScenery@8', '@ProcessNetworkQueueRider@4', '@ProcessNetworkQueueSlot@4',
        '@ProcessTileType@8', '@ProcessTrafficZoneRecord@8', '@ReleaseGameResources@4', '@ReleaseTreeSnapshots@4',
        '@RouteNetworkMessage@16', '@SelectRacerAnimFrame@8', '@SendCopAnnouncement@4', '@SendRaceStateChange@8',
        '@SetNetworkTransition@12', '@SetSceneryAndHazardHeights@4', '@SyncRacerPosition@4', '@UpdateHazardActor@4',
        '@UpdateRacerSteering@4', '@UpdateTileRenderState@4', '_AdjustRacerPacingByPlace', '_GetCopNameIndex',
        '_ReleaseRejoinEdges', '_SegmentUpdateStub', '_TileResidencyStub',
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
    out = DECOMP / 'build/state-input-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'STATEINPROBE.obj'), str(DECOMP / 'tests/STATEINPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['RACEOWNERS', 'BIKEMOVE', 'BIKEPHYSICS', 'CAMSCROLL', 'RACEREPLICATION', 'SESSION', 'RENDERLIST',
               'BIKEDAMAGE', 
               'RACESTART', 'INPUT', 'RACESOUND',
               'TILESTATE',
               'PEDSTRN', 'TRAFFICLIGHT', 'RIVALAI', 'AISTATE',
               'OBJQUERY', 'RANDOM', 'GAMEFREE',
               'FIXMATH', 'RACEINPUT', 'RACEINPUTBSS',
               'OBJSCHED', 'RACERS', 'SAVELOAD', 'RACEFADE', 'NETMSGBSS', 'AUDIOEVTBSS', 'OBJSCHEDBSS', 'NETSTAGEQUEUEBSS', 'NETSTAGEQUEUEBSS2', 'NETSTAGEQUEUEBSS3', 'NETSTAGEQUEUEBSS4', 'NETSTAGEQUEUEBSS5', 'NETSTAGEQUEUEBSS6', 'NETDIRTYBSS', 'NETRELAYBSS', 'NETSTAGEQUEUEBSS7', 'COURSEBSS', 'GAMEFREEBSS', 'HUDCOMMON3', 'TEXVIEWCOMMON', 'NETQUEUEINCOMMON3', 'NETQUEUEINCOMMON2', 'NETQUEUEINCOMMON', 'CAMSCROLLCOMMON', 'OBJSCHEDCOMMON4', 'OBJSCHEDCOMMON3', 'OBJSCHEDCOMMON2', 'OBJSCHEDCOMMON', 'ROADBUCKETCOMMON2', 'PEDSTRNCOMMON', 'HUDCOMMON', 'BIKEMOVECOMMON', 'FRAMEPUBLISHCOMMON', 'AIDRIVECOMMON', 'TILEBUILDCOMMON3', 'TILEBUILDCOMMON2', 'SEGRINGCOMMON', 'TILEBUILDCOMMON']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'STATEINPROBE.exe'), str(out / 'STATEINPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'STATEINPROBE.exe'), str(retail)], cwd=out, check=True,
                   timeout=int(os.environ.get('RR95_STATE_INPUT_TIMEOUT', 1500)))


if __name__ == '__main__':
    main()
