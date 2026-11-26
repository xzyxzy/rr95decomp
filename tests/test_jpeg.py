import argparse
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

from test_huffman import DECOMP, EXPECTED_HASH, GAME_DATA, msvc400

sys.path.insert(0, str(DECOMP / 'tools/filecheck'))
from pecoff import EXTERNAL, FUNCTION_TYPE, Obj
from forcedlink import run_pinned_link

# For each pinned probe: the symbols LINK leaves unresolved, which link to stubs forcedlink.py generates, then the
# symbols the probe defines ahead of an object's own definition, which link with -force:multiple. A probe not listed
# links as it is. The driver fails if either set changes.
FORCED_LINKS = {
    'JPEGPROBE.exe': ((
        '@BuildAssetPath@12', '@GetBikerName@4', '@GetRacerResponse@4', '@RefreshDialogFocus@4',
        '@ReservePoolScratch@4', '_LoadDashBackground', '_RefreshDialogMessage', '_RestorePoolScratchMark',
        '__imp__InvalidateRect@12', '__imp__LoadCursorA@8', '__imp__SetCursor@4', '__imp__ShowCursor@4',
        '_g_ScreenImageCache', '_g_abFullBrightPalette', '_g_abLocalPlayer', '_g_awRgb555ToPixel',
        '_g_bAlternateArtwork', '_g_bChatUsedMask', '_g_bHiRes', '_g_bInset', '_g_bScreenArtVariant',
        '_g_dwMainWindow', '_g_dwScreenHeight', '_g_dwScreenWidth', '_g_pBackBuffer', '_g_pBackBufferDDSurface',
        '_g_pBackupBuffer', '_g_pHudSurface', '_g_pMenuFrontSurface', '_g_pMeterSurface', '_g_pOverlaySurface',
        '_g_pPrimarySurface', '_g_pSceneSurface2', '_g_pSceneSurface3', '_g_pScreenPalette', '_g_szChatArtName',
        '_g_szGamePath', '_g_szScreenArtName',
    ), ()),
}

JPEG_UTILITY_FUNCTIONS = (
    ('@CeilDivide@8', 12), ('@AlignUp@8', 18), ('@CopyMemoryBlocks@24', 65),
    ('@jcopy_block_row@12', 25), ('@ClearMemoryBlock@8', 21),
)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--image', type=Path)
    args = parser.parse_args()
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('\"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = dict(os.environ, INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/jpeg-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    obj = Obj(DECOMP / 'build/jutils.obj')
    functions = tuple((s.name, obj.sections[s.section - 1].size) for s in obj.symbols
                      if s.storage == EXTERNAL and s.type == FUNCTION_TYPE and s.section > 0)
    assert functions == JPEG_UTILITY_FUNCTIONS, 'JPEG utility inventory or extents changed'
    assert not any(s.name == '.data' and s.raw for s in obj.sections), 'JPEG utilities absorbed writable game data'
    print('PASS: four retail IJG helpers and the retained block-row helper in jutils.', flush=True)

    from reccmp.compare import Compare
    from reccmp.project.detect import argparse_add_project_target_args, argparse_parse_project_target

    previous = Path.cwd()
    try:
        os.chdir(DECOMP / 'build')
        target_parser = argparse.ArgumentParser()
        argparse_add_project_target_args(target_parser)
        target = argparse_parse_project_target(target_parser.parse_args(['--target', 'ROADRASH']))
        comparison = Compare.from_target(target)
        matches = {entry.orig_addr: entry for entry in comparison._db.get_matches()}
        state_rvas = [format(matches[address].recomp_addr - 0x400000, 'x')
                      for address in (0x00426350, 0x0042a400)]
        upsample_rvas = [format(matches[address].recomp_addr - 0x400000, 'x')
                         for address in (0x004299a0, 0x00429f10, 0x0042a130, 0x0042a150,
                                         0x0042a250, 0x0042a240, 0x0042a490, 0x0042a390,
                                         0x0042a5a0, 0x0042a400, 0x0042a260)]
        scan_rva = format(matches[0x004280c0].recomp_addr - 0x400000, 'x')
        derived_rva = format(matches[0x00425930].recomp_addr - 0x400000, 'x')
        dct_rvas = [format(matches[address].recomp_addr - 0x400000, 'x')
                    for address in (0x004256a0, 0x0042c080, 0x0042be30, 0x0042b9b0,
                                    0x0042b240, 0x0042ad90, 0x0042a900)]
        tables = [
            (0x00462018, 128), (0x00462098, 64), (0x004620d8, 64), (0x00462118, 64),
            (0x00462348, 8), (0x00462350, 8), (0x00462358, 256), (0x00462458, 12),
            (0x00462468, 256), (0x00462568, 320),
        ]
        for address, size in tables:
            entry = matches[address]
            original = comparison.orig_bin.read(address, size)
            rebuilt = comparison.recomp_bin.read(entry.recomp_addr, size)
            assert len(original) == size and original == rebuilt, entry.name
        print('PASS: all 10 JPEG constant tables, 1,180 image bytes including zigzag padding.', flush=True)

        entry = matches[0x00462158]
        original_messages = struct.unpack('<119I', comparison.orig_bin.read(entry.orig_addr, 119 * 4))
        rebuilt_messages = struct.unpack('<119I', comparison.recomp_bin.read(entry.recomp_addr, 119 * 4))
        assert original_messages[-1] == rebuilt_messages[-1] == 0
        for index, (original_address, rebuilt_address) in enumerate(zip(original_messages[:-1], rebuilt_messages[:-1])):
            assert original_address and rebuilt_address, index
            original = comparison.orig_bin.read(original_address, 512).partition(b'\0')
            rebuilt = comparison.recomp_bin.read(rebuilt_address, 512).partition(b'\0')
            assert original[1] and rebuilt[1] and original[0] == rebuilt[0], index
        print('PASS: all 118 JPEG diagnostic messages and the null table terminator.', flush=True)
    finally:
        os.chdir(previous)

    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'JPEGDCTPROBE.obj'), str(DECOMP / 'tests/JPEGDCTPROBE.C')],
                   cwd=out, env=env, check=True)
    subprocess.run([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'JPEGDCTPROBE.exe'), str(out / 'JPEGDCTPROBE.obj'),
                    'kernel32.lib', 'libcmt.lib'], cwd=out, env=env, check=True)
    subprocess.run([str(out / 'JPEGDCTPROBE.exe'), str(retail),
                    str(DECOMP / 'build/ROADRASH.EXE'), *dct_rvas],
                   cwd=out, check=True, timeout=120)

    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'JPEGPROBE.obj'), str(DECOMP / 'tests/JPEGPROBE.C')],
                   cwd=out, env=env, check=True)
    # All four utility helpers come from JPEG.lib's jutils member. LoadImageFile lives in SCREENIMAGE.obj, whose
    # surface, cache and capture code the probe never calls; their references link to fail-fast stubs.
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'JPEGPROBE.exe'), str(out / 'JPEGPROBE.obj'),
                     str(DECOMP / 'build/SCREENIMAGE.obj'), str(DECOMP / 'build/JPEG.lib'),
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    images = [args.image.resolve()] if args.image else sorted(
        p for p in (GAME_DATA / 'IMAGES').rglob('*')
        if p.is_file() and p.suffix.lower() in ('.jpg', '.rri'))
    assert images, 'No real image assets available: set RR95_GAME_DATA to your game installation'
    manifest = out / 'images.txt'
    manifest.write_text(''.join(str(p.resolve()) + '\n' for p in images))
    subprocess.run([str(out / 'JPEGPROBE.exe'), str(retail), str(manifest)],
                   cwd=out, check=True, timeout=300)

    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'JPEGSTATEPROBE.obj'), str(DECOMP / 'tests/JPEGSTATEPROBE.C')],
                   cwd=out, env=env, check=True)
    subprocess.run([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'JPEGSTATEPROBE.exe'), str(out / 'JPEGSTATEPROBE.obj'),
                    'kernel32.lib', 'libcmt.lib'], cwd=out, env=env, check=True)
    subprocess.run([str(out / 'JPEGSTATEPROBE.exe'), str(retail),
                    str(DECOMP / 'build/ROADRASH.EXE'), *state_rvas],
                   cwd=out, check=True, timeout=120)

    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'JPEGUPSAMPLEPROBE.obj'), str(DECOMP / 'tests/JPEGUPSAMPLEPROBE.C')],
                   cwd=out, env=env, check=True)
    subprocess.run([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'JPEGUPSAMPLEPROBE.exe'), str(out / 'JPEGUPSAMPLEPROBE.obj'),
                    'kernel32.lib', 'libcmt.lib'], cwd=out, env=env, check=True)
    subprocess.run([str(out / 'JPEGUPSAMPLEPROBE.exe'), str(retail),
                    str(DECOMP / 'build/ROADRASH.EXE'), *upsample_rvas],
                   cwd=out, check=True, timeout=120)

    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'JPEGSCANPROBE.obj'), str(DECOMP / 'tests/JPEGSCANPROBE.C')],
                   cwd=out, env=env, check=True)
    subprocess.run([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'JPEGSCANPROBE.exe'), str(out / 'JPEGSCANPROBE.obj'),
                    'kernel32.lib', 'libcmt.lib'], cwd=out, env=env, check=True)
    subprocess.run([str(out / 'JPEGSCANPROBE.exe'), str(retail),
                    str(DECOMP / 'build/ROADRASH.EXE'), scan_rva],
                   cwd=out, check=True, timeout=120)

    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'JPEGHUFFPROBE.obj'), str(DECOMP / 'tests/JPEGHUFFPROBE.C')],
                   cwd=out, env=env, check=True)
    subprocess.run([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'JPEGHUFFPROBE.exe'), str(out / 'JPEGHUFFPROBE.obj'),
                    'kernel32.lib', 'libcmt.lib'], cwd=out, env=env, check=True)
    subprocess.run([str(out / 'JPEGHUFFPROBE.exe'), str(retail),
                    str(DECOMP / 'build/ROADRASH.EXE'), derived_rva],
                   cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
