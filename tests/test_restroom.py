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
    'RESTPROBE.exe': ((
        '@AdvanceLevelOrGetModeScreen@4', '@BuildAssetPath@12', '@GetScreenArtName@12', '@PlayVideoClip@12',
        '@RefreshDialogFocus@4', '@RestoreBackBuffer@8', '@StagePendingScreen@8', '_GetOpenFileNameA@4',
        '_GetSaveFileNameA@4', '_HandleMusicChangeMessage@12', '_InitializeRacerSpecs', '_LoadUserSaveData',
        '_PopDialogCursor', '_PushDialogCursor', '_RefreshDialogMessage', '_SaveGameData', '_g_abBikeTypeTable',
        '_g_abRaceSelection', '_g_auMusicMessageIds', '_g_bHiRes', '_g_bHiResBikers', '_g_bInset',
        '_g_dwCurrentSongIndex', '_g_dwMainWindow', '_g_dwMusicThreadId', '_g_dwVideoMode', '_g_hActiveDialog',
        '_g_nSelectedMusicGroup', '_g_pBackBuffer', '_g_pLocaleStrings', '_g_szBikerFileExt', '_g_szGamePath',
        '_g_szSaveFilePath',
    ), (
        '@ChangeGameMode@4', '@ConfirmAndStartRace@4', '@RestroomDone@4', '@RestroomLoadGame@4', '@SaveCurrentGame@4',
        '@SaveGameToFile@4', '@SelectPlayerLevel@4', '_ConfirmSaveBeforeLeaving',
    )),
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
    out = DECOMP / 'build/restroom-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    for name, objects in [('RESTPROBE', ['RESTROOM', 'RESTROOMBSS', 'HUDBSS']),
                          ('MIXERPROBE', ['MIXERUI'])]:
        subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                        '-Fo' + str(out / (name + '.obj')), str(DECOMP / 'tests' / (name + '.C'))],
                       cwd=out, env=env, check=True)
        run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                         '-out:' + str(out / (name + '.exe')), str(out / (name + '.obj'))]
                        + [str(DECOMP / 'build' / (obj + '.obj')) for obj in objects]
                        + ['kernel32.lib', 'user32.lib', 'advapi32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
        args = [str(retail)]
        if name == 'MIXERPROBE':
            args.append(str(DECOMP / 'build/ROADRASH.EXE'))
        subprocess.run([str(out / (name + '.exe')), *args], cwd=out, check=True, timeout=180)


if __name__ == '__main__':
    main()
