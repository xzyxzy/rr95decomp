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
    'SURFPROBE.exe': ((
        '@BlitRemappedSkinBitmap@4', '@CharacterToRacerIndex@4', '@CloseDialogSession@4', '@CreateRiderDataPacket@8',
        '@DispatchKeyCommand@4', '@HandleDialogKeyboard@12', '@InitializeDialogState@4', '@InitializeTextInput@12',
        '@PlayVideoClip@12', '@PoolAlloc@4', '@PoolFree@4', '@ReservePoolScratch@4', '@RestroomOpenSoundMixDialog@4',
        '@SelectRiderSlot@4', '@SendRiderPacket@4', '@SendRiderStatusMessage@20', '@SetPoolArenaEnabled@4',
        '@jpeg_create_decompress@4', '@jpeg_destroy_decompress@4', '@jpeg_finish_decompress@4', '@jpeg_read_header@8',
        '@jpeg_read_scanlines@12', '@jpeg_start_decompress@4', '@jpeg_std_error@4', '@jpeg_stdio_src@8',
        '_DrawTexturedQuad', '_GetOpenFileNameA@4', '_GetPoolArenaEnabled', '_GetSaveFileNameA@4',
        '_HandleRosterFinalize', '_InitializeRacerSpecs', '_LoadUserSaveData', '_PauseGameLoop', '_RenderHUD',
        '_RestorePoolScratchMark', '_SaveGameData', '_ShowErrorMessage', '__imp__RegCloseKey@4',
        '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24', '__imp__RegSetValueExA@24',
        '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '__imp__joyReleaseCapture@4', '__imp__joySetCapture@16',
        '_g_JoystickCaps', '_g_SaveFileDialog', '_g_abBikeSpecDataTable', '_g_abBikeTypeTable', '_g_abControlByVk',
        '_g_abRaceSelection', '_g_abRiderStatsTable', '_g_aszControlLabels', '_g_auMusicMessageIds',
        '_g_bAlternateArtwork', '_g_bChatState', '_g_bChatUsedMask', '_g_bDemoMode', '_g_bHiResBikers',
        '_g_bMiniDash', '_g_bOpponentList', '_g_bScreenArtVariant', '_g_bUnsavedChanges', '_g_dwMusicThreadId',
        '_g_dwPendingNextScreen', '_g_dwRenderBottom', '_g_dwRenderLeftBound', '_g_dwRenderPitch', '_g_dwRenderTop',
        '_g_dwRenderWidth', '_g_dwVideoMode', '_g_hActiveDialog', '_g_hInstance', '_g_manoControls', '_g_nClipHighX',
        '_g_nClipHighY', '_g_nClipLowX', '_g_nClipLowY', '_g_nCountdownRemaining', '_g_nCountdownStart',
        '_g_nGameRaceState', '_g_nManoControlCount', '_g_nMaxRacerCount', '_g_nNetworkChatControlCount',
        '_g_nQuickChatControlCount', '_g_pFrameBuffer', '_g_pPlayerRacer', '_g_pPrimaryDDSurface',
        '_g_pQuadQueueNextNode', '_g_pRebindingItem', '_g_pVersionString', '_g_pfnPopupApply', '_g_quickChatControls',
        '_g_szBikerFileExt', '_g_szDuelVideoLabel', '_g_szEmpty', '_g_szJessieVideoLabel', '_g_szTextInputBuffer',
    ), ('@LoadBitmapToSurface@16', '@LoadScreenImage@4', '@RebindControls@4', '@RefreshDialogFocus@4')),
    'CACHEPROBE.exe': ((
        '@GetBikerName@4', '@GetRacerResponse@4', '@RefreshDialogFocus@4', '@ReservePoolScratch@4',
        '@jpeg_create_decompress@4', '@jpeg_destroy_decompress@4', '@jpeg_finish_decompress@4', '@jpeg_read_header@8',
        '@jpeg_read_scanlines@12', '@jpeg_start_decompress@4', '@jpeg_std_error@4', '@jpeg_stdio_src@8',
        '_LoadDashBackground', '_RefreshDialogMessage', '_RestorePoolScratchMark', '_g_abFullBrightPalette',
        '_g_abLocalPlayer', '_g_bAlternateArtwork', '_g_bChatUsedMask', '_g_bHiRes', '_g_bInset',
        '_g_bScreenArtVariant', '_g_dwMainWindow', '_g_dwScreenHeight', '_g_dwScreenWidth', '_g_pBackBuffer',
        '_g_pBackBufferDDSurface', '_g_pHudSurface', '_g_pMenuFrontSurface', '_g_pMeterSurface', '_g_pOverlaySurface',
        '_g_pPrimarySurface', '_g_pSceneSurface2', '_g_pSceneSurface3', '_g_pScreenPalette', '_g_szGamePath',
    ), ('@LoadImageFile@12',)),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('\"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = build_environment()
    out = DECOMP / 'build/surface-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    suites = {
        'SURFPROBE': ['INPUT', 'SCREENIMAGE',
                      'RESTROOM', 'MENUSCREENS',
                      'RACENAME', 'LOCLIB', 'FONTNAMES', 'HUDDRAW', 'RACENAMEBSS', 'SURFLOCKBSS', 'SCREENARTBSS2', 'BACKRESTBSS', 'ROOTWINDOWBSS', 'ROOTWINDOWBSS2', 'ROOTWINDOWBSS3', 'DIALDRAWBSS', 'ROOTWINDOWBSS4', 'ROOTWINDOWBSS5', 'SCREENFLOWBSS', 'LOCLIBBSS', 'HUDDRAWBSS', 'NETQUEUEINCOMMON3'],
        'CACHEPROBE': ['SCREENIMAGE', 'SURFLOCKBSS', 'SCREENARTBSS2', 'BACKRESTBSS'],
    }
    for probe, objects in suites.items():
        subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                        '-Fo' + str(out / (probe + '.obj')), str(DECOMP / 'tests' / (probe + '.C'))],
                       cwd=out, env=env, check=True)
        run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                         '-out:' + str(out / (probe + '.exe')), str(out / (probe + '.obj'))]
                        + [str(DECOMP / 'build' / (name + '.obj')) for name in objects]
                        + ['kernel32.lib', 'user32.lib', 'gdi32.lib', 'libcmt.lib'],
                        FORCED_LINKS, cwd=out, env=env)
        subprocess.run([str(out / (probe + '.exe')), str(retail)], cwd=out, check=True, timeout=90)


if __name__ == '__main__':
    main()
