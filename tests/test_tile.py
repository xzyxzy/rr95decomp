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
    'TILEPROBE.exe': ((
        '@SendForkCommand@12', '@SpawnHazardActor@20', '_g_aRingSegments',
    ), (
        '@AdvanceTileStrip@8', '@BindChannelNode@12', '@ComputeArcTanAngle@4', '@CreateStrip@12', '@GetLaneCounts@12',
        '@GetShoulderData@16', '@PlaceTileHazards@8', '@ProcessTileType@8', '@UpdateTileRenderState@4',
        '_ReleaseRejoinEdges',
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
    out = DECOMP / 'build/tile-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'TILEPROBE.obj'), str(DECOMP / 'tests/TILEPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['OBJLIST', 'TILESTATE', 'FIXMATH', 'TRACKGRAPHBSS', 'TILEBUILDCOMMON3', 'TILEBUILDCOMMON']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'TILEPROBE.exe'), str(out / 'TILEPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'TILEPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
