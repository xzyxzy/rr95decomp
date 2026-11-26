import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, msvc400


def main():
    options = argparse.ArgumentParser()
    options.add_argument('--only', choices=['tile-init', 'pool-scan'])
    args = options.parse_args()

    from reccmp.compare import Compare
    from reccmp.project.detect import argparse_add_project_target_args, argparse_parse_project_target
    from reccmp.types import ImageId

    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('\"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = dict(os.environ, INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/racer-flow-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    previous = Path.cwd()
    try:
        os.chdir(DECOMP / 'build')
        parser = argparse.ArgumentParser()
        argparse_add_project_target_args(parser)
        target = argparse_parse_project_target(parser.parse_args(['--target', 'ROADRASH']))
        comparison = Compare.from_target(target)
        lines = ['static const ImageBinding g_bindings[] = {']
        for entry in sorted(comparison._db.get_matches(), key=lambda item: item.orig_addr):
            size = entry.any_size(ImageId.RECOMP)
            lines.append('    {0x%08x, 0x%08x, 0x%x},' % (entry.orig_addr - 0x400000, entry.recomp_addr - 0x400000, size))
        lines.append('};')
        (out / 'FLOWMAP.H').write_text('\n'.join(lines) + '\n')
    finally:
        os.chdir(previous)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-W3', '-O2', '-G5', '-MT',
                    '-I' + str(out), '-Fo' + str(out / 'FLOWPROBE.obj'),
                    '-Fe' + str(out / 'FLOWPROBE.exe'), str(DECOMP / 'tests/FLOWPROBE.C'),
                    '-link', 'kernel32.lib'], cwd=out, env=env, check=True)
    command = [str(out / 'FLOWPROBE.exe'), str(retail), str(DECOMP / 'build/ROADRASH.EXE')]
    if args.only:
        command.append(args.only)
    subprocess.run(command, cwd=out, check=True, timeout=600)


if __name__ == '__main__':
    main()
