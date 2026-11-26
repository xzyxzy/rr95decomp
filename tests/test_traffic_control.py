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
    'TRAFFICCTLPROBE.exe': ((
        '@ApplyBikeImpact@16', '@BroadcastNetworkDirty@8', '@BuildAssetPath@12', '@BuildRosterTable@4',
        '@ComputeRacerViewAngles@12', '@DrawBikeSpritePasses@8', '@DrawRiderSpriteAndHazardEffect@8',
        '@EndRaceWithOutcome@8', '@FindCombatTarget@4', '@FindRacerById@4', '@FixupDataPointers@4',
        '@FixupRelativePointers@4', '@FreeAssetCache@4', '@GetRiderDataByte@4', '@HandleBikeCollisionResponse@4',
        '@HandlePlayerRacerInput@4', '@HandleRacerStateAhead@4', '@HandleRacerStateBlock@4',
        '@HandleRacerStateChaseKeepSpeed@4', '@HandleRacerStateChaseMaxSpeed@4', '@HandleRacerStateCombatFollow@4',
        '@HandleRacerStateCruise@4', '@HandleRacerStateIdleNop@4', '@HandleRacerStateThrownNop@4',
        '@HandleRiderCollisionResponse@4', '@InitRacerAnimChannel@8', '@IsNetworkClientRacing@4',
        '@LoadPreparedArchive@8', '@LoadRacerPositionData@8', '@LoadTaggedChunk@12', '@LocalRiderDistanceStub@4',
        '@MarkNetworkDirtyExtended@16', '@MarkNetworkDirtyPerRider@12', '@OpenIndexedArchive@12',
        '@PlaceNodeAtNativeScale@12', '@PoolAlloc@4', '@PoolFree@4', '@ProcessCombatInteraction@4',
        '@PublishNitroParamsToGlobals@4', '@ReleaseGameResources@4', '@ResetRiderState@4', '@ResolveAnimFrameCel@16',
        '@SelectPackRiderNameSet@4', '@SelectRacerState@4', '@SetLaneCruiseTargets@4',
        '@SetObstacleAvoidanceTargets@4', '@SetRacerAnimation@8', '@SetRacerNextAnimation@8', '@SetRacerTableReady@4',
        '@StartRiderAttack@12', '@SteerRemoteRacer@4', '@SyncRacerPosition@4', '@TakeReceivedRacerInput@4',
        '@UpdateFallenRiderRemount@4', '@UpdateNitroBoost@4', '@UpdateOpponentBehavior@4',
        '@UpdateRacerAttackLaunch@4', '_BroadcastPositionUpdates', '_ClearRacerAnimChunks', '_CountRiderDataEntries',
        '_DAT_004c4300', '_GetNetworkClientCount', '_IsRacerTableReady', '_MarkRacerTableReady', '_g_CourseDataNames',
        '_g_RaceStateCritSec', '_g_aCameraScrollBases', '_g_aNetIncomingOwnerRequest', '_g_aNetRecvFork',
        '_g_aNetRecvRaceCommand', '_g_aNetSendFork', '_g_aNetSendRaceCommand', '_g_aRaceCommandSlots',
        '_g_abBikeSpecDataTable', '_g_abLocalPlayer', '_g_abNetRecvEjection', '_g_abRaceSelection',
        '_g_adwJitteredRacerSpecs', '_g_adwTrafficTypeFlags', '_g_apBikeTypeSpecChunks', '_g_bHiResCars',
        '_g_bPreferVxdAllocation', '_g_dwGameMode', '_g_nNetworkBikerMode', '_g_pBikeSpecArchive', '_g_pCourseTree',
    ), (
        '@GetTrafficVehicleFlags@4', '@InitializeTrafficVehicleAnim@8', '@SelectRacerAnimFrame@8',
        '@SendForkChoice@12', '@SpawnCopRacer@8', '@UpdateHazardActor@4', '@UpdateRacerFinishDistance@4',
        '@UpdateRacerSteering@4', '@UpdateRacerVerticalMotion@4', '_AdjustRacerPacingByPlace',
        '_ClearTrafficArtSlots', '_IsCopAnnouncementPending', '_LoadCourseTrafficArt',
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
    out = DECOMP / 'build/traffic-control-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'TRAFFICCTLPROBE.obj'), str(DECOMP / 'tests/TRAFFICCTLPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['RACEOWNERS', 'OBJSCHED', 'RACERS', 'TRAFFICLIGHT',
               'CAMSCROLL', 'COPTRANSBSS', 'BIKEMOVE', 'FIXMATH', 'OBJQUERY',
               'TRAFFIC', 'CARANIM', 'BIKEPHYSICS', 'PEDSTRN', 'OBJSCHEDBSS', 'HUDDRAWBSS', 'NETQUEUEINCOMMON3', 'OBJSCHEDCOMMON4', 'OBJSCHEDCOMMON3', 'OBJSCHEDCOMMON2', 'OBJSCHEDCOMMON', 'ROADBUCKETCOMMON2', 'PEDSTRNCOMMON', 'HUDCOMMON', 'TRAFFICCOMMON5', 'TRAFFICCOMMON4', 'TRAFFICCOMMON3', 'TRAFFICCOMMON2', 'TRAFFICCOMMON', 'TILEBUILDCOMMON3', 'TILEBUILDCOMMON2']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'TRAFFICCTLPROBE.exe'), str(out / 'TRAFFICCTLPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'TRAFFICCTLPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
