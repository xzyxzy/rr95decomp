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
    'RACEMOVEPROBE.exe': ((
        '@AcquirePoolNode@4', '@ApplyBikeImpact@16', '@ComputeRacerViewAngles@12', '@CreateObjectPool@12',
        '@EndRaceWithOutcome@8', '@FreeListIfEmpty@4', '@InitializeList@4', '@LoadMafBankSync@8', '@PoolFree@4',
        '@PostMafBankRequest@12', '@PrependListNode@8', '@ResolveAnimFrameCel@16', '@ReturnAllNodesToPool@4',
        '@ReturnNodeToPool@4', '@SpawnHazardActor@20', '@UpdateRacerFinishDistance@4', '_DAT_0046dcd8',
        '_DAT_004c4300', '_GetRandomInt', '_g_aCameraScrollBases', '_g_aNetRecvFork', '_g_aNetRecvRaceCommand',
        '_g_aNetSendRaceCommand', '_g_aRaceCommandSlots', '_g_aRingSegments', '_g_apRacers', '_g_apRejoinEdges',
        '_g_bTileRenderingInitialized', '_g_pFinishWalkOrigin', '_g_pRejoinEdgeNodePool',
    ), (
        '@AdvanceEventState@8', '@AdvanceHazardState@8', '@AdvanceLaneState@8', '@AdvancePathState@8',
        '@AdvanceRejoinEdge@8', '@AdvanceResidencyState@8', '@AdvanceSceneryState@8', '@AdvanceShoulderState@8',
        '@AdvanceTileStrip@8', '@AdvanceTileTypeState@8', '@CreateEventState@8', '@CreateHazardState@8',
        '@CreateLaneState@8', '@CreatePathState@8', '@CreateResidencyState@12', '@CreateSceneryState@8',
        '@CreateShoulderState@8', '@CreateTileTypeState@8', '@GetEventData@20', '@GetEventFlags@4',
        '@GetLaneCounts@12', '@GetPathCurveAndGrade@12', '@GetPathElevation@4', '@GetShoulderData@16',
        '@InitEventState@12', '@InitHazardState@16', '@InitLaneState@12', '@InitPathState@12',
        '@InitResidencyState@12', '@InitSceneryState@12', '@InitShoulderState@12', '@InitTileTypeState@12',
        '@PlaceTileHazards@8', '@PlaceTileScenery@8', '@ProcessTileType@8', '@ReleaseTreeSnapshots@4',
        '@SetSceneryAndHazardHeights@4', '@UpdateRacerSteering@4', '@UpdateRacerVerticalMotion@4',
        '@UpdateTileRenderState@4', '_ReleaseRejoinEdges', '_SegmentUpdateStub', '_TileResidencyStub',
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
    out = DECOMP / 'build/racer-movement-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'RACEMOVEPROBE.obj'), str(DECOMP / 'tests/RACEMOVEPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['CAMSCROLL', 'BIKEPHYSICS',
               'TILESTATE', 'FIXMATH', 'ROADBUCKETCOMMON2', 'SEGRINGCOMMON', 'TILEBUILDCOMMON']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'RACEMOVEPROBE.exe'), str(out / 'RACEMOVEPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'RACEMOVEPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
