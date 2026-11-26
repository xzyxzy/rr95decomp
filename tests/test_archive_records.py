import hashlib
import os
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, msvc400
from forcedlink import run_pinned_link


# RSRC also contains the lookup/slot implementations replaced by this probe's
# spies. Pin both those overrides and the uncalled archive helpers' imports.
FORCED_LINKS = {
    'ARCHIVEPROBE.exe': ((
        '@AllocPooledBuffer@16', '@DecompressAssetBlock@20', '@FreePooledBuffer@4', '@GetArchiveBlockAddress@8',
        '@PoolAlloc@4', '@PoolFree@4', '@ResetPooledAlloc@4', '@ResizeHeapBuffer@8', '_GetArchiveBlockPrefixSize',
        '_GetMafScratchBuffer',
    ), ('@AcquireArchiveIoSlot@8', '@FindResourceEntry@16')),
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
    out = DECOMP / 'build/archive-record-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'ARCHIVEPROBE.obj'), str(DECOMP / 'tests/ARCHIVEPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'ARCHIVEPROBE.exe'), str(out / 'ARCHIVEPROBE.obj'),
                     str(DECOMP / 'build/RSRC.obj'), str(DECOMP / 'build/POOLBSS.obj'),
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'ARCHIVEPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
