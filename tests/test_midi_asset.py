import hashlib
import os
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, GAME_DATA, msvc400
from forcedlink import run_pinned_link


# For each pinned probe: the symbols LINK leaves unresolved, which link to stubs forcedlink.py generates, then the
# symbols the probe defines ahead of an object's own definition, which link with -force:multiple. A probe not listed
# links as it is. The driver fails if either set changes.
FORCED_LINKS = {
    # MIDIMUSIC owns the MIDI tables. Its uncalled playback body adds
    # five references; retain the original asset cases and the exact link set.
    'MIDIASSETPROBE.exe': ((
        '@BuildAssetPath@12', '_AweManager@16', '_ShowErrorMessage', '__imp__midiOutPrepareHeader@12',
        '__imp__midiOutReset@4', '__imp__midiOutSetVolume@8', '__imp__midiOutUnprepareHeader@12',
        '__imp__midiStreamClose@4', '__imp__midiStreamOpen@24', '__imp__midiStreamOut@12', '__imp__midiStreamPause@4',
        '__imp__midiStreamProperty@12', '__imp__midiStreamRestart@4', '_g_SoundEffectTable', '_g_aMixerRows',
        '_g_abLocalPlayer', '_g_pLocaleStrings',
    ), ('@StartMidiStream@8', '_ShutdownMidiMusic')),
    'MUSICINITPROBE.exe': ((
        '@CloseMappedFile@12', '@OpenMappedFile@12', '_g_adwAudioQueue',
    ), ('@LoadAndPlayMidiSong@4', '@QueueAudioEvent@12', '_DequeueAudioEvent', '_ShutdownMidiMusic')),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('\"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = dict(os.environ, INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/midi-asset-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'MIDIASSETPROBE.obj'), str(DECOMP / 'tests/MIDIASSETPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'MIDIASSETPROBE.exe'), str(out / 'MIDIASSETPROBE.obj')]
                    + [str(DECOMP / 'build' / (name + '.obj')) for name in ['MIDIMUSIC', 'MIDIPLAYBSS', ]]
                    + ['kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    assets = sorted(p for p in (GAME_DATA / 'AUDIO/MUSIC').glob('*')
                    if p.is_file() and p.suffix.lower() == '.mid')
    assert assets, 'No real MIDI assets available: set RR95_GAME_DATA to your game installation'
    manifest = out / 'assets.txt'
    manifest.write_text(''.join(str(p.resolve()) + '\n' for p in assets))
    subprocess.run([str(out / 'MIDIASSETPROBE.exe'), str(retail), str(manifest)],
                   cwd=out, check=True, timeout=120)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'MUSICINITPROBE.obj'), str(DECOMP / 'tests/MUSICINITPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'MUSICINITPROBE.exe'), str(out / 'MUSICINITPROBE.obj')]
                    + [str(DECOMP / 'build' / (name + '.obj')) for name in ['MIDIMUSIC', 'RACESOUND', 'MIDIPLAYBSS', 'RACESOUNDBSS', 'OBJSCHEDBSS']]
                    + ['kernel32.lib', 'winmm.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'MUSICINITPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
