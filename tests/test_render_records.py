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
    'RENDERRECPROBE.exe': ((
        '@AbsDifference@8', '@BuildAssetPath@12', '@CreateBikeRiderPair@28', '@DrawBikeSpritePasses@8',
        '@DrawRiderSpriteAndHazardEffect@8', '@EndRaceWithOutcome@8', '@FindCombatTarget@4',
        '@FindEntityOfKindAheadOrBehind@16', '@FreeBikerSheetBuffer@4', '@GetCameraScrollBase@4', '@GetMafEntry@8',
        '@GetRootFamilyEntry@4', '@HandleBikeCollisionResponse@4', '@HandleRacerStateAhead@4',
        '@HandleRacerStateBlock@4', '@HandleRacerStateChaseKeepSpeed@4', '@HandleRacerStateChaseMaxSpeed@4',
        '@HandleRacerStateCombatFollow@4', '@HandleRacerStateCruise@4', '@HandleRacerStateIdleNop@4',
        '@HandleRacerStateThrownNop@4', '@HandleRiderCollisionResponse@4', '@IsAttackAnimPlaying@4',
        '@IsFirstPixelZero@4', '@IsNetworkClientRacing@4', '@LoadRacerPositionData@8', '@LoadSpriteSheetMip@12',
        '@LocalRiderDistanceStub@4', '@MarkRacerFinished@4', '@PoolAlloc@4', '@PrepareResourceNode@12',
        '@ProcessCombatInteraction@4', '@QueueAudioEvent@12', '@ReleaseGameResources@4', '@ResetRiderState@4',
        '@ScheduleEntityPoolReturn@4', '@SelectRacerState@4', '@SendCopAnnouncement@4', '@SendRaceStateChange@8',
        '@SetCopReleasePending@4', '@SetLaneCruiseTargets@4', '@SetNetworkTransition@12',
        '@SetObstacleAvoidanceTargets@4', '@SetRacerAnimation@8', '@SetRacerNextAnimation@8', '@SetRiderAnimNext@8',
        '@StartRiderAttack@12', '@SteerRemoteRacer@4', '@StepTileByDistance@8', '@SyncRacerPosition@4',
        '@TakeReceivedRacerInput@4', '@TickAnimSequenceState@4', '@UpdateFallenRiderRemount@4', '@UpdateNitroBoost@4',
        '@UpdateOpponentBehavior@4', '@UpdatePassiveEntityMotion@4', '@UpdateRacerAttackLaunch@4',
        '@UpdateRacerControlSim@4', '@UpdateRacerReadyState@8', '_ClearCopInWorldBits', '_GetNetworkClientCount',
        '_GetRandomInt', '_IsCopAnnouncementPending', '_LoadBikerFrameTables', '_LockNetworkState',
        '_PublishCopState', '_ReleaseBikerFrameTables', '_ResetCopAfterBust', '_g_RaceSyncLock', '_g_aNetRecvFork',
        '_g_abBikeSpecDataTable', '_g_abLocalPlayer', '_g_abNetRecvEjection', '_g_abNetworkRacerOwner',
        '_g_adwJitteredRacerSpecs', '_g_anCameraFrame', '_g_anRacerNameLocaleIds', '_g_apRacers',
        '_g_awClientInWorldMasks', '_g_bHasJoinedNetwork', '_g_bHiRes', '_g_bIsNetworkHost', '_g_bPlayerFinishPlace',
        '_g_bPreferVxdAllocation', '_g_dwFrameCounter', '_g_nFinishLinePosition', '_g_nGameRaceState',
        '_g_pCourseTree',
    ), ('@LinkRenderNode@8',)),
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
    out = DECOMP / 'build/render-record-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'RENDERRECPROBE.obj'), str(DECOMP / 'tests/RENDERRECPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'RENDERRECPROBE.exe'), str(out / 'RENDERRECPROBE.obj')]
                    + [str(DECOMP / 'build' / (name + '.obj')) for name in
                       ('RENDERLIST',  'BIKEMOVE', 'ROADSIDESPRITE', 'RENDERLISTBSS')]
                    + ['kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'RENDERRECPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
