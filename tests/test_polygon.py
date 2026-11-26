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
    'POLYPROBE.exe': ((
        '@AbsDifference@8', '@AllocPooledBuffer@16', '@ApplyTrafficHeadingFromOffset@16', '@BindRoadsideSprites@8',
        '@BindRoadsideWallShapes@4', '@BindTunnelArchShapes@4', '@BuildAssetPath@12', '@CalculateFollowSpeed@40',
        '@CreateEntity@20', '@CreateObjectPool@12', '@DestroyObjectPool@4', '@DispatchRoadsideByTileType@8',
        '@DrawTrafficVehicleSprite@8', '@DrawViewEntitiesInRange@12', '@EmitForkInnerSides@4', '@EmitRoadSurface@4',
        '@EmitRoadsideRailPanel@8', '@FillTerrainBands@8', '@FindEntityOfKindInLane@20', '@FindEntityOfKindToward@16',
        '@FindTrafficLightById@8', '@FreeBikerSheetBuffer@4', '@FreePooledBuffer@4', '@GetDistanceToward@12',
        '@GetTrafficVehicleFlags@4', '@InitializePixelFormatTable@4', '@InitializeTrafficVehicleAnim@8',
        '@LoadChatMessages@4', '@LoadMixerSettings@4', '@LoadSpriteSheetMip@12', '@LockSurface@8',
        '@PlayVideoClip@12', '@PoolAlloc@4', '@PoolFree@4', '@ProjectHillProfile@4', '@QueueAudioEvent@12',
        '@RefreshDialogFocus@4', '@RestoreBackBuffer@8', '@RestoreLostSurface@4', '@ScheduleEntityPoolReturn@4',
        '@SendHazardSnapshot@8', '@SendTrafficLightSnapshot@16', '@SendTrafficSnapshot@8', '@SetControlFont@4',
        '@SetNetworkTimeout@4', '@SetRiderAnimSequence@8', '@StartRaceFromCourseSelect@4', '@StopMusicThread@4',
        '@SwitchScreen@4', '@TickAnimSequenceState@4', '@UpdateEntity@12', '@UpdatePassiveEntityMotion@4',
        '_CaptureGameBuffers', '_ClearTrafficArtSlots', '_DirectDrawCreate@12', '_DrawTexturedQuad',
        '_FindGameCdRoot', '_FlushRenderPool', '_GetRandomInt', '_HandleRaceTransition', '_InitializePoolArena',
        '_InitializeScreenScratchBuffers', '_LoadCourseTrafficArt', '_LoadUserSaveData', '_MainDialogProc@16',
        '_RashInfoWndProc@16', '_RashRootWndProc@16', '_RegisterMusicThreadMessages', '_ReleasePoolArena',
        '_RenderHUD', '_ResetEntityScan', '_ResumeEntityScan', '_RunGameLoop', '_SetupRaceEnvironment',
        '_ShowErrorMessage', '_ShutdownRaceState', '_ShutdownSubsystems', '_StartTimerEvent', '_StopTimerEvent',
        '_TouchPoolPages', '_UpdateRaceHUD', '__imp__AddFontResourceA@4', '__imp__CreateFontA@56',
        '__imp__CreateWindowExA@48', '__imp__DestroyWindow@4', '__imp__DialogBoxParamA@20',
        '__imp__DispatchMessageA@4', '__imp__DrawTextA@20', '__imp__EndDialog@8', '__imp__GetDlgItem@8',
        '__imp__GetKeyboardLayoutNameA@4', '__imp__GetKeyboardState@4', '__imp__GetMessageA@16',
        '__imp__GetStockObject@4', '__imp__InitCommonControls@0', '__imp__IsDlgButtonChecked@8',
        '__imp__LoadCursorA@8', '__imp__LoadIconA@8', '__imp__LoadStringA@16', '__imp__MoveWindow@24',
        '__imp__PeekMessageA@20', '__imp__RegCloseKey@4', '__imp__RegEnumKeyExA@32', '__imp__RegEnumValueA@32',
        '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24', '__imp__RegSetValueExA@24',
        '__imp__RegisterClassA@4', '__imp__RemoveFontResourceA@4', '__imp__SelectObject@8', '__imp__SetBkMode@8',
        '__imp__SetCursor@4', '__imp__SetTextColor@8', '__imp__SetWindowTextA@8', '__imp__ShowCursor@4',
        '__imp__ShowWindow@8', '__imp__SystemParametersInfoA@16', '__imp__TranslateMessage@4',
        '__imp__UpdateWindow@4', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '_g_JoystickCaps',
        '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_RenderBucketTemplate', '_g_aBikerSheetAlloc',
        '_g_aInitialBlankPalette', '_g_aRenderBuckets', '_g_aRenderSlots', '_g_aTextureQuadVertices',
        '_g_aTrafficLightKindFlags', '_g_abFlatColorTextureChunk', '_g_abFullBrightPalette', '_g_abHalfBrightPalette',
        '_g_anCameraFrame', '_g_anDepthRamp', '_g_anRenderCameraSnapshot', '_g_apCrossStreetRoadShapes',
        '_g_apRacers', '_g_aptTunnelArchProfile', '_g_aszControlLabels', '_g_bBindingAnyButtonPressed',
        '_g_bChatState', '_g_bHasJoinedNetwork', '_g_bIsNetworkHost', '_g_bMiniDash', '_g_bPendingLightPhase',
        '_g_bScreenSaverWasActive', '_g_bSkipJoystickButtonsUp', '_g_bSnapshotRequest', '_g_bTrafficSpacingSetting',
        '_g_bTrafficSpeed', '_g_dwHudSurfaceRows', '_g_dwNextHazardActorNum', '_g_dwRenderNodeCoordShift',
        '_g_dwRenderNodeCoordSnapMask', '_g_hAudioSyncSemaphore', '_g_nAheadSpawnTimer', '_g_nBehindSpawnTimer',
        '_g_nDepthRampLast', '_g_nForwardSpawnPeriod', '_g_nForwardTrafficSpeed', '_g_nFullDetailCutoffSegment',
        '_g_nHorizonHalfMaxX', '_g_nHorizonHalfWidth', '_g_nHorizonStripWidth', '_g_nLatchedForkBranch',
        '_g_nMatteLoadCount', '_g_nMinRenderSlotClipY', '_g_nNetworkTrafficEnabled', '_g_nOncomingSpawnGap',
        '_g_nOncomingSpawnTimer', '_g_nOncomingTrafficSpeed', '_g_nRenderFarClip', '_g_nTrackPosition',
        '_g_nTrackScrollBase', '_g_nTrafficCarNumber', '_g_nTrafficTypeCount', '_g_pBikerSpriteFrameSheet',
        '_g_pDirectDraw', '_g_pEntityList', '_g_pPlayerRacer', '_g_pRebindingItem', '_g_pSceneRenderListHead',
        '_g_pSegmentTable', '_g_pTrafficPool', '_g_pszLocaleBuffer', '_g_szFractionText', '_g_szFuturaBoldFile',
        '_g_szFuturaDemiFile', '_g_szFuturaRegularFile', '_g_szGamePath', '_g_szHeightFormatString',
        '_g_szHeightText', '_g_szLocaleDecimalSep', '_g_szLocaleMeasurement', '_g_szLocalizedString',
        '_g_szWeightFormat', '_g_szWeightString', '_g_wNextTrafficLightNumber',
    ), ()),
    'SKINPROBE.exe': ((
        '@OpenAssetFile@4',
        # LEVELRENDER owns the perspective image; its world-render functions are not called here.
        '@BindRoadsideSprites@8', '@BindRoadsideWallShapes@4', '@BindTunnelArchShapes@4', '@ComputeVectorAngle@8',
        '@DispatchRoadsideByTileType@8', '@DrawHorizonBitmap@8', '@DrawViewEntitiesInRange@12', '@EmitForkInnerSides@4',
        '@EmitRoadSurface@4', '@EmitRoadsideRailPanel@8', '@FillTerrainBands@8', '@ProjectHillProfile@4',
        '_FlushRenderPool', '_PresentFrameWithHUD', '_ResetEntityScan', '_ResumeEntityScan', '_TouchPoolPages',
        '_UpdateRaceHUD', '_g_RenderBucketTemplate', '_g_aRenderBuckets', '_g_aRenderSlots', '_g_anDepthRamp',
        '_g_anRenderCameraSnapshot', '_g_apCrossStreetRoadShapes', '_g_aptTunnelArchProfile', '_g_bCamInTunnel',
        '_g_bHiRes', '_g_nDepthRampLast', '_g_nFullDetailCutoffSegment', '_g_nLatchedForkBranch', '_g_nMatteLoadCount',
        '_g_nMinRenderSlotClipY', '_g_nViewHeight', '_g_nViewWidth', '_g_pPlayerRacer', '_g_pSegmentTable',
    ), ()),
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
    out = DECOMP / 'build/polygon-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    suites = {
        'POLYPROBE': ['HUDDRAW', 'VIEWWIDTH', 'INPUT', 'RENDERLIST', 'TRAFFIC', 'FIXMATH', 'GAMEFREE', 'LOCLIB', 'SKINBLIT', 'LEVELRENDER', 'SKINBLITBSS', 'TEXVIEWCOMMON', 'BIKEMOVECOMMON', 'FRAMEPUBLISHCOMMON', 'AIDRIVECOMMON', 'POLYFILLCOMMON'],
        'SKINPROBE': ['SKINBLIT', 'LEVELRENDER', 'BIKERLOAD', 'SKINBLITBSS'],
    }
    for probe, objects in suites.items():
        subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                        '-Fo' + str(out / (probe + '.obj')), str(DECOMP / 'tests' / (probe + '.C'))],
                       cwd=out, env=env, check=True)
        run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                         '-out:' + str(out / (probe + '.exe')), str(out / (probe + '.obj'))]
                        + [str(DECOMP / 'build' / (name + '.obj')) for name in objects]
                        + ['kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
        subprocess.run([str(out / (probe + '.exe')), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
