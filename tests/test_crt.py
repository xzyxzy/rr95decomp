import argparse
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, msvc400
from forcedlink import run_pinned_link


# For each pinned probe: the symbols LINK leaves unresolved, which link to stubs forcedlink.py generates, then the
# symbols the probe defines ahead of an object's own definition, which link with -force:multiple. A probe not listed
# links as it is. The driver fails if either set changes.
FORCED_LINKS = {
    'CRTPROBE.exe': ((
        '@AcquirePoolNode@4', '@AllocPooledBuffer@16', '@BlitRemappedSkinBitmap@4', '@BuildAnimTableFromIdList@16',
        '@BuildAssetPath@12', '@CharacterToRacerIndex@4', '@CloseDialogSession@4', '@CreateDirectConnection@4',
        '@CreatePhonebookEntry@12', '@CreateRiderDataPacket@8', '@CreateSerialConnection@4',
        '@DeletePhonebookEntry@8', '@DetectCollisions@4', '@DispatchKeyCommand@4', '@DispatchTileSpriteList@12',
        '@EmitTileHazards@16', '@EmitTrackSpriteQuad@28', '@EndMessageDialog@4', '@EnumerateLocations@16',
        '@FindPhonebookEntry@4', '@FixupPackedImagePointers@4', '@FormatFraction@12', '@FormatHeight@4',
        '@FormatWeight@4', '@FreeAssetCache@4', '@FreeBikerSheetBuffer@4', '@FreeListIfEmpty@4',
        '@FreeLocalizedStrings@8', '@FreePooledBuffer@4', '@GetFamilyChunkHeader@4', '@GetResultScreenArtName@12',
        '@GetSceneName@8', '@GetScreenArtName@12', '@GetSurfaceHeightAtOffset@12', '@HandleDialogKeyboard@12',
        '@InitializeDialogState@4', '@InitializeList@4', '@InitializePixelFormatTable@4', '@InsertSortedListNode@16',
        '@LoadChatMessages@4', '@LoadIndexedArchive@16', '@LoadLocalizedString@4', '@LoadLocalizedStrings@12',
        '@LoadMixerSettings@4', '@LoadPhonebookRegistry@4', '@LoadPreparedArchive@8', '@LoadSpriteSheetMip@12',
        '@LoadTaggedChunk@12', '@LoadTaggedChunkIntoBuffer@12', '@LockSurface@8', '@MaskTo16Bit@4',
        '@OnBigGameModeSelected@4', '@OnThrashModeSelected@4', '@ParseDataChunks@8', '@PlayVideoClip@12',
        '@PopulateLineDeviceList@4', '@RecordDialogWidthForMode@8', '@ResetPooledAlloc@4', '@ResolveAnimFrameCel@16',
        '@RestoreBackBuffer@8', '@RestoreLostSurface@4', '@ReturnNodeToPool@4', '@SavePhonebookEntry@4',
        '@SeekResource@8', '@SelectRacerAnimFrame@8', '@SelectRiderSlot@4', '@SendRiderPacket@4',
        '@SendRiderStatusMessage@20', '@SetGameMode@4', '@SetNetworkTimeout@4', '@SetPoolArenaEnabled@4',
        '@SetRiderAnimNext@8', '@SetRiderAnimSequence@8', '@StartRaceFromCourseSelect@4', '@StopMusicThread@4',
        '@TickAnimSequenceState@4', '@TranslatePhoneNumber@4', '@UnlinkListNode@4', '@UpdateRacerFinishDistance@4',
        '@UpdateRedialFields@8', '@ValidateLineDevice@4', '_AdjustRacerPacingByPlace', '_CaptureGameBuffers',
        '_CaptureScreen@0', '_CloseSerialConnection', '_ConfirmSaveBeforeLeaving', '_DirectDrawCreate@12',
        '_DrawTexturedQuad', '_FindGameCdRoot', '_FreePhonebookEntries', '_GetFinishBannerName',
        '_GetPlayerDisplayName', '_GetPoolArenaEnabled', '_HandleRaceTransition', '_HandleRosterFinalize',
        '_InitializePoolArena', '_InitializeRacerSpecs', '_InitializeScreenScratchBuffers', '_IsMetricUnits',
        '_LoadBikerFrameTables', '_LoadLocaleFonts', '_LoadLocaleLibrary', '_LoadUserSaveData', '_PauseGameLoop',
        '_PhonebookDialogProc@16', '_RegisterMusicThreadMessages', '_ReleaseBikerFrameTables', '_ReleaseLocaleFonts',
        '_ReleasePoolArena', '_RenderHUD', '_RunGameLoop', '_SetRaceTermination', '_SetupRaceEnvironment',
        '_ShowErrorMessage', '_ShutdownRaceState', '_ShutdownSubsystems', '_StartTimerEvent', '_StopTimerEvent',
        '__imp__CreateFontA@56', '__imp__CreateRectRgn@16', '__imp__CreateRectRgnIndirect@4', '__imp__DeleteObject@4',
        '__imp__GetRegionData@12', '__imp__GetStockObject@4', '__imp__GetTextExtentPoint32A@16',
        '__imp__InitCommonControls@0', '__imp__RegCloseKey@4', '__imp__RegEnumKeyExA@32', '__imp__RegEnumValueA@32',
        '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24', '__imp__RegSetValueExA@24', '__imp__SelectObject@8',
        '__imp__SetBkMode@8', '__imp__SetTextColor@8', '__imp__TextOutA@20', '_g_CourseDataNames',
        '_g_CurrentPhonebookEntry', '_g_DialogRedrawRegion', '_g_LastCursorScreenPos', '_g_NetSendLock',
        '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_aBikerSheetAlloc', '_g_aInitialBlankPalette',
        '_g_aMafBankAlloc', '_g_aMafRequestRingSlots', '_g_aMafRootFamilyBufferAlloc', '_g_aMafScratchAlloc',
        '_g_aRaceFinishOrder', '_g_aTextureQuadVertices', '_g_aTopFourRaceResults', '_g_aTrafficAnimFrames',
        '_g_abBikeSpecDataTable', '_g_abBikeTypeTable', '_g_abFlatColorTextureChunk', '_g_abFullBrightPalette',
        '_g_abHalfBrightPalette', '_g_abLineDeviceRetired', '_g_abLocalPlayer', '_g_abNetworkChatControls',
        '_g_abRaceSelection', '_g_abRiderStatsTable', '_g_adwMafBankLock', '_g_adwMafBankSize',
        '_g_adwReciprocalTable', '_g_adwTrafficTypeFlags', '_g_ahDlgWindows', '_g_anCameraFrame',
        '_g_anMafBankFamily', '_g_anMafPendingRequest', '_g_anRacerNameLocaleIds', '_g_anRenderCameraSnapshot',
        '_g_apDialogControls', '_g_apRacers', '_g_apVisibleEntities', '_g_aszResultRowLines', '_g_aszRiderBios',
        '_g_auMusicMessageIds', '_g_bAltHeld', '_g_bBindingAnyButtonPressed', '_g_bChatState', '_g_bCtrlHeld',
        '_g_bDirtyScreenFlags', '_g_bEntityReleasePending', '_g_bHasJoinedNetwork', '_g_bHudPanelRestoreDue',
        '_g_bIsNetworkHost', '_g_bLoadingFinishedFlags', '_g_bMafLoaderRunning', '_g_bMiniDash',
        '_g_bPlayerFinishPlace', '_g_bPlayerHasFinished', '_g_bPopupBoxVisible', '_g_bRaceMessageIsPinned',
        '_g_bRaceShiftHeld', '_g_bRefreshingDialogFocus', '_g_bScreenSaverWasActive', '_g_bScreenShiftHeld',
        '_g_bSkipJoystickButtonsUp', '_g_bSnapshotRequest', '_g_bSplashScrollingInProgress',
        '_g_bTrackPanelRepaintPending', '_g_dwCameraLift', '_g_dwCameraPullback', '_g_dwDialogControlCount',
        '_g_dwEntityBandFrame', '_g_dwFrameCounter', '_g_dwHudSurfaceRows', '_g_dwHudWindow',
        '_g_dwLineDevConfigSize', '_g_dwMafArchiveMode', '_g_dwMafFamilyChunkCount', '_g_dwMafLoaderLock',
        '_g_dwMafMaxScratchSize', '_g_dwPendingNextScreen', '_g_dwRenderBottom', '_g_dwRenderLeftBound',
        '_g_dwRenderNodeCoordShift', '_g_dwRenderNodeCoordSnapMask', '_g_dwRenderPitch', '_g_dwRenderTop',
        '_g_dwRenderWidth', '_g_dwSplashLineFormat', '_g_dwTrackNameWindow', '_g_graphicsControls',
        '_g_hActiveDialog', '_g_hAltTabKeyboardHook', '_g_hAudioSyncSemaphore', '_g_hFontAltText',
        '_g_hFontControlText', '_g_hFontPopupMessageLarge', '_g_hFontQualifiedStamp', '_g_hFontSchmoozeText',
        '_g_hJoyPressedWindow', '_g_hMafLoaderEvent', '_g_hMafLoaderThread', '_g_hMousePressedWindow',
        '_g_hPaintUpdateRegion', '_g_hPopupMessageWindow', '_g_hPopupPreviousFocus', '_g_hSplashScrollTextClipRegion',
        '_g_hTapiInstance', '_g_jukeboxControls', '_g_manoControls', '_g_nAwaitedLineRequest', '_g_nCallStateChanged',
        '_g_nCallStateWaitDone', '_g_nDialogControlBase', '_g_nDialogExtent', '_g_nDialogLastControl',
        '_g_nEntityScanResumeIndex', '_g_nEntityScanStart', '_g_nGraphicsControlCount', '_g_nHorizonHalfMaxX',
        '_g_nHorizonHalfWidth', '_g_nHorizonHeight', '_g_nHorizonStripWidth', '_g_nJukeboxControlCount',
        '_g_nLineReplyReceived', '_g_nLineReplyWaitDone', '_g_nLineRequestResult', '_g_nManoControlCount',
        '_g_nMatteLoadCount', '_g_nMaxRacerCount', '_g_nNearestRiderGap', '_g_nNetworkChatControlCount',
        '_g_nPopupMessageEraseSkips', '_g_nQuickChatControlCount', '_g_nRaceFinishCount', '_g_nRenderFarClip',
        '_g_nRestroomControlCount', '_g_nSplashLineFirst', '_g_nSplashScrollY', '_g_nSplashTextTickCount',
        '_g_nTrackPosition', '_g_nTrackScrollBase', '_g_pBikerSpriteFrameSheet', '_g_pCopRacer', '_g_pDirectDraw',
        '_g_pEntityMidBandCursor', '_g_pEntityRearBandCursor', '_g_pFamiliesArchive', '_g_pFocusedDialogItem',
        '_g_pFontHeader', '_g_pFontItemBold', '_g_pFontPrimary', '_g_pFontShadow', '_g_pFontSmallArial',
        '_g_pFrameBuffer', '_g_pMafStreamBank', '_g_pMafStreamConfig', '_g_pNearestRider', '_g_pPhonebookHead',
        '_g_pPlayerRacer', '_g_pSceneRenderListHead', '_g_pSegmentTable', '_g_pSplashScrollStringTable',
        '_g_pVersionString', '_g_pszLocaleBuffer', '_g_quickChatControls', '_g_restroomControls',
        '_g_szChatDraftText', '_g_szChatLog', '_g_szDebugMsgBuffer', '_g_szDlgMessage', '_g_szDynamicText',
        '_g_szGamePath', '_g_szHudRaceMessage', '_g_szRegTapi', '_g_szSaveFilePath', '_g_szSplashScrollStringBuffer',
        '_g_szTextInputBuffer', '_g_szTrackDisplayBuf', '_lineAnswer@12', '_lineClose@4', '_lineDeallocateCall@4',
        '_lineDial@12', '_lineDrop@12', '_lineGetAddressCaps@24', '_lineGetAddressStatus@12', '_lineGetCallStatus@8',
        '_lineGetDevCaps@20', '_lineGetID@24', '_lineInitialize@20', '_lineMakeCall@20',
        '_lineNegotiateAPIVersion@24', '_lineOpen@36', '_lineSetDevConfig@16', '_lineSetStatusMessages@12',
        '_lineShutdown@4', '_lineTranslateDialog@20',
    ), ()),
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
    out = DECOMP / 'build/crt-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)

    from reccmp.compare import Compare
    from reccmp.project.detect import argparse_add_project_target_args, argparse_parse_project_target

    previous = Path.cwd()
    try:
        os.chdir(DECOMP / 'build')
        parser = argparse.ArgumentParser()
        argparse_add_project_target_args(parser)
        comparison = Compare.from_target(argparse_parse_project_target(parser.parse_args(['--target', 'ROADRASH'])))
        matches = {entry.orig_addr: entry for entry in comparison._db.get_matches()}
        locale = matches[0x00478488]
        assert comparison.orig_bin.read(locale.orig_addr, 24) == bytes(24)
        assert comparison.recomp_bin.read(locale.recomp_addr, 24) == bytes(24)
        handler = matches[0x00478f1c]
        terminate = matches[0x0045f760]
        assert comparison.orig_bin.read(handler.orig_addr, 4) == struct.pack('<I', terminate.orig_addr)
        assert comparison.recomp_bin.read(handler.recomp_addr, 4) == struct.pack('<I', terminate.recomp_addr)
        print('PASS: six CRT locale handles and the default inconsistency handler.', flush=True)
    finally:
        os.chdir(previous)

    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'CRTPROBE.obj'), str(DECOMP / 'tests/CRTPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'CRTPROBE.exe'), str(out / 'CRTPROBE.obj'),
                     str(DECOMP / 'build/INPUT.obj'), str(DECOMP / 'build/GAMEFREE.obj'),
                     str(DECOMP / 'build/MENUSCREENS.obj'), str(DECOMP / 'build/MAF.obj'), str(DECOMP / 'build/TAPISESSION.obj'), str(DECOMP / 'build/FIXMATH.obj'), str(DECOMP / 'build/HUDDRAW.obj'), str(DECOMP / 'build/CARANIM.obj'), str(DECOMP / 'build/OBJSCHED.obj'),
                     str(DECOMP / 'build/RENDERLIST.obj'), str(DECOMP / 'build/BINDUIBSS.obj'), str(DECOMP / 'build/TEXVIEWCOMMON.obj'), 'kernel32.lib', 'user32.lib', 'winmm.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'CRTPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
