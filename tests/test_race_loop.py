import hashlib
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, build_environment, msvc400
from forcedlink import run_pinned_link


# For each pinned probe: the symbols LINK leaves unresolved, which link to stubs forcedlink.py generates, then the
# symbols the probe defines ahead of an object's own definition, which link with -force:multiple. A probe not listed
# links as it is. The driver fails if either set changes.
FORCED_LINKS = {
    'LOOPPROBE.exe': ((
        '@AcquirePoolNode@4', '@AddRaceResult@24', '@ArrangeDialogControls@12', '@BeginRaceLoading@4',
        '@BuildAssetPath@12', '@CalculateRaceStandings@4', '@CaptureJoystick@8', '@CheckNetworkTimeout@4',
        '@CloseNetworkSocket@4', '@ConfigureScaledViewport@8', '@CreateObjectPool@12', '@DeactivateNetworkRacer@4',
        '@EncodeHexString@12', '@EndMessageDialog@4', '@FormatNumberedPlayerName@4', '@FreeBikerSheetBuffer@4',
        '@FreeListIfEmpty@4', '@FreeLocalizedStrings@8', '@GetBikerName@4', '@GetLocalAddress@8',
        '@GetNetworkPlayerData@4', '@GetSurfaceHeightAtOffset@12', '@HandleRaceCommands@4', '@InitializeList@4',
        '@InitializeMafStreams@4', '@InitializeNetworkClient@8', '@InitializePixelFormatTable@4',
        '@InitializeTextInput@12', '@LoadHorizonBitmap@4', '@LoadHudBitmap@4', '@LoadLocalizedStrings@12',
        '@LoadMafBankSync@8', '@LoadMeterBitmap@4', '@LoadMixerSettings@4', '@LoadSpriteSheetMip@12',
        '@OpenNetworkSocket@4', '@PlayVideoClip@12', '@PoolAlloc@4', '@PoolFree@4', '@PostMafBankRequest@12',
        '@PrependListNode@8', '@ProcessActiveEntities@4', '@ProcessNetworkMessage@20', '@ProcessRaceSyncPacket@4',
        '@ReadAssetHeader@8', '@ReceiveNetworkPacket@16', '@ReceiveUdpPacket@8', '@RecordRaceResult@20',
        '@RefreshDialogFocus@4', '@ReleaseClientRacerAssignments@4', '@ReleaseJoystick@4', '@RenderDialogItem@8',
        '@ResetAllNetworkClients@8', '@ResetClientConnection@4', '@RestoreBackBuffer@8', '@ReturnAllNodesToPool@4',
        '@ReturnNodeToPool@4', '@ScheduleClientClose@4', '@SelectPlayerLevel@4', '@SendBroadcastPacket@8',
        '@SendForkCommand@12', '@SendNetworkDatagram@16', '@SendNetworkMessage@24', '@SendNetworkPacket@12',
        '@SendRacerInput@4', '@SetControlFont@4', '@SetCopReleasePending@4', '@SetGameMode@4',
        '@SetNetworkDirtyFlag@12', '@SetNetworkTimeout@4', '@SetRandomSeed@4', '@ShutdownAudioOutput@4',
        '@SpawnHazardActor@20', '@StagePendingScreen@8', '@StopMusicThread@4', '@SwitchScreen@4',
        '@UpdateTrafficSpawnTimers@4', '_AllocateTrafficLightPools', '_BroadcastPositionUpdates', '_ClearAllEntities',
        '_CloseBroadcastSocket', '_CloseReceiveSocket', '_CreateHazardActorPool', '_DestroyEntityList',
        '_DestroyRacers', '_DirectDrawCreate@12', '_DrainMafBankRequestRing', '_FreeCourseData',
        '_FreeNetworkPacketPool', '_GetNetworkTimeout', '_GetPlayerDisplayName', '_GetRandomInt',
        '_GetSelectedPhonebookName', '_InitializeEntitySystem', '_InitializeGlobalAssets', '_InitializeMafArchive',
        '_InitializeNetworkLayer', '_InitializePoolArena', '_InitializeRace', '_InitializeRaceAudio',
        '_InitializeRacerSpecs', '_InitializeRenderResources', '_InitializeScreenScratchBuffers',
        '_InitializeTrafficSystem', '_InitiateNetworkConnection', '_IsCopAnnouncementPending', '_IsCopReleasePending',
        '_IsMetricUnits', '_IsRaceActive', '_LoadBikerFrameTables', '_LoadCourseData', '_LoadLocaleFonts',
        '_LoadLocaleLibrary', '_LoadUserSaveData', '_LockNetworkState', '_MainDialogProc@16', '_PopDialogCursor',
        '_ProcessActiveRacers', '_ProcessNetworkTransition', '_ProcessNetworkTransmit', '_ProcessSerialNetwork',
        '_PushDialogCursor', '_RaceShutdownStub', '_RashInfoWndProc@16', '_RashRootWndProc@16', '_RasterizeQuadQueue',
        '_RegisterMusicThreadMessages', '_ReleaseBikerFrameTables', '_ReleaseCopRacer', '_ReleaseHazardActorPool',
        '_ReleaseLocaleFonts', '_ReleasePoolArena', '_ReleaseTrafficLightPools', '_ReleaseTrafficSystem',
        '_RenderGameScreen', '_ReplicateNearbyRiders', '_ResetDialogFocus', '_ResetEntityIds',
        '_ResetGlobalNetworkState', '_ResetNetworkGlobals', '_ResetRenderBuckets', '_RestorePoolRaceMark',
        '_RosterDialogProc@16', '_SavePoolRaceMark', '_ServiceRaceAudio', '_ShowMessageDialog',
        '_ShowNetworkSetupDialog', '_ShutdownGlobalAssets', '_ShutdownMafArchive', '_ShutdownMafStreams',
        '_ShutdownNetworkSockets', '_ShutdownRenderResources', '_ShutdownSubsystems', '_ShutdownTelephonyLine',
        '_StartTimerEvent', '_StopTimerEvent', '_TeardownTelephonyLine', '_UpdateCameraTarget', '_UpdateRenderList',
        '__imp__CreateFontA@56', '__imp__DeleteObject@4', '__imp__GetStockObject@4', '__imp__InitCommonControls@0',
        '__imp__RegCloseKey@4', '__imp__RegEnumKeyExA@32', '__imp__RegEnumValueA@32', '__imp__RegFlushKey@4',
        '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24', '__imp__RegSetValueExA@24', '__imp__SelectObject@8',
        '__imp__SetBkMode@8', '__imp__SetTextColor@8', '_g_JoystickCaps', '_g_RaceStateCritSec', '_g_RaceSyncLock',
        '_g_aBikerSheetAlloc', '_g_aRingSegments', '_g_abFlatColorTextureChunk', '_g_abFullBrightPalette',
        '_g_abNetPaceRecords', '_g_anCameraFrame', '_g_apRejoinEdges', '_g_aszControlLabels', '_g_bChatState',
        '_g_bLinkLatencyFrames', '_g_bPlayerFinishOrder', '_g_bRaceChallengeInProgress',
        '_g_bTileRenderingInitialized', '_g_bTrackWalkCompleted', '_g_dwLatencyProbeFrame', '_g_dwNetRemoteFrame',
        '_g_dwRenderNodeCoordShift', '_g_dwRenderNodeCoordSnapMask', '_g_hAudioSyncSemaphore', '_g_hMafLoaderThread',
        '_g_nGameRaceState', '_g_nLastCameraZ', '_g_nMaxRacerCount', '_g_nNetworkTrafficEnabled',
        '_g_pBikerSpriteFrameSheet', '_g_pDirectDraw', '_g_pFinishWalkOrigin', '_g_pQuadQueueNextNode',
        '_g_pRebindingItem', '_g_pRejoinEdgeNodePool', '_g_pSceneRenderListHead', '_g_szGamePath',
        '_g_szLocalHostName', '_g_szQuickChatValueName',
    ), (
        '@AdvanceRejoinEdge@8', '@AdvanceTileStrip@8', '@ComputeArcTanAngle@4', '@GetEventData@20',
        '@GetEventFlags@4', '@GetLaneCounts@12', '@GetPathCurveAndGrade@12', '@GetPathElevation@4',
        '@GetShoulderData@16', '@PlaceTileHazards@8', '@PlaceTileScenery@8', '@ProcessTileType@8',
        '@ReleaseTreeSnapshots@4', '@RouteNetworkMessage@16', '@SetSceneryAndHazardHeights@4',
        '@UpdateTileRenderState@4', '_ReleaseRejoinEdges', '_SegmentUpdateStub', '_SendRosterUpdateMessage',
        '_TileResidencyStub',
    )),
    'GAMESTEPPROBE.exe': ((
        '@CalculateRaceStandings@4', '@ConfigureScaledViewport@8', '@InitializeMafStreams@4', '@PrepareRace@4',
        '@SetNetworkDirtyFlag@12', '_DetectJoystick', '_FreeCourseData', '_FreeNetworkPacketPool',
        '_InitializeGlobalAssets', '_InitializeMafArchive', '_InitializeRacerSpecs', '_InitializeRenderResources',
        '_LoadCourseData', '_RaceShutdownStub', '_ReleaseRaceSimulation', '_ResetEntityIds', '_ResetNetworkGlobals',
        '_ResetRenderBuckets', '_RestorePoolRaceMark', '_SavePoolRaceMark', '_ShutdownGlobalAssets',
        '_ShutdownMafArchive', '_ShutdownMafStreams', '_ShutdownNetworkSockets', '_ShutdownRenderResources',
        '_ShutdownSubsystems', '_ShutdownTelephonyLine', '__imp__CreateFontA@56', '__imp__DeleteObject@4',
        '_g_RaceStateCritSec', '_g_abNetPaceRecords', '_g_apRacers', '_g_bHiRes', '_g_bInset',
        '_g_dwLatencyProbeFrame', '_g_hMafLoaderThread', '_g_nCountdownStart', '_g_nMaxRacerCount', '_g_nViewHeight',
        '_g_nViewWidth', '_g_pBackBufferDDSurface', '_g_pPrimaryDDSurface',
    ), ()),
    'RACERUNPROBE.exe': ((
        '@AddRaceResult@24', '@ArrangeDialogControls@12', '@BeginRaceLoading@4', '@BuildAssetPath@12',
        '@CaptureJoystick@8', '@CharacterToRacerIndex@4', '@CheckNetworkTimeout@4', '@CloseNetworkSocket@4',
        '@DeactivateNetworkRacer@4', '@EncodeHexString@12', '@EndMessageDialog@4', '@FormatNumberedPlayerName@4',
        '@GetBikerName@4', '@GetLocalAddress@8', '@GetNetworkPlayerData@4', '@HandleRaceCommands@4',
        '@InitializeNetworkClient@8', '@InitializeTextInput@12', '@LoadHorizonBitmap@4', '@LoadHudBitmap@4',
        '@LoadMeterBitmap@4', '@OpenNetworkSocket@4', '@ProcessNetworkMessage@20', '@ProcessRaceSyncPacket@4',
        '@ReceiveNetworkPacket@16', '@ReceiveUdpPacket@8', '@RecordRaceResult@20', '@RefreshDialogFocus@4',
        '@ReleaseClientRacerAssignments@4', '@ReleaseJoystick@4', '@RenderDialogItem@8', '@ResetAllNetworkClients@8',
        '@ResetClientConnection@4', '@ScheduleClientClose@4', '@SelectPlayerLevel@4', '@SendBroadcastPacket@8',
        '@SendNetworkDatagram@16', '@SendNetworkMessage@24', '@SendNetworkPacket@12', '@SetGameMode@4',
        '@SetRandomSeed@4', '@ShutdownAudioOutput@4', '@StagePendingScreen@8', '@StopMusicThread@4',
        '@SwitchScreen@4', '_CloseBroadcastSocket', '_CloseReceiveSocket', '_GetNetworkTimeout',
        '_GetPlayerDisplayName', '_GetRandomInt', '_GetSelectedPhonebookName', '_InitializeNetworkLayer',
        '_InitiateNetworkConnection', '_IsMetricUnits', '_IsRaceActive', '_LoadRace', '_PopDialogCursor',
        '_ProcessActiveRacers', '_ProcessNetworkTransmit', '_ProcessSerialNetwork', '_PushDialogCursor',
        '_ResetDialogFocus', '_ResetGlobalNetworkState', '_RosterDialogProc@16', '_ShowErrorMessage',
        '_ShowMessageDialog', '_ShowNetworkSetupDialog', '_ShutdownNetworkSockets', '_ShutdownRace',
        '_TeardownTelephonyLine', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '_g_JoystickCaps',
        '_g_SelectedHostEntry', '_g_abControlByVk', '_g_abRaceSelection', '_g_aszControlLabels',
        '_g_bBindingAnyButtonPressed', '_g_bChatState', '_g_bHiRes', '_g_bOpponentList', '_g_bPlayerFinishOrder',
        '_g_bRaceChallengeInProgress', '_g_bRaceMessageIsPinned', '_g_bRaceOver', '_g_bSkipJoystickButtonsUp',
        '_g_dwGameMode', '_g_dwMainWindow', '_g_dwNetPublishBits', '_g_dwSessionCounter', '_g_nGameRaceState',
        '_g_nMaxRacerCount', '_g_nNetworkBikerMode', '_g_nNetworkTrafficEnabled', '_g_nRaceEndDelay',
        '_g_pLocaleStrings', '_g_pRebindingItem', '_g_szChatLog', '_g_szDlgMessage', '_g_szLocalHostName',
        '_g_szQuickChatValueName',
    ), ('@ClearRiderSlot@4', '_AnnounceRaceExit', '_LoadDashBackground', '_StartPerformanceTimer')),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('\"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = build_environment()
    out = DECOMP / 'build/loop-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'LOOPPROBE.obj'), str(DECOMP / 'tests/LOOPPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['RACEFADE', 'RACELOAD', 'VIEWWIDTH', 'INPUT', 'RENDERLIST', 'RACESTART', 'SESSION', 'CODESTART', 'GAMETICK', 'CODEEND', 'RACEINPUT', 'FIXMATH', 'TILESTATE', 'CDPATH', 'GAMEFREE', 'TEXTINPUTBSS2', 'RACESTARTBSS', 'NETMSGBSS', 'RACELOADBSS', 'GAMEFREEBSS', 'RACEINPUTBSS', 'HUDCOMMON3', 'NETQUEUEINCOMMON3', 'NETQUEUEINCOMMON2', 'HUDCOMMON2', 'LEVELRENDERCOMMON3', 'BIKEMOVECOMMON', 'FRAMEPUBLISHCOMMON', 'AIDRIVECOMMON', 'DRIVECTRLCOMMON']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'LOOPPROBE.exe'), str(out / 'LOOPPROBE.obj')]
                    + [str(DECOMP / 'build' / (name + '.obj')) for name in objects]
                    + ['kernel32.lib', 'user32.lib', 'winmm.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'LOOPPROBE.exe'), str(retail)], cwd=out, check=True, timeout=90)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'GAMESTEPPROBE.obj'), str(DECOMP / 'tests/GAMESTEPPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'GAMESTEPPROBE.exe'), str(out / 'GAMESTEPPROBE.obj'),
                     str(DECOMP / 'build/RACELOAD.obj'), str(DECOMP / 'build/BIKEMOVECOMMON.obj'), str(DECOMP / 'build/HUDCOMMON2.obj'), str(DECOMP / 'build/LEVELRENDERCOMMON3.obj'), str(DECOMP / 'build/RACELOADBSS.obj'), str(DECOMP / 'build/RACESTARTBSS.obj'), 'kernel32.lib', 'user32.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'GAMESTEPPROBE.exe'), str(retail)], cwd=out, check=True, timeout=90)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'RACERUNPROBE.obj'), str(DECOMP / 'tests/RACERUNPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'RACERUNPROBE.exe'), str(out / 'RACERUNPROBE.obj'),
                     str(DECOMP / 'build/INPUT.obj'), str(DECOMP / 'build/RACESTART.obj'), str(DECOMP / 'build/SESSION.obj'), str(DECOMP / 'build/AIDRIVECOMMON.obj'), str(DECOMP / 'build/HUDCOMMON3.obj'), str(DECOMP / 'build/NETQUEUEINCOMMON2.obj'),
                     str(DECOMP / 'build/NETMSGBSS.obj'), 'kernel32.lib', 'user32.lib', 'advapi32.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'RACERUNPROBE.exe'), str(retail)], cwd=out, check=True, timeout=90)


if __name__ == '__main__':
    main()
