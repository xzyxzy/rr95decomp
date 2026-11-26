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
    'SCENERYPROBE.exe': ((
        '@BuildAssetPath@12', '@FreeBikerSheetBuffer@4', '@FreeLocalizedStrings@8', '@InitializePixelFormatTable@4',
        '@LoadChatMessages@4', '@LoadControlSettings@4', '@LoadLocalizedString@4', '@LoadLocalizedStrings@12',
        '@LoadMixerSettings@4', '@LoadSpriteSheetMip@12', '@PlayVideoClip@12', '@ReadAssetHeader@8',
        '@RestoreBackBuffer@8', '@SetControlFont@4', '@SetNetworkTimeout@4', '@StartRaceFromCourseSelect@4',
        '@StopMusicThread@4', '@SwitchScreen@4', '_DetectKeyboardLayout', '_DirectDrawCreate@12', '_FindGameCdRoot',
        '_HandleRaceTransition', '_InitializePoolArena', '_InitializeScreenScratchBuffers', '_LoadBikerFrameTables',
        '_LoadLocaleFonts', '_LoadLocaleLibrary', '_LoadUserSaveData', '_MainDialogProc@16', '_RashInfoWndProc@16',
        '_RashRootWndProc@16', '_RasterizeQuadQueue', '_RegisterMusicThreadMessages', '_ReleaseBikerFrameTables',
        '_ReleaseLocaleFonts', '_ReleasePoolArena', '_RunGameLoop', '_SetupRaceEnvironment', '_ShowErrorMessage',
        '_ShutdownRaceState', '_ShutdownSubsystems', '_StartTimerEvent', '_StopTimerEvent', '__imp__CreateFontA@56',
        '__imp__CreateWindowExA@48', '__imp__DestroyWindow@4', '__imp__DialogBoxParamA@20',
        '__imp__DispatchMessageA@4', '__imp__DrawTextA@20', '__imp__EndDialog@8', '__imp__GetDlgItem@8',
        '__imp__GetMessageA@16', '__imp__GetStockObject@4', '__imp__InitCommonControls@0',
        '__imp__IsDlgButtonChecked@8', '__imp__LoadCursorA@8', '__imp__LoadIconA@8', '__imp__MoveWindow@24',
        '__imp__PeekMessageA@20', '__imp__RegCloseKey@4', '__imp__RegEnumKeyExA@32', '__imp__RegEnumValueA@32',
        '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24', '__imp__RegSetValueExA@24',
        '__imp__RegisterClassA@4', '__imp__SelectObject@8', '__imp__SetBkMode@8', '__imp__SetCursor@4',
        '__imp__SetTextColor@8', '__imp__SetWindowTextA@8', '__imp__ShowCursor@4', '__imp__ShowWindow@8',
        '__imp__SystemParametersInfoA@16', '__imp__TranslateMessage@4', '__imp__UpdateWindow@4', '_g_NetSendLock',
        '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_aBikerSheetAlloc', '_g_aInitialBlankPalette',
        '_g_abFlatColorTextureChunk', '_g_abFullBrightPalette', '_g_abHalfBrightPalette', '_g_abLocalPlayer',
        '_g_bChatState', '_g_bMiniDash', '_g_bScreenSaverWasActive', '_g_dwRenderNodeCoordShift',
        '_g_dwRenderNodeCoordSnapMask', '_g_hAudioSyncSemaphore', '_g_nHorizonHeight', '_g_nMaxRacerCount',
        '_g_pBikerSpriteFrameSheet', '_g_pDirectDraw', '_g_pQuadQueueNextNode', '_g_pSceneRenderListHead',
        '_g_pszLocaleBuffer', '_g_szGamePath', '_g_szSaveFilePath',
    ), ('@BuildSceneRenderList@4', '@GetSinCosForAngle@12')),
    'SCENERYBANDPROBE.exe': ((
        '@BuildAssetPath@12', '@BuildRosterTable@4', '@CalculateRacerFinishDistance@4', '@ClampRiderToWorldEdge@8',
        '@ClearRiderCommands@4', '@CreateObjectPool@12', '@DeactivateNetworkRacer@4', '@DestroyObjectPool@4',
        '@DrawBikeSpritePasses@8', '@DrawRiderSpriteAndHazardEffect@8', '@FreeAssetCache@4', '@GetRiderDataByte@4',
        '@HandleBikeCollisionResponse@4', '@HandlePlayerRacerInput@4', '@HandleRacerBikeLeaveWorld@8',
        '@HandleRiderCollisionResponse@4', '@InitRacerAnimChannel@8', '@LoadTaggedChunk@12', '@OpenIndexedArchive@12',
        '@PlaceNodeAtNativeScale@12', '@PoolAlloc@4', '@PoolFree@4', '@PublishNitroParamsToGlobals@4',
        '@ReleaseGameResources@4', '@SelectPackRiderNameSet@4', '@SetLaneCruiseTargets@4', '@SetRacerTableReady@4',
        '@SetupOpponentAI@16', '@TickAnimSequenceState@4', '@UpdateBikeAnimation@4', '@UpdateOpponentBehavior@4',
        '@UpdateRacerMovement@4', '@UpdateRacerPhysicsFrame@4', '@UpdateRacerStateMachine@4', '@UpdateRemoteRider@4',
        '_ClearRacerAnimChunks', '_CountRiderDataEntries', '_GetNetworkClientCount', '_GetRandomInt',
        '_MarkRacerTableReady', '_ResetForkCommandIndex', '_g_RaceStateCritSec', '_g_abLocalPlayer',
        '_g_abNetworkRacerOwner', '_g_abRaceSelection', '_g_apBikeTypeSpecChunks', '_g_bCopNameIndex',
        '_g_dwGameMode', '_g_nNetworkBikerMode', '_g_nNextPaceFrame', '_g_pBikeSpecArchive',
    ), ()),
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
    out = DECOMP / 'build/scenery-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    for probe, objects in [
        ('SCENERYPROBE', ['RENDERLIST', 'SCENEPROJ', 'DISPCEL', 'VIEWWIDTH', 'GAMEFREE', 'FIXMATH', 'DISPCELBSS', 'LEVELRENDERCOMMON', 'DRIVECTRLCOMMON', 'DISPCELCOMMON', 'REJOINEDGECOMMON']),
        ('SCENERYBANDPROBE', ['SCENEPROJ', 'OBJSCHED', 'RACERS', 'OBJSCHEDBSS', 'OBJSCHEDCOMMON4', 'OBJSCHEDCOMMON3', 'OBJSCHEDCOMMON2', 'OBJSCHEDCOMMON', 'LEVELRENDERCOMMON', 'HUDCOMMON']),
    ]:
        subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                        '-Fo' + str(out / (probe + '.obj')), str(DECOMP / 'tests' / (probe + '.C'))],
                       cwd=out, env=env, check=True)
        run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                         '-out:' + str(out / (probe + '.exe')), str(out / (probe + '.obj'))]
                        + [str(DECOMP / 'build' / (name + '.obj')) for name in objects]
                        + ['kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
        subprocess.run([str(out / (probe + '.exe')), str(retail)], cwd=out, check=True, timeout=180)


if __name__ == '__main__':
    main()
