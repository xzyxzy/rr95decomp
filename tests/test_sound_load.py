import hashlib
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, GAME_DATA, build_environment, msvc400
from forcedlink import run_pinned_link


# For each pinned probe: the symbols LINK leaves unresolved, which link to stubs forcedlink.py generates, then the
# symbols the probe defines ahead of an object's own definition, which link with -force:multiple. A probe not listed
# links as it is. The driver fails if either set changes.
FORCED_LINKS = {
    'SOUNDLOADPROBE.exe': ((
        '@RefreshDialogFocus@4', '_DirectSoundCreate@12', '__imp__GetKeyboardLayoutNameA@4', '__imp__GetKeyboardState@4',
        '__imp__PeekMessageA@20', '__imp__RegCloseKey@4', '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24',
        '__imp__RegSetValueExA@24', '_g_JoystickCaps', '_g_abControlByVk', '_g_aszControlLabels',
        '_g_bBindingAnyButtonPressed', '_g_bSkipJoystickButtonsUp', '_g_bSwapSpeakers', '_g_dwMainWindow',
        '_g_pRebindingItem',
        # OBJSCHED owns the frame words; its scheduler/scan functions are not called here.
        '@AcquirePoolNode@4', '@DetectCollisions@4', '@DispatchTileSpriteList@12', '@EmitTileHazards@16',
        '@FreeListIfEmpty@4', '@GetSurfaceHeightAtOffset@12', '@InitializeList@4', '@InsertSortedListNode@16',
        '@RecordRaceResult@20', '@ReturnNodeToPool@4', '@UnlinkListNode@4', '@UpdateRacerFinishDistance@4',
        '_AdjustRacerPacingByPlace', '_g_aTopFourRaceResults', '_g_anCameraFrame', '_g_anRacerNameLocaleIds',
        '_g_anRenderCameraSnapshot', '_g_apRacers', '_g_apVisibleEntities', '_g_bDemoMode',
        '_g_bEntityReleasePending', '_g_bHasJoinedNetwork', '_g_bIsNetworkHost', '_g_bPlayerFinishOrder',
        '_g_bPlayerFinishPlace', '_g_bPlayerHasFinished', '_g_dwCameraLift', '_g_dwCameraPullback',
        '_g_dwEntityBandFrame', '_g_dwFrameCounter', '_g_nEntityScanResumeIndex', '_g_nEntityScanStart',
        '_g_nGameRaceState', '_g_nMaxRacerCount', '_g_nNearestRiderGap', '_g_nRaceEndDelay', '_g_nRaceFinishCount',
        '_g_nRenderFarClip', '_g_nTrackPosition', '_g_nTrackScrollBase', '_g_pCopRacer',
        '_g_pEntityMidBandCursor', '_g_pEntityRearBandCursor', '_g_pNearestRider',
        '_g_pPlayerRacer', '_g_pSegmentTable',
    ), ()),
    # MIDIMUSIC also supplies stream/AWE procedures; keep both existing fail-fast
    # spies ahead of the uncalled production bodies. The strict first link measures
    # the additional mapping, WinMM and AWE references from the joined object.
    'MIXPROBE.exe': ((
        '@CloseMappedFile@12', '@OpenMappedFile@12', '_AweManager@16', '_ShowErrorMessage',
        '__imp__midiOutPrepareHeader@12', '__imp__midiOutReset@4', '__imp__midiOutSetVolume@8',
        '__imp__midiOutUnprepareHeader@12', '__imp__midiStreamClose@4', '__imp__midiStreamOpen@24',
        '__imp__midiStreamOut@12', '__imp__midiStreamPause@4', '__imp__midiStreamProperty@12',
        '__imp__midiStreamRestart@4', '_g_dwAweDevice', '_g_pLocaleStrings',
    ), ('@HandleMusicPlayback@8', '_ShutdownMidiMusic')),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('\"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = build_environment()
    out = DECOMP / 'build/sound-load-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'SOUNDLOADPROBE.obj'), str(DECOMP / 'tests/SOUNDLOADPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'SOUNDLOADPROBE.exe'), str(out / 'SOUNDLOADPROBE.obj')]
                    + [str(DECOMP / 'build' / (name + '.obj')) for name in ['INPUT', 'OBJSCHED', 'SOUND', 'POOLBSS', 'RACESOUNDCOMMON2', 'RACESOUNDCOMMON', 'MUSICTHREADCOMMON', 'SOUNDCOMMON', 'MIDIPLAYCOMMON', 'OBJSCHEDCOMMON4', ]]
                    + ['kernel32.lib', 'winmm.lib', 'msacm32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    waves = sorted(p for p in (GAME_DATA / 'AUDIO/EFFECTS').rglob('*')
                   if p.is_file() and p.suffix.lower() == '.wav')
    assert waves, 'No real sound effect assets available: set RR95_GAME_DATA to your game installation'
    invalid = out / 'invalid.wav'
    invalid.write_bytes(b'not a wave file')
    manifest = out / 'waves.txt'
    manifest.write_text(''.join(str(p.resolve()) + '\n' for p in [*waves, invalid, out / 'missing.wav']))
    subprocess.run([str(out / 'SOUNDLOADPROBE.exe'), str(retail), str(manifest)],
                   cwd=out, check=True, timeout=180)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'MIXPROBE.obj'), str(DECOMP / 'tests/MIXPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'MIXPROBE.exe'), str(out / 'MIXPROBE.obj')]
                    + [str(DECOMP / 'build' / (name + '.obj')) for name in ['MIDIMUSIC', 'RACESOUND', 'RACESOUNDBSS', 'AUDIOEVTBSS', 'OBJSCHEDBSS']]
                    + ['kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'MIXPROBE.exe'), str(retail)], cwd=out, check=True, timeout=90)


if __name__ == '__main__':
    main()
