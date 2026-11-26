import binascii
import hashlib
import os
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, encode, table, msvc400


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = dict(os.environ, INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/decode-context-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'DECODEPROBE.obj'), str(DECOMP / 'tests/DECODEPROBE.C')],
                   cwd=out, env=env, check=True)
    subprocess.run([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'DECODEPROBE.exe'), str(out / 'DECODEPROBE.obj')]
                   + [str(DECOMP / 'build' / (name + '.obj')) for name in
                      ('DECOMPRESS', 'HUFFMAN', 'IMPLODE', 'RACERSBSS', 'BINDUIBSS')]
                   + ['kernel32.lib', 'libcmt.lib'], cwd=out, env=env, check=True)
    probe = str(out / 'DECODEPROBE.exe')
    subprocess.run([probe, str(retail)], cwd=out, check=True, timeout=120)

    header = (DECOMP / 'src/HUFFTAB.H').read_text()
    names = ('g_awLiteralCodes', 'g_abLiteralCodeLengths', 'g_awLengthBase',
             'g_abLengthExtraBits', 'g_abLengthCodes', 'g_abLengthCodeLengths',
             'g_abDistCodes', 'g_abDistCodeLengths')
    tables = {name: table(header, name) for name in names}
    cases = []
    for mode in (0, 1):
        for bits in (4, 5, 6):
            for label, tokens in (
                ('empty', []),
                ('stream', list(bytes(range(256)) * 40) + [(518, 1)] * 12),
            ):
                data, expected = encode(tokens, mode, bits, tables)
                cases.append((f'{label}-{mode}-{bits}', data, expected, 0))
    cases += [('short', b'', None, 3),
              ('invalid-mode', bytes([2, 4, 0, 0, 0]), None, 2),
              ('invalid-dictionary', bytes([0, 3, 0, 0, 0]), None, 1)]
    for name, data, expected, result in cases:
        input_path = out / (name + '.bin')
        expected_path = out / (name + '.expected')
        input_path.write_bytes(data)
        if expected is not None:
            expected_path.write_bytes(expected)
        crc = binascii.crc32(expected) if expected is not None else 0
        subprocess.run([probe, str(retail), str(input_path),
                        str(expected_path) if expected is not None else '-',
                        f'{crc:08x}', str(result)], cwd=out, check=True, timeout=120)
    print(f'PASS: {len(cases)} decoder context fixtures, {len(cases) * 4} paired chain runs')


if __name__ == '__main__':
    main()
