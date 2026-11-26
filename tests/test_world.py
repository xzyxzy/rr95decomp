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
    'WORLDPROBE.exe': ((
        '@AbsDifference@8', '@AcquirePoolNode@4', '@AllocateEntity@20', '@ApplyBikeImpact@16', '@ApplyHazardPacket@4',
        '@ApplyInWorldMaskSnapshot@4', '@ApplyRacerOwnerSnapshot@4', '@ApplyReceivedRemount@4',
        '@ApplyTrafficHeadingFromOffset@16', '@ApplyTrafficLightPacket@4', '@BroadcastNetworkMessage@16',
        '@BroadcastStateChange@4', '@BuildAnimTableFromIdList@16', '@BuildAssetPath@12', '@CalculateFollowSpeed@40',
        '@ComputeRacerViewAngles@12', '@EmitTrackSpriteQuad@28', '@EncodeRenderDimensions@4', '@EndRaceWithOutcome@8',
        '@FindEntityOfKindInLane@20', '@FindEntityOfKindToward@16', '@FindTrafficLightById@8', '@FixupDataPointers@4',
        '@FixupRelativePointers@4', '@FreeAssetCache@4', '@FreeListIfEmpty@4', '@GetDistanceToward@12',
        '@GetMafEntry@8', '@GetRootFamilyEntry@4', '@HandleCopReleaseRecord@4', '@HandleOwnerAssign@4',
        '@HandleOwnerRequest@4', '@HandleRacerStatusRecord@4', '@InitializeList@4', '@IsFirstPixelZero@4',
        '@IsNetworkClientRacing@4', '@LoadMafBankSync@8', '@LoadPreparedArchive@8', '@LoadTaggedChunk@12',
        '@PoolAlloc@4', '@PoolFree@4', '@PostMafBankRequest@12', '@PrepareResourceNode@12', '@PrependListNode@8',
        '@ProcessRaceCommand@8', '@ProcessTrafficZoneRecord@8', '@ResolveAnimFrameCel@16', '@ReturnAllNodesToPool@4',
        '@ReturnNodeToPool@4', '@SendForkCommand@12', '@SendMessageToRider@12', '@SetChallengePair@12',
        '@SetChallengeState@4', '@SpawnHazardActor@20', '@TransmitRosterUpdate@4', '_ClearCopInWorldBits',
        '_ClearRosterBuffers', '_DAT_0046dcd8', '_GetNetworkClientCount', '_InitializeRosterGlobals',
        '_LockNetworkState', '_ReleaseCopRacer', '_SendInWorldMaskSnapshot', '_SendRaceChallenge',
        '_SendRacerOwnerSnapshot', '_UpdateNetworkCounters', '_g_CourseDataNames', '_g_NetSendLock',
        '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_TileStripForwardTraversal', '_g_TileStripReverseTraversal',
        '_g_aNetIncomingOwnerRequest', '_g_aNetRecvFork', '_g_aNetRecvRaceCommand', '_g_aNetSendFork',
        '_g_aNetSendRaceCommand', '_g_aRingSegments', '_g_aTrafficAnimFrames', '_g_aTrafficLightKindFlags',
        '_g_abLocalPlayer', '_g_abNetLightRecords', '_g_abNetPaceRecords', '_g_abNetQueueHazard',
        '_g_abNetQueueLight', '_g_abNetQueueTrafficSnapshots', '_g_abNetRecvBikePos', '_g_abNetRecvDamagePackets',
        '_g_abNetRecvEjection', '_g_abNetRecvInput', '_g_abNetRecvRemount', '_g_abNetRecvRiderPos',
        '_g_abNetRelayOwnerAssign', '_g_abNetSendBikePos', '_g_abNetSendDamage', '_g_abNetSendEjection',
        '_g_abNetSendInputRecords', '_g_abNetSendRemount', '_g_abNetSendRiderPos', '_g_abRaceSelection',
        '_g_adwTrafficTypeFlags', '_g_anCameraFrame', '_g_apRejoinEdges', '_g_bHiResCars', '_g_bPreferVxdAllocation',
        '_g_bTileRenderingInitialized', '_g_bTrackWalkCompleted', '_g_dwInputMask', '_g_dwLatencyProbeFrame',
        '_g_dwNetRemoteFrame', '_g_dwNetTrafficPending', '_g_nFinishLinePosition', '_g_nNetworkTransport',
        '_g_nTrackPosition', '_g_pDefaultRenderTemplate', '_g_pFinishWalkOrigin', '_g_pRejoinEdgeNodePool',
    ), (
        '@BindRoadsideSprites@8', '@CalculateRacerSpeed@4', '@GetTrafficVehicleFlags@4',
        '@InitializeTrafficVehicleAnim@8', '@LatchForkBranch@4', '@SendHazardSnapshot@8',
        '@SendTrafficLightSnapshot@16', '@SendTrafficSnapshot@8', '@UpdateRacerSteering@4',
        '@UpdateRacerVerticalMotion@4', '_ClearTrafficArtSlots', '_LoadCourseTrafficArt',
    )),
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
    out = DECOMP / 'build/world-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'WORLDPROBE.obj'), str(DECOMP / 'tests/WORLDPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['BIKEPHYSICS', 'FIXMATH', 'TILESTATE', 'RACEREPLICATION', 'LEVELRENDER', 'ROADSIDESPRITE', 'TRAFFIC', 'CARANIM', 'NETSTAGEQUEUEBSS', 'NETSTAGEQUEUEBSS2', 'NETSTAGEQUEUEBSS3', 'NETSTAGEQUEUEBSS4', 'NETSTAGEQUEUEBSS5', 'NETSTAGEQUEUEBSS6', 'NETRELAYBSS', 'NETSTAGEQUEUEBSS7', 'NETRELAYBSS2', 'HUDDRAWBSS', 'TEXVIEWCOMMON', 'NETQUEUEINCOMMON3', 'PEDSTRNCOMMON', 'LEVELRENDERCOMMON3', 'LEVELRENDERCOMMON2', 'LEVELRENDERCOMMON', 'TRAFFICCOMMON5', 'TRAFFICCOMMON4', 'TRAFFICCOMMON3', 'TRAFFICCOMMON2', 'TRAFFICCOMMON']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'WORLDPROBE.exe'), str(out / 'WORLDPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'WORLDPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
