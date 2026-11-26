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
    'GEOMPROBE.exe': ((
        '@AcquirePoolNode@4', '@CreateObjectPool@12', '@FreeListIfEmpty@4', '@InitializeList@4', '@PrependListNode@8',
        '@ReturnAllNodesToPool@4', '@ReturnNodeToPool@4', '@SendForkCommand@12', '@SpawnHazardActor@20',
        '_g_aRingSegments', '_g_apRejoinEdges', '_g_pRejoinEdgeNodePool',
    ), (
        '@AdvanceRejoinEdge@8', '@AdvanceTileStrip@8', '@BindChannelNode@12', '@CreateStrip@12', '@GetLaneCounts@12',
        '@GetShoulderData@16', '@PlaceTileHazards@8', '@ProcessTileType@8', '_ReleaseRejoinEdges',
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
    out = DECOMP / 'build/geometry-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'GEOMPROBE.obj'), str(DECOMP / 'tests/GEOMPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['FIXMATH', 'TILESTATE', 'TRACKGRAPHBSS', 'TILEBUILDCOMMON3', 'TILEBUILDCOMMON']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'GEOMPROBE.exe'), str(out / 'GEOMPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'GEOMPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
