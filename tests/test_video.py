import hashlib
import os
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, msvc400
from forcedlink import run_pinned_link


FORCED_LINKS = {
    'VIDPROBE.exe': ((
        '@InitializeAudioFormat@4', '@InitializeDirectSound@4', '_MusicThreadProc@4', '_g_bDirectSoundReady',
        '_g_dwMainWindow', '_g_hAudioSyncSemaphore', '_g_hMusicStreamThread',
    ), ('@StartMusicThread@4',)),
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
    out = DECOMP / 'build/video-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'VIDPROBE.obj'), str(DECOMP / 'tests/VIDPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = [str(DECOMP / 'build' / (name + '.obj'))
               for name in ('VIDEO', 'NETLAYERBSS6', 'VIDEOBSS')]
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'VIDPROBE.exe'), str(out / 'VIDPROBE.obj'), *objects,
                     'kernel32.lib', 'user32.lib', 'winmm.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'VIDPROBE.exe'), str(retail)], cwd=out, check=True, timeout=60)


if __name__ == '__main__':
    main()
