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
    'VIEWPROBE.exe': ((
        '@BuildRosterTable@4', '@CalculateRacerFinishDistance@4', '@ClampRiderToWorldEdge@8', '@ClearRiderCommands@4',
        '@CreateObjectPool@12', '@DeactivateNetworkRacer@4', '@DestroyObjectPool@4', '@DrawBikeSpritePasses@8',
        '@DrawRiderSpriteAndHazardEffect@8', '@EncodeRenderDimensions@4', '@FreeLocalizedStrings@8',
        '@GetRiderDataByte@4', '@HandleBikeCollisionResponse@4', '@HandlePlayerRacerInput@4',
        '@HandleRacerBikeLeaveWorld@8', '@HandleRiderCollisionResponse@4', '@InitRacerAnimChannel@8',
        '@InitializePixelFormatTable@4', '@LoadChatMessages@4', '@LoadLocalizedString@4', '@LoadLocalizedStrings@12',
        '@LoadMixerSettings@4', '@LoadTaggedChunk@12', '@OpenIndexedArchive@12', '@PlaceNodeAtNativeScale@12',
        '@PlayVideoClip@12', '@PoolAlloc@4', '@PoolFree@4', '@PrependListNode@8', '@ProcessTrafficZoneRecord@8',
        '@PublishNitroParamsToGlobals@4', '@ReadAssetHeader@8', '@RefreshDialogFocus@4', '@RestoreBackBuffer@8',
        '@ReturnAllNodesToPool@4', '@SelectPackRiderNameSet@4', '@SendForkCommand@12', '@SetControlFont@4',
        '@SetLaneCruiseTargets@4', '@SetNetworkTimeout@4', '@SetRacerTableReady@4', '@SetupOpponentAI@16',
        '@SpawnHazardActor@20', '@StartRaceFromCourseSelect@4', '@StopMusicThread@4', '@SwitchScreen@4',
        '@TickAnimSequenceState@4', '@UpdateBikeAnimation@4', '@UpdateOpponentBehavior@4', '@UpdateRacerMovement@4',
        '@UpdateRacerPhysicsFrame@4', '@UpdateRacerStateMachine@4', '@UpdateRemoteRider@4', '_ClearRacerAnimChunks',
        '_CountRiderDataEntries', '_DirectDrawCreate@12', '_FindGameCdRoot', '_GetNetworkClientCount',
        '_HandleRaceTransition', '_InitializePoolArena', '_InitializeScreenScratchBuffers', '_LoadLocaleFonts',
        '_LoadLocaleLibrary', '_LoadUserSaveData', '_MainDialogProc@16', '_MarkRacerTableReady',
        '_RashInfoWndProc@16', '_RashRootWndProc@16', '_RegisterMusicThreadMessages', '_ReleaseLocaleFonts',
        '_ReleasePoolArena', '_ResetForkCommandIndex', '_RunGameLoop', '_SetupRaceEnvironment', '_ShowErrorMessage',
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
        '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_TileStripForwardTraversal', '_g_TileStripReverseTraversal',
        '_g_aHillBandsCorners', '_g_aInitialBlankPalette', '_g_abFullBrightPalette', '_g_abHalfBrightPalette',
        '_g_abNetworkRacerOwner', '_g_abRaceSelection', '_g_apRejoinEdges', '_g_aszControlLabels',
        '_g_bBindingAnyButtonPressed', '_g_bChatState', '_g_bCopNameIndex', '_g_bMiniDash',
        '_g_bScreenSaverWasActive', '_g_bSkipJoystickButtonsUp', '_g_bTrackWalkCompleted', '_g_hAudioSyncSemaphore',
        '_g_nHorizonHeight', '_g_nNextPaceFrame', '_g_pCrossStreetLeadStripShape', '_g_pDirectDraw',
        '_g_pFinishWalkOrigin', '_g_pRebindingItem', '_g_pRejoinEdgeNodePool', '_g_pszLocaleBuffer', '_g_szGamePath',
    ), (
        '@DispatchRoadsideByTileType@8', '@EmitForkInnerSides@4', '@EmitRoadsideRailPanel@8', '@EmitSplitGapFill@4',
        '@FixupPackedImagePointers@4', '@MaskTo16Bit@4', '@ParseDataChunks@8', '@ReleaseGameResources@4',
    )),
    # The tunnel data now brings ROADSIDESPRITE's unused parser/binder bodies.
    # Preserve the fixture's traced binder and fail fast on their outside calls.
    'TILEVIEWPROBE.exe': ((
        '@AcquirePoolNode@4', '@AllocateEntity@20', '@AppendMappedQuadNode@8', '@CreateObjectPool@12',
        '@DestroyObjectPool@4', '@EmitEdgeBlockQuads@4', '@EmitEdgeBlockSprites@4', '@EmitSplitGapFill@4',
        '@EncodeRenderDimensions@4', '@FreeListIfEmpty@4', '@GetMafEntry@8', '@GetMafLeaf@12',
        '@GetRootFamilyEntry@4', '@GetSideStripCount@4', '@GetSurfaceHeightAtOffset@12', '@InitializeList@4',
        '@IsFirstPixelZero@4', '@LoadMafBankSync@8', '@PoolAlloc@4', '@PoolFree@4', '@PostMafBankRequest@12',
        '@PrepareResourceNode@12', '@PrependListNode@8', '@ProcessTrafficZoneRecord@8', '@PushHorizontalQuadNode@8',
        '@ReturnAllNodesToPool@4', '@ReturnNodeToPool@4', '@SendForkCommand@12', '@SpawnHazardActor@20',
        '_GetRandomInt', '_g_TileStripForwardTraversal', '_g_TileStripReverseTraversal', '_g_aHillBandsCorners',
        '_g_aRingSegments', '_g_abLocalPlayer', '_g_apRejoinEdges', '_g_bTileRenderingInitialized',
        '_g_bTrackWalkCompleted', '_g_nFinishLinePosition', '_g_nRenderFarClip', '_g_nTrackPosition',
        '_g_nTrackScrollBase', '_g_pDefaultRenderTemplate', '_g_pFinishWalkOrigin', '_g_pRejoinEdgeNodePool',
    ), ('@BindRoadsideSprites@8', '@EmitRoadsideRailPanel@8')),
}


def main():
    # NMAKE must notice edits to every directly included ROADSURFACE header,
    # including the frame types used only by its discarded road-quad variant.
    makefile = (DECOMP / 'Makefile').read_text()
    rule = next(line for line in makefile.splitlines() if line.startswith(r'$(OUTDIR)\ROADSURFACE.obj:'))
    headers = re.findall(r'^#include "([^"]+)"', (DECOMP / 'src/ROADSURFACE.C').read_text(), re.M)
    for header in headers:
        assert 'src\\' + header in rule.split(), 'ROADSURFACE dependency missing: ' + header

    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('\"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = dict(os.environ, INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/view-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'VIEWPROBE.obj'), str(DECOMP / 'tests/VIEWPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'VIEWPROBE.exe'), str(out / 'VIEWPROBE.obj')]
                   + [str(DECOMP / 'build' / (name + '.obj')) for name in
                      ['MAF', 'COURSETREE', 'COURSETREEBSS', 'GAMEFREE', 'INPUT', 'ROADEDGE', 'ROADSIDESPRITE',
                       'HILLBANDS', 'ROADSURFACE', 'OBJQUERY', 'FIXMATH', 'TILESTATE', 'LEVELRENDER',
                       'OBJSCHED', 'RACERS', 'RACERSBSS', 'OBJSCHEDBSS', 'MAFBSS', 'MAFBSS2', 'MAFBSS3', 'TEXVIEWCOMMON', 'OBJSCHEDCOMMON4', 'OBJSCHEDCOMMON3', 'OBJSCHEDCOMMON2', 'OBJSCHEDCOMMON', 'LEVELRENDERCOMMON2', 'LEVELRENDERCOMMON', 'HUDCOMMON', 'BIKEMOVECOMMON', 'FRAMEPUBLISHCOMMON', 'MAFCOMMON', 'TILEBUILDCOMMON3', 'TILEBUILDCOMMON2']]
                   + ['kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'VIEWPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'TILEVIEWPROBE.obj'), str(DECOMP / 'tests/TILEVIEWPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'TILEVIEWPROBE.exe'), str(out / 'TILEVIEWPROBE.obj')]
                   + [str(DECOMP / 'build' / (name + '.obj')) for name in
                      ['HILLBANDS', 'LEVELRENDER', 'ROADSIDESPRITE', 'FIXMATH', 'TILESTATE', 'TEXVIEWCOMMON', 'LEVELRENDERCOMMON2', 'LEVELRENDERCOMMON']]
                   + ['kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'TILEVIEWPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'HILLBANDPROBE.obj'), str(DECOMP / 'tests/HILLBANDPROBE.C')],
                   cwd=out, env=env, check=True)
    subprocess.run([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'HILLBANDPROBE.exe'), str(out / 'HILLBANDPROBE.obj'),
                    str(DECOMP / 'build/HILLBANDS.obj'), 'kernel32.lib', 'libcmt.lib'],
                   cwd=out, env=env, check=True)
    subprocess.run([str(out / 'HILLBANDPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
