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
    'SPRITEPROBE.exe': ((
        '@ApplyBikeImpact@16', '@EndRaceWithOutcome@8', '@FreeBikerSheetBuffer@4', '@FreeLocalizedStrings@8',
        '@InitializePixelFormatTable@4', '@LatchForkBranch@4', '@LoadChatMessages@4', '@LoadLocalizedString@4',
        '@LoadLocalizedStrings@12', '@LoadMixerSettings@4', '@LoadSpriteSheetMip@12', '@PlayVideoClip@12',
        '@ReadAssetHeader@8', '@RefreshDialogFocus@4', '@RestoreBackBuffer@8', '@SendForkChoice@12',
        '@SetControlFont@4', '@SetNetworkTimeout@4', '@StartRaceFromCourseSelect@4', '@StopMusicThread@4',
        '@SwitchScreen@4', '@ThrowRiderFromBike@16', '_DAT_0046dcd8', '_DirectDrawCreate@12', '_FindGameCdRoot',
        '_HandleRaceTransition', '_InitializePoolArena', '_InitializeScreenScratchBuffers', '_LoadBikerFrameTables',
        '_LoadLocaleFonts', '_LoadLocaleLibrary', '_LoadUserSaveData', '_MainDialogProc@16', '_RashInfoWndProc@16',
        '_RashRootWndProc@16', '_RasterizeQuadQueue', '_RegisterMusicThreadMessages', '_ReleaseBikerFrameTables',
        '_ReleaseLocaleFonts', '_ReleasePoolArena', '_RunGameLoop', '_SetupRaceEnvironment', '_ShowErrorMessage',
        '_ShutdownRaceState', '_ShutdownSubsystems', '_StartTimerEvent', '_StopTimerEvent', '__imp__CreateFontA@56',
        '__imp__CreateWindowExA@48', '__imp__DestroyWindow@4', '__imp__DialogBoxParamA@20',
        '__imp__DispatchMessageA@4', '__imp__DrawTextA@20', '__imp__EndDialog@8', '__imp__GetDlgItem@8',
        '__imp__GetKeyboardLayoutNameA@4', '__imp__GetKeyboardState@4', '__imp__GetMessageA@16',
        '__imp__GetStockObject@4', '__imp__InitCommonControls@0', '__imp__IsDlgButtonChecked@8',
        '__imp__LoadCursorA@8', '__imp__LoadIconA@8', '__imp__MoveWindow@24', '__imp__PeekMessageA@20',
        '__imp__RegCloseKey@4', '__imp__RegEnumKeyExA@32', '__imp__RegEnumValueA@32', '__imp__RegOpenKeyExA@20',
        '__imp__RegQueryValueExA@24', '__imp__RegSetValueExA@24', '__imp__RegisterClassA@4', '__imp__SelectObject@8',
        '__imp__SetBkMode@8', '__imp__SetCursor@4', '__imp__SetTextColor@8', '__imp__SetWindowTextA@8',
        '__imp__ShowCursor@4', '__imp__ShowWindow@8', '__imp__SystemParametersInfoA@16', '__imp__TranslateMessage@4',
        '__imp__UpdateWindow@4', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '_g_JoystickCaps',
        '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_aBikerSheetAlloc', '_g_aInitialBlankPalette',
        '_g_abControlByVk', '_g_abFlatColorTextureChunk', '_g_abFullBrightPalette', '_g_abHalfBrightPalette',
        '_g_abNetPaceCorrections', '_g_abNetworkRacerOwner', '_g_aszControlLabels', '_g_bBindingAnyButtonPressed',
        '_g_bChatState', '_g_bMiniDash', '_g_bScreenSaverWasActive', '_g_bSkipJoystickButtonsUp',
        '_g_dwRenderNodeCoordShift', '_g_dwRenderNodeCoordSnapMask', '_g_hAudioSyncSemaphore', '_g_nHorizonHeight',
        '_g_pBikerSpriteFrameSheet', '_g_pDirectDraw', '_g_pQuadQueueNextNode', '_g_pRebindingItem',
        '_g_pSceneRenderListHead', '_g_pszLocaleBuffer', '_g_szGamePath',
    ), (
        '@BuildSceneRenderList@4', '@GetMafEntry@8', '@MoveRacerForward@12', '@ReleaseGameResources@4',
        '@UpdateHazardActor@4', '@UpdatePassiveEntityMotion@4', '_FinalizeCourseTree', '_LoadBikerSpriteData',
        '_ReleaseBikerSpriteData',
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
    out = DECOMP / 'build/sprite-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'SPRITEPROBE.obj'), str(DECOMP / 'tests/SPRITEPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['FIXMATH', 'DISPCEL', 'VIEWWIDTH', 'SCENEPROJ', 'TRAFFICLIGHT', 'RENDERLIST', 'COURSE', 'GAMEFREE', 'COURSETABLES',
               'VIEWANGLE', 'CARANIM', 'ANIMLOOK',
               'MAF', 'COURSETREE', 'COURSETREEBSS', 'INPUT', 'OBJQUERY', 'PEDSTRN', 'BIKEPHYSICS', 'RACERVIS',
               'COURSEBSS', 'MAFBSS', 'MAFBSS2', 'MAFBSS3', 'HUDDRAWBSS', 'DISPCELBSS', 'ROADBUCKETCOMMON2', 'ROADBUCKETCOMMON', 'PEDSTRNCOMMON', 'NETSOCKCOMMON', 'LEVELRENDERCOMMON', 'RACERVISCOMMON31', 'RACERVISCOMMON30', 'RACERVISCOMMON29', 'RACERVISCOMMON28', 'RACERVISCOMMON27', 'RACERVISCOMMON26', 'RACERVISCOMMON25', 'RACERVISCOMMON24', 'RACERVISCOMMON23', 'RACERVISCOMMON22', 'RACERVISCOMMON21', 'RACERVISCOMMON20', 'RACERVISCOMMON19', 'RACERVISCOMMON18', 'RACERVISCOMMON17', 'RACERVISCOMMON16', 'RACERVISCOMMON15', 'RACERVISCOMMON14', 'RACERVISCOMMON13', 'RACERVISCOMMON12', 'RACERVISCOMMON11', 'RACERVISCOMMON10', 'RACERVISCOMMON9', 'RACERVISCOMMON8', 'RACERVISCOMMON7', 'RACERVISCOMMON6', 'RACERVISCOMMON5', 'RACERVISCOMMON4', 'RACERVISCOMMON3', 'RACERVISCOMMON2', 'RACERVISCOMMON', 'CARANIMCOMMON', 'HUDCOMMON', 'BIKEMOVECOMMON', 'FRAMEPUBLISHCOMMON', 'MAFCOMMON', 'DRIVECTRLCOMMON', 'DISPCELCOMMON', 'REJOINEDGECOMMON', 'TILEBUILDCOMMON3', 'TILEBUILDCOMMON2']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'SPRITEPROBE.exe'), str(out / 'SPRITEPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'SPRITEPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
