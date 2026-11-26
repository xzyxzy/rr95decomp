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
    'PIXELPROBE.exe': ((
        '@BuildAssetPath@12', '@GetBikerName@4', '@GetRacerResponse@4', '@RefreshDialogFocus@4',
        '@ReservePoolScratch@4', '@jpeg_create_decompress@4', '@jpeg_destroy_decompress@4',
        '@jpeg_finish_decompress@4', '@jpeg_read_header@8', '@jpeg_read_scanlines@12', '@jpeg_start_decompress@4',
        '@jpeg_std_error@4', '@jpeg_stdio_src@8', '_LoadDashBackground', '_RefreshDialogMessage',
        '_RestorePoolScratchMark', '__imp__InvalidateRect@12', '__imp__LoadCursorA@8', '__imp__SetCursor@4',
        '__imp__ShowCursor@4', '_g_abFullBrightPalette', '_g_abLocalPlayer', '_g_bAlternateArtwork',
        '_g_bChatUsedMask', '_g_bHiRes', '_g_bInset', '_g_bScreenArtVariant', '_g_dwMainWindow', '_g_dwScreenHeight',
        '_g_dwScreenWidth', '_g_pBackBuffer', '_g_pBackBufferDDSurface', '_g_pHudSurface', '_g_pMeterSurface',
        '_g_pOverlaySurface', '_g_pPrimarySurface', '_g_pSceneSurface2', '_g_pSceneSurface3', '_g_pScreenPalette',
        '_g_szGamePath',
    ), ()),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = build_environment()
    out = DECOMP / 'build/pixel-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'PIXELPROBE.obj'), str(DECOMP / 'tests/PIXELPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'PIXELPROBE.exe'), str(out / 'PIXELPROBE.obj'),
                     str(DECOMP / 'build/SCREENIMAGE.obj'), str(DECOMP / 'build/BACKRESTBSS.obj'), str(DECOMP / 'build/SCREENARTBSS2.obj'), str(DECOMP / 'build/SURFLOCKBSS.obj'), 'kernel32.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'PIXELPROBE.exe'), str(retail)], cwd=out, check=True, timeout=30)


if __name__ == '__main__':
    main()
