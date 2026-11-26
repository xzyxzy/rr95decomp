import hashlib
import os
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, msvc400


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('\"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = dict(os.environ, INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/roster-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'ROSTERPROBE.obj'), str(DECOMP / 'tests/ROSTERPROBE.C')],
                   cwd=out, env=env, check=True)
    subprocess.run([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'ROSTERPROBE.exe'), str(out / 'ROSTERPROBE.obj')]
                   + [str(DECOMP / 'build' / (obj + '.obj')) for obj in
                      ('ROSTERUI', 'ROSTERUI', 'ROSTERUI', 'ROSTERUI', 'ROSTERUIBSS', 'NETQUEUEINCOMMON3')]
                   + ['kernel32.lib', 'user32.lib', 'advapi32.lib', 'libcmt.lib'], cwd=out, env=env, check=True)
    subprocess.run([str(out / 'ROSTERPROBE.exe'), str(retail), str(DECOMP / 'build/ROADRASH.EXE')],
                   cwd=out, check=True, timeout=180)


if __name__ == '__main__':
    main()
