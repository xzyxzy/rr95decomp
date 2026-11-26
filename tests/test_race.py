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
    'RACEPROBE.exe': ((
        '@CalculateFollowSpeed@40', '@DrawBikeSpritePasses@8', '@DrawRiderSpriteAndHazardEffect@8',
        '@FreeBikerSheetBuffer@4', '@FreeLocalizedStrings@8', '@HandleBikeCollisionResponse@4',
        '@HandlePlayerRacerInput@4', '@HandleRiderCollisionResponse@4', '@InitializePixelFormatTable@4',
        '@IsNetworkClientRacing@4', '@LoadChatMessages@4', '@LoadControlSettings@4', '@LoadLocalizedString@4',
        '@LoadLocalizedStrings@12', '@LoadMixerSettings@4', '@LoadSpriteSheetMip@12', '@LocalRiderDistanceStub@4',
        '@MarkRacerFinished@4', '@PlayVideoClip@12', '@ReadAssetHeader@8', '@RestoreBackBuffer@8',
        '@ScheduleEntityPoolReturn@4', '@SendCopAnnouncement@4', '@SendRaceStateChange@8', '@SetControlFont@4',
        '@SetCopReleasePending@4', '@SetNetworkTimeout@4', '@SetNetworkTransition@12', '@SetRiderAnimSequence@8',
        '@StartRaceFromCourseSelect@4', '@StopMusicThread@4', '@SwitchScreen@4', '@SyncRacerPosition@4',
        '@UpdatePassiveEntityMotion@4', '@UpdateRacerControlSim@4', '@UpdateRacerReadyState@8',
        '_ClearCopInWorldBits', '_DetectKeyboardLayout', '_DirectDrawCreate@12', '_FindGameCdRoot',
        '_HandleRaceTransition', '_InitializePoolArena', '_InitializeScreenScratchBuffers',
        '_IsCopAnnouncementPending', '_LoadBikerFrameTables', '_LoadLocaleFonts', '_LoadLocaleLibrary',
        '_LoadUserSaveData', '_LockNetworkState', '_MainDialogProc@16', '_PublishCopState', '_RashInfoWndProc@16',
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
        '_g_RaceSyncLock', '_g_aBikerSheetAlloc', '_g_aInitialBlankPalette', '_g_aNetRecvFork',
        '_g_abFlatColorTextureChunk', '_g_abFullBrightPalette', '_g_abHalfBrightPalette', '_g_awClientInWorldMasks',
        '_g_bChatState', '_g_bJoystickEnabled', '_g_bMiniDash', '_g_bScreenSaverWasActive',
        '_g_dwRenderNodeCoordShift', '_g_dwRenderNodeCoordSnapMask', '_g_hAudioSyncSemaphore',
        '_g_nFinishLinePosition', '_g_nNitroCharge', '_g_pBikerSpriteFrameSheet', '_g_pCourseTree', '_g_pDirectDraw',
        '_g_pQuadQueueNextNode', '_g_pSceneRenderListHead', '_g_pszLocaleBuffer', '_g_szGamePath',
        '_g_szSaveFilePath',
    ), (
        '@ApplyRacerDriveInput@8', '@BuildSceneRenderList@4', '@CalculateRacerFinishDistance@4',
        '@ComputeVectorAngle@8', '@FindCopInBustRange@4', '@GetSinCosForAngle@12', '@HandleRacerStateCombatFollow@4',
        '@IntegrateBikeLeanAngle@12', '@PublishNitroParamsToGlobals@4', '@ReleaseGameResources@4',
        '@SetRacerAnimation@8', '@SetRacerNextAnimation@8', '@SpawnCopRacer@8', '@UpdateNitroBoost@4',
        '@UpdateRemoteFallenRiderWalk@4', '@ValidateCombatHit@16', '_g_abRiderStatsTable',
    )),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = os.environ.copy()
    env.update(INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/race-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'RACEPROBE.obj'), str(DECOMP / 'tests/RACEPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['RACERS', 'BIKEMOVE', 'RENDERLIST', 'RIVALAI', 'AISTATE', 'DISPCEL', 'VIEWWIDTH', 'GAMEFREE', 'FIXMATH',  'RACERSBSS', 'DISPCELBSS', 'AIDRIVECOMMON', 'DRIVECTRLCOMMON', 'DISPCELCOMMON', 'REJOINEDGECOMMON']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'RACEPROBE.exe'), str(out / 'RACEPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'RACEPROBE.exe'), str(retail)], cwd=out, check=True, timeout=90)


if __name__ == '__main__':
    main()
