import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import sys

from test_huffman import DECOMP, EXPECTED_HASH

sys.path[:0] = [str(DECOMP / 'tools/filecheck'), str(DECOMP / 'tools/regmodel')]
from pecoff import Image
from toolchain import environment, msvc400, retail


def metadata_fixture(link_time, resource_time):
    # A metadata-only PE fixture, never executed and not a copy of the game.
    data = bytearray(0x400)
    struct.pack_into('<H', data, 0, 0x5a4d)
    struct.pack_into('<I', data, 0x3c, 0x80)
    data[0x80:0x84] = b'PE\0\0'
    struct.pack_into('<HHIIIHH', data, 0x84, 0x14c, 1, link_time, 0, 0, 224, 0)
    struct.pack_into('<H', data, 0x98, 0x10b)
    struct.pack_into('<II', data, 0x98 + 96 + 2 * 8, 0x1000, 0x200)
    data[0x178:0x180] = b'.rsrc\0\0\0'
    struct.pack_into('<IIII', data, 0x180, 0x200, 0x1000, 0x200, 0x200)
    struct.pack_into('<I', data, 0x204, resource_time)
    return data


def main():
    reference = retail()
    assert hashlib.sha256(reference.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = environment()
    protected = [DECOMP / 'Makefile', tools / 'bin/link.exe', tools / 'bin/cvtres.exe',
                 tools / 'redist/msvcrt40.dll']
    before = {path: hashlib.sha256(path.read_bytes()).hexdigest() for path in protected}
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    clock = DECOMP / 'build/clock/clock.exe'
    original = Image(reference)
    original_times = [struct.unpack_from('<I', original.data, offset)[0] for offset in original.time_fields()]
    assert len(original_times) == 26, 'Retail has %d timestamp fields' % len(original_times)
    builds = (('Shipping', DECOMP / 'build/ROADRASH.EXE'), ('Debug-twin', DECOMP / 'build/debug/ROADRASH.EXE'))
    for label, path in builds:
        rebuilt = Image(path)
        rebuilt_times = [struct.unpack_from('<I', rebuilt.data, offset)[0] for offset in rebuilt.time_fields()]
        assert rebuilt_times == original_times, label + ' timestamps differ from retail'
    for path in (reference, *(path for _, path in builds)):
        subprocess.run([str(clock), '--check', str(path)], check=True)

    out = DECOMP / 'build' / 'clock probe'
    out.mkdir(exist_ok=True)
    fixture = out / 'metadata.bin'
    for label, data, status in (
            ('correct', metadata_fixture(original_times[0], original_times[1]), 0),
            ('link mismatch', metadata_fixture(0, original_times[1]), 1),
            ('resource mismatch', metadata_fixture(original_times[0], 0), 1),
            ('truncated', b'MZ', 2)):
        fixture.write_bytes(data)
        result = subprocess.run([str(clock), '--check', str(fixture)])
        assert result.returncode == status, 'Metadata-check status: ' + label
    cycle = metadata_fixture(original_times[0], original_times[1])
    struct.pack_into('<H', cycle, 0x20e, 1)
    struct.pack_into('<II', cycle, 0x210, 1, 0x80000000)
    fixture.write_bytes(cycle)
    assert subprocess.run([str(clock), '--check', str(fixture)]).returncode == 2, 'Resource cycle was not rejected'

    probe = out / 'CLOCKPROBE.exe'
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-W3', '-O2', '-G5', '-MT', '-DWIN32',
                    '-Fo' + str(out / 'CLOCKPROBE.obj'), '-Fe' + str(probe),
                    str(DECOMP / 'tests/CLOCKPROBE.C')], cwd=out, env=env, check=True)
    for args, status in ((['exit', '0'], 0), (['exit', '7'], 7),
                         (['quote', 'argument with spaces'], 0),
                         (['exception'], 0), (['breakpoint'], 0), (['thread'], 0), (['child'], 0)):
        result = subprocess.run([str(clock), str(probe), *args], capture_output=True, text=True,
                                errors='replace', timeout=30)
        assert result.returncode == status, 'Debugger changed %r: %s%s' % (args, result.stdout, result.stderr)

    unsupported = out / 'link.exe'
    shutil.copyfile(probe, unsupported)
    result = subprocess.run([str(clock), str(unsupported), 'exit', '0'], capture_output=True, text=True,
                            errors='replace', timeout=30)
    assert result.returncode != 0 and 'unsupported LINK' in result.stderr, 'Unrecognized linker was instrumented'
    assert all(hashlib.sha256(path.read_bytes()).hexdigest() == digest for path, digest in before.items()), \
        'Clock integration changed a period tool file or the game Makefile'
    assert (DECOMP / 'build/linkbin/link.exe').read_bytes() == (tools / 'bin/link.exe').read_bytes(), \
        'The staged linker is not the unchanged period executable'
    assert (DECOMP / 'build/linkbin/msvcrt40.dll').read_bytes() == (tools / 'redist/msvcrt40.dll').read_bytes(), \
        'The staged CRT is not the unchanged period DLL'
    print('PASS: all 26 timestamps equal retail in the shipping exe and its debug twin; tool files and Makefile unchanged')
    print('PASS: metadata validation, quoting, exit status, handled exceptions, breakpoints, threads and child processes')


if __name__ == '__main__':
    main()
