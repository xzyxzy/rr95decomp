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
    # MIDIMUSIC owns the MIDI tables and carries the existing fail-fast
    # HandleMusicPlayback spy's uncalled production counterpart.
    'AUDIOPROBE.exe': ((
        '@CloseMappedFile@12', '@OpenMappedFile@12', '@RefreshDialogFocus@4',
        '_DirectSoundCreate@12', '_ShowErrorMessage', '__imp__GetKeyboardLayoutNameA@4', '__imp__GetKeyboardState@4',
        '__imp__PeekMessageA@20', '__imp__RegCloseKey@4', '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24',
        '__imp__RegSetValueExA@24', '_acmMetrics@12', '_g_JoystickCaps', '_g_abControlByVk', '_g_aszControlLabels',
        '_g_bBindingAnyButtonPressed', '_g_bSkipJoystickButtonsUp', '_g_bSwapSpeakers', '_g_pLocaleStrings',
        '_g_pRebindingItem',
        # OBJSCHED owns the frame words; its scheduler/scan functions are not called here.
        '@AcquirePoolNode@4', '@DetectCollisions@4', '@DispatchTileSpriteList@12', '@EmitTileHazards@16',
        '@FreeListIfEmpty@4', '@GetSurfaceHeightAtOffset@12', '@InitializeList@4', '@InsertSortedListNode@16',
        '@RecordRaceResult@20', '@ReturnNodeToPool@4', '@UnlinkListNode@4', '@UpdateRacerFinishDistance@4',
        '_AdjustRacerPacingByPlace', '_g_aTopFourRaceResults', '_g_anRacerNameLocaleIds', '_g_anRenderCameraSnapshot',
        '_g_apRacers', '_g_apVisibleEntities', '_g_bDemoMode', '_g_bHasJoinedNetwork', '_g_bIsNetworkHost',
        '_g_bPlayerFinishOrder', '_g_bPlayerFinishPlace', '_g_bPlayerHasFinished', '_g_dwCameraLift',
        '_g_dwCameraPullback', '_g_dwEntityBandFrame', '_g_dwFrameCounter', '_g_nGameRaceState', '_g_nMaxRacerCount',
        '_g_nNearestRiderGap', '_g_nRaceEndDelay', '_g_nRaceFinishCount', '_g_nRenderFarClip', '_g_nTrackPosition',
        '_g_nTrackScrollBase', '_g_pEntityMidBandCursor',
        '_g_pEntityRearBandCursor', '_g_pNearestRider',
    ), (
        '@CheckAudioStreamStatus@4', '@ControlAudioStream@16', '@HandleMusicPlayback@8', '@InitializeAudioPlayback@4',
        '@LoadSoundEffect@4', '@PlayAudioStream@20', '@StopAudioStream@4',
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
    out = DECOMP / 'build/audio-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'AUDIOPROBE.obj'), str(DECOMP / 'tests/AUDIOPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = [str(DECOMP / 'build' / (name + '.obj'))
               for name in ('MIDIMUSIC', 'INPUT', 'OBJSCHED', 'RACESOUND', 'SOUND',
                            'POOLBSS', 'MIDIPLAYBSS', 'RACESOUNDBSS', 'AUDIOEVTBSS', 'OBJSCHEDBSS', 'RACESOUNDCOMMON2', 'RACESOUNDCOMMON', 'MUSICTHREADCOMMON', 'SOUNDCOMMON', 'MIDIPLAYCOMMON', 'OBJSCHEDCOMMON4')]
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'AUDIOPROBE.exe'), str(out / 'AUDIOPROBE.obj'), *objects,
                     'kernel32.lib', 'winmm.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'AUDIOPROBE.exe'), str(retail)], cwd=out, check=True, timeout=60)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'MUSICVOLUMEPROBE.obj'), str(DECOMP / 'tests/MUSICVOLUMEPROBE.C')],
                   cwd=out, env=env, check=True)
    subprocess.run([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'MUSICVOLUMEPROBE.exe'), str(out / 'MUSICVOLUMEPROBE.obj')]
                   + [str(DECOMP / 'build' / (name + '.obj')) for name in ('MUSICTHREAD', 'MUSICTHREADBSS', 'MUSICTHREADCOMMON')]
                   + ['kernel32.lib', 'user32.lib', 'winmm.lib', 'libcmt.lib'],
                   cwd=out, env=env, check=True)
    subprocess.run([str(out / 'MUSICVOLUMEPROBE.exe'), str(retail)], cwd=out, check=True, timeout=60)


if __name__ == '__main__':
    main()
