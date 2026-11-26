import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

DECOMP = Path(__file__).resolve().parents[1]
GAME_DATA = Path(os.environ.get('RR95_GAME_DATA', DECOMP / 'game-data'))
EXPECTED_HASH = '73d7f9744b5b1a9482b3909950cdf3fe34119fe13d023b031e9c6739a60f18a2'

# SDK-dependent probes use the same include precedence as build.bat and regmodel.
sys.path.insert(0, str(DECOMP / 'tools' / 'regmodel'))
from toolchain import environment as build_environment, msvc400


def table(text, name):
    body = re.search(r'\b' + name + r'\[\d+\]\s*=\s*\{([^}]+)\}', text).group(1)
    return [int(value, 0) for value in re.findall(r'0x[0-9a-fA-F]+|\d+', body)]


def encode(tokens, mode, dictionary_bits, tables):
    data = bytearray([mode, dictionary_bits])
    output = bytearray()
    accumulator = 0
    count = 0

    def put(value, width):
        nonlocal accumulator, count
        accumulator |= value << count
        count += width
        while count >= 8:
            data.append(accumulator & 255)
            accumulator >>= 8
            count -= 8

    for token in tokens:
        if isinstance(token, int):
            put(0, 1)
            put(tables['g_awLiteralCodes'][token], tables['g_abLiteralCodeLengths'][token]) if mode else put(token, 8)
            output.append(token)
            continue
        length, distance = token
        assert 2 <= length <= 518 and 0 < distance <= len(output)
        value = length - 2
        symbol = next(i for i, base in enumerate(tables['g_awLengthBase'])
                      if base <= value < base + (1 << tables['g_abLengthExtraBits'][i]))
        put(1, 1)
        put(tables['g_abLengthCodes'][symbol], tables['g_abLengthCodeLengths'][symbol])
        put(value - tables['g_awLengthBase'][symbol], tables['g_abLengthExtraBits'][symbol])
        low_bits = 2 if length == 2 else dictionary_bits
        high = (distance - 1) >> low_bits
        assert high < 64
        put(tables['g_abDistCodes'][high], tables['g_abDistCodeLengths'][high])
        put((distance - 1) & ((1 << low_bits) - 1), low_bits)
        for _ in range(length):
            output.append(output[-distance])
    put(1, 1)
    put(tables['g_abLengthCodes'][15], tables['g_abLengthCodeLengths'][15])
    put(255, 8)
    if count:
        data.append(accumulator & 255)
    return bytes(data) + b'\0\0\0', bytes(output)


def main():
    user_config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', user_config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    image = retail.read_bytes()
    assert hashlib.sha256(image).hexdigest() == EXPECTED_HASH, 'Retail binary identity changed'
    nt = struct.unpack_from('<I', image, 60)[0]
    optional = nt + 24
    section_table = optional + struct.unpack_from('<H', image, nt + 20)[0]
    sections = [struct.unpack_from('<IIII', image, section_table + i * 40 + 8)
                for i in range(struct.unpack_from('<H', image, nt + 6)[0])]
    specs = [('g_abDistCodeLengths', 0x477650, 64, 1), ('g_abDistCodes', 0x477690, 64, 1),
             ('g_abLengthExtraBits', 0x4776d0, 16, 1), ('g_awLengthBase', 0x4776e0, 16, 2),
             ('g_abLengthCodeLengths', 0x477700, 16, 1), ('g_abLengthCodes', 0x477710, 16, 1),
             ('g_abLiteralCodeLengths', 0x477720, 256, 1), ('g_awLiteralCodes', 0x477820, 256, 2)]
    header = (DECOMP / 'src/HUFFTAB.H').read_text()
    tables = {}
    for name, address, size, width in specs:
        values = table(header, name)
        raw = struct.pack('<' + ('B' if width == 1 else 'H') * len(values), *values)
        rva = address - 0x400000
        offset = next(start + rva - va for vs, va, rs, start in sections if va <= rva < va + vs)
        assert len(values) == size and raw == image[offset:offset + len(raw)], name
        tables[name] = values

    tools = msvc400()
    env = os.environ.copy()
    env.update(INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/huffman-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'HUFFPROBE.obj'), str(DECOMP / 'tests/HUFFPROBE.C')],
                   cwd=out, env=env, check=True)
    subprocess.run([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'HUFFPROBE.exe'), str(out / 'HUFFPROBE.obj'),
                    str(DECOMP / 'build/HUFFMAN.obj'), str(DECOMP / 'build/IMPLODE.obj'),
                    'kernel32.lib', 'libcmt.lib'],
                   cwd=out, env=env, check=True)

    cases = []
    for mode in (0, 1):
        for bits in (4, 5, 6):
            data, expected = encode([], mode, bits, tables)
            cases.append((f'empty-{mode}-{bits}', data, expected, 0))
            tokens = list(bytes(range(256)) * 16)
            tokens += [(2, i * 4 + 1) for i in range(64)]
            tokens += [(3 + i * 8, (i << bits) + 1) for i in range(64)]
            tokens += [(518, 1)] * 24
            data, expected = encode(tokens, mode, bits, tables)
            cases.append((f'matches-{mode}-{bits}', data, expected, 0))
        data, expected = encode([65] * 4095 + [(518, 1)], mode, 6, tables)
        cases.append((f'boundary-match-{mode}', data, expected, 0))
        data, expected = encode(list(bytes(range(256)) * 40), mode, 6, tables)
        cases.append((f'literals-{mode}', data, expected, 0))
        cases.append((f'end-at-eof-{mode}', data[:-3], expected, 0))
        cases.append((f'truncated-{mode}', data[:3001], None, 4))
    for size in range(5):
        cases.append((f'short-{size}', bytes(size), None, 3))
    cases += [('invalid-mode', bytes([2, 4, 0, 0, 0]), None, 2),
              ('dictionary-small', bytes([0, 3, 0, 0, 0]), None, 1),
              ('dictionary-large', bytes([0, 7, 0, 0, 0]), None, 1),
              ('invalid-both', bytes([2, 3, 0, 0, 0]), None, 1)]
    for name, data, expected, result in cases:
        input_path = out / (name + '.bin')
        input_path.write_bytes(data)
        expected_path = out / (name + '.expected')
        if expected is not None:
            expected_path.write_bytes(expected)
        subprocess.run([str(out / 'HUFFPROBE.exe'), str(retail), str(input_path),
                        str(expected_path) if expected is not None else '-', str(result)],
                       cwd=out, check=True, timeout=30)
    print(f'PASS: {len(cases)} fixtures, {len(cases) * 8} paired retail/C runs; all 976 table bytes verified')


if __name__ == '__main__':
    main()
