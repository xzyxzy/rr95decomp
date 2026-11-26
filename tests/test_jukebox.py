import hashlib
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, build_environment, msvc400
from forcedlink import run_pinned_link


# For each pinned probe: the symbols LINK leaves unresolved, which link to stubs forcedlink.py generates, then the
# symbols the probe defines ahead of an object's own definition, which link with -force:multiple. A probe not listed
# links as it is. The driver fails if either set changes.
FORCED_LINKS = {
    'JUKEPROBE.exe': ((
        '@AdvanceLevelOrGetModeScreen@4', '@CreateRiderDataPacket@8', '@InitControlConfigDialog@4',
        '@InitializeTextInput@12', '@RefreshDialogFocus@4', '@RestroomGoHome@4', '@RestroomOpenSoundMixDialog@4',
        '@StagePendingScreen@8', '_GetOpenFileNameA@4', '_GetSaveFileNameA@4', '_InitializeRacerSpecs',
        '_LoadUserSaveData', '_PopDialogCursor', '_PushDialogCursor', '_SaveGameData', '_g_abBikeTypeTable',
        '_g_abLocalPlayer', '_g_abRaceSelection', '_g_bHasJoinedNetwork', '_g_bIsNetworkHost', '_g_bUnsavedChanges',
        '_g_dwGameMode', '_g_dwMainWindow', '_g_hActiveDialog', '_g_nDialogExtent', '_g_szGamePath',
        '_g_szSaveFilePath',
    ), ('@PopupItemActivate@4',)),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = build_environment()
    out = DECOMP / 'build/jukebox-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'JUKEPROBE.obj'), str(DECOMP / 'tests/JUKEPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'JUKEPROBE.exe'), str(out / 'JUKEPROBE.obj')]
                    + [str(DECOMP / 'build' / (obj + '.obj')) for obj in ('RESTROOM', 'RESTROOMBSS', 'HUDBSS')]
                    + ['kernel32.lib', 'user32.lib', 'advapi32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'JUKEPROBE.exe'), str(retail)], cwd=out, check=True, timeout=180)


if __name__ == '__main__':
    main()
