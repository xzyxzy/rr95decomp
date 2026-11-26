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
    'RELAYPROBE.exe': ((
        '@AbsDifference@8', '@AcquirePoolNode@4', '@AddRaceResult@24', '@ApplyHazardPacket@4',
        '@ApplyReceivedRemount@4', '@ApplyTrafficLightPacket@4', '@ArrangeDialogControls@12', '@BeginRaceLoading@4',
        '@BuildAssetPath@12', '@CharacterToRacerIndex@4', '@CheckNetworkTimeout@4', '@CloseNetworkSocket@4',
        '@CreateBikeRiderPair@28', '@DetectCollisions@4', '@DispatchTileSpriteList@12', '@DrawBikeSpritePasses@8',
        '@DrawRiderSpriteAndHazardEffect@8', '@EmitTileHazards@16', '@EncodeHexString@12', '@EndMessageDialog@4',
        '@EndRaceWithOutcome@8', '@FindCombatTarget@4', '@FindEntityOfKindAheadOrBehind@16',
        '@FormatNumberedPlayerName@4', '@FreeBikerSheetBuffer@4', '@FreeListIfEmpty@4', '@GetBikerName@4',
        '@GetLocalAddress@8', '@GetNetworkPlayerData@4', '@GetSurfaceHeightAtOffset@12',
        '@HandleBikeCollisionResponse@4', '@HandleRacerStateAhead@4', '@HandleRacerStateBlock@4',
        '@HandleRacerStateChaseKeepSpeed@4', '@HandleRacerStateChaseMaxSpeed@4', '@HandleRacerStateCombatFollow@4',
        '@HandleRacerStateCruise@4', '@HandleRacerStateIdleNop@4', '@HandleRacerStateThrownNop@4',
        '@HandleRiderCollisionResponse@4', '@InitializeList@4', '@InitializeNetworkClient@8',
        '@InitializeTextInput@12', '@InsertSortedListNode@16', '@IsAttackAnimPlaying@4', '@LoadSpriteSheetMip@12',
        '@OpenNetworkSocket@4', '@PoolAlloc@4', '@ProcessCombatInteraction@4', '@ProcessNetworkMessage@20',
        '@QueueAudioEvent@12', '@ReceiveNetworkPacket@16', '@ReceiveTrafficPacket@4', '@ReceiveUdpPacket@8',
        '@RecordRaceResult@20', '@RefreshDialogFocus@4', '@ReleaseGameResources@4', '@RenderDialogItem@8',
        '@ResetAllNetworkClients@8', '@ResetClientConnection@4', '@ResetRiderState@4', '@ReturnNodeToPool@4',
        '@ScheduleClientClose@4', '@SelectPlayerLevel@4', '@SelectRacerState@4', '@SendBroadcastPacket@8',
        '@SendNetworkDatagram@16', '@SendNetworkMessage@24', '@SetGameMode@4', '@SetLaneCruiseTargets@4',
        '@SetObstacleAvoidanceTargets@4', '@SetRacerAnimation@8', '@SetRacerNextAnimation@8', '@SetRandomSeed@4',
        '@SetRiderAnimNext@8', '@StagePendingScreen@8', '@StartRiderAttack@12', '@SteerRemoteRacer@4',
        '@StepTileByDistance@8', '@SwitchScreen@4', '@TickAnimSequenceState@4', '@UnlinkListNode@4',
        '@UpdateFallenRiderRemount@4', '@UpdateNitroBoost@4', '@UpdateOpponentBehavior@4',
        '@UpdatePassiveEntityMotion@4', '@UpdateRacerAttackLaunch@4', '@UpdateRacerControlSim@4',
        '_CloseBroadcastSocket', '_CloseReceiveSocket', '_DAT_004c4300', '_GetPlayerDisplayName', '_GetRandomInt',
        '_GetSelectedPhonebookName', '_InitializeNetworkLayer', '_InitiateNetworkConnection', '_IsRaceActive',
        '_LoadBikerFrameTables', '_PopDialogCursor', '_ProcessNetworkTransmit', '_ProcessSerialNetwork',
        '_PushDialogCursor', '_RasterizeQuadQueue', '_ReleaseBikerFrameTables', '_ResetDialogFocus',
        '_ResetGlobalNetworkState', '_RosterDialogProc@16', '_ShowErrorMessage', '_ShowMessageDialog',
        '_ShowNetworkSetupDialog', '_ShutdownNetworkSockets', '_TeardownTelephonyLine', '_UpdateNetworkCounters',
        '__imp__DialogBoxParamA@20', '__imp__KillTimer@8', '__imp__LoadCursorA@8', '__imp__PostMessageA@16',
        '__imp__RegCloseKey@4', '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24', '__imp__RegSetValueExA@24',
        '__imp__SetCursor@4', '__imp__SetTimer@16', '_g_NetSendLock', '_g_PendingCopAnnouncement',
        '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_aBikerSheetAlloc', '_g_aCameraScrollBases', '_g_aNetRecvFork',
        '_g_aNetSendFork', '_g_aNetSendRaceCommand', '_g_aRaceCommandSlots', '_g_aRaceFinishOrder',
        '_g_aTopFourRaceResults', '_g_abBikeSpecDataTable', '_g_abFlatColorTextureChunk', '_g_abFloorLog2',
        '_g_abLocalPlayer', '_g_abNetHazardRecords', '_g_abNetLightRecords', '_g_abNetPaceCorrections',
        '_g_abNetPaceRecords', '_g_abNetRecvBikePos', '_g_abNetRecvDamagePackets', '_g_abNetRecvEjection',
        '_g_abNetRecvInput', '_g_abNetRecvRemount', '_g_abNetRecvRiderPos', '_g_abNetSendBikePos',
        '_g_abNetSendDamage', '_g_abNetSendEjection', '_g_abNetSendRemount', '_g_abNetSendRiderPos',
        '_g_abNetTrafficRecords', '_g_adwJitteredRacerSpecs', '_g_anCameraFrame', '_g_anRacerNameLocaleIds',
        '_g_anRenderCameraSnapshot', '_g_apVisibleEntities', '_g_bDemoMode', '_g_bEntityReleasePending', '_g_bHiRes',
        '_g_bPlayerFinishOrder', '_g_bPlayerHasFinished', '_g_bPreferVxdAllocation', '_g_bRaceChallengeInProgress',
        '_g_bRaceOver', '_g_dwCameraLift', '_g_dwCameraPullback', '_g_dwEntityBandFrame', '_g_dwLatencyProbeFrame',
        '_g_dwMainWindow', '_g_dwNetRemoteFrame', '_g_dwNetTrafficPending', '_g_dwRenderNodeCoordShift',
        '_g_dwRenderNodeCoordSnapMask', '_g_dwSessionCounter', '_g_nEntityScanResumeIndex', '_g_nEntityScanStart',
        '_g_nFinishLinePosition', '_g_nGameRaceState', '_g_nNearestRiderGap', '_g_nNetworkBikerMode',
        '_g_nNetworkTrafficEnabled', '_g_nRaceEndDelay', '_g_nRaceFinishCount', '_g_nRenderFarClip',
        '_g_nTrackPosition', '_g_nTrackScrollBase', '_g_pBikerSpriteFrameSheet', '_g_pCourseTree',
        '_g_pEntityMidBandCursor', '_g_pEntityRearBandCursor', '_g_pLocaleStrings', '_g_pNearestRider',
        '_g_pQuadQueueNextNode', '_g_pSceneRenderListHead', '_g_pSegmentTable', '_g_szLocalHostName',
        '_g_szQuickChatValueName',
    ), ()),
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
    out = DECOMP / 'build/relay-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'RELAYPROBE.obj'), str(DECOMP / 'tests/RELAYPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['SESSION', 'RENDERLIST', 'BIKEMOVE', 'RACEOWNERS', 'CAMSCROLL', 'RACEREPLICATION', 'OBJSCHED', 'NETMSGBSS', 'NETSTAGEQUEUEBSS', 'NETSTAGEQUEUEBSS2', 'NETSTAGEQUEUEBSS3', 'NETSTAGEQUEUEBSS4', 'NETSTAGEQUEUEBSS5', 'NETSTAGEQUEUEBSS6', 'NETDIRTYBSS', 'NETRELAYBSS', 'NETSTAGEQUEUEBSS7', 'NETRELAYBSS2', 'HUDCOMMON3', 'NETQUEUEINCOMMON3', 'NETQUEUEINCOMMON2', 'AIDRIVECOMMON']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'RELAYPROBE.exe'), str(out / 'RELAYPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'RELAYPROBE.exe'), str(retail)], cwd=out, check=True, timeout=300)


if __name__ == '__main__':
    main()
