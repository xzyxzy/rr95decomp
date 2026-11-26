import hashlib
import os
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, msvc400
from forcedlink import run_pinned_link


FORCED_LINKS = {
    'ENTITYPROBE.exe': ((
        '@BuildAssetPath@12', '@BuildRosterTable@4', '@CalculateRacerFinishDistance@4', '@ClampRiderToWorldEdge@8',
        '@ClearRiderCommands@4', '@DeactivateNetworkRacer@4', '@DrawBikeSpritePasses@8',
        '@DrawRiderSpriteAndHazardEffect@8', '@FreeAssetCache@4', '@GetRiderDataByte@4',
        '@HandleBikeCollisionResponse@4', '@HandlePlayerRacerInput@4', '@HandleRacerBikeLeaveWorld@8',
        '@HandleRiderCollisionResponse@4', '@InitRacerAnimChannel@8', '@LoadTaggedChunk@12', '@OpenIndexedArchive@12',
        '@PlaceNodeAtNativeScale@12', '@PublishNitroParamsToGlobals@4', '@ReleaseGameResources@4',
        '@SelectPackRiderNameSet@4', '@SetLaneCruiseTargets@4', '@SetRacerTableReady@4', '@SetupOpponentAI@16',
        '@TickAnimSequenceState@4', '@UpdateBikeAnimation@4', '@UpdateOpponentBehavior@4', '@UpdateRacerMovement@4',
        '@UpdateRacerPhysicsFrame@4', '@UpdateRacerStateMachine@4', '@UpdateRemoteRider@4', '_ClearRacerAnimChunks',
        '_CountRiderDataEntries', '_GetNetworkClientCount', '_GetRandomInt', '_MarkRacerTableReady',
        '_ResetForkCommandIndex', '_g_RaceStateCritSec', '_g_abLocalPlayer', '_g_abNetworkRacerOwner',
        '_g_abRaceSelection', '_g_apBikeTypeSpecChunks', '_g_bCopNameIndex', '_g_dwGameMode', '_g_nNetworkBikerMode',
        '_g_nNextPaceFrame', '_g_pBikeSpecArchive',
    ), ()),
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
    out = DECOMP / 'build/entity-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'ENTITYPROBE.obj'), str(DECOMP / 'tests/ENTITYPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['OBJSCHED', 'RACERS', 'OBJLIST', 'OBJSCHEDBSS', 'OBJSCHEDCOMMON4', 'OBJSCHEDCOMMON3', 'OBJSCHEDCOMMON2', 'OBJSCHEDCOMMON', 'HUDCOMMON']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'ENTITYPROBE.exe'), str(out / 'ENTITYPROBE.obj'),
                    *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                    'kernel32.lib', 'libcmt.lib'], FORCED_LINKS,
                   cwd=out, env=env)
    subprocess.run([str(out / 'ENTITYPROBE.exe'), str(retail)], cwd=out, check=True, timeout=90)


if __name__ == '__main__':
    main()
