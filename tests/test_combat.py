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
    'COMBATPROBE.exe': ((
        '@ApplyHazardPacket@4', '@ApplyInWorldMaskSnapshot@4', '@ApplyRacerOwnerSnapshot@4',
        '@ApplyTrafficLightPacket@4', '@BroadcastNetworkMessage@16', '@BroadcastStateChange@4', '@BuildAssetPath@12',
        '@ComputeRacerViewAngles@12', '@CreateBikeRiderPair@28', '@DrawBikeSpritePasses@8',
        '@DrawRiderSpriteAndHazardEffect@8', '@FreeLocalizedStrings@8', '@HandleBikeCollisionResponse@4',
        '@HandleCopReleaseRecord@4', '@HandleOwnerAssign@4', '@HandleOwnerRequest@4', '@HandleRacerStatusRecord@4',
        '@HandleRiderCollisionResponse@4', '@HasRaceInvitation@4', '@InitializePixelFormatTable@4',
        '@IsNetworkClientRacing@4', '@LatchForkBranch@4', '@LoadChatMessages@4', '@LoadControlSettings@4',
        '@LoadLocalizedString@4', '@LoadLocalizedStrings@12', '@LoadMixerSettings@4', '@MarkRacerFinished@4',
        '@PlayVideoClip@12', '@ProcessRaceCommand@8', '@ReadAssetHeader@8', '@ReceiveTrafficPacket@4',
        '@ResolveAnimFrameCel@16', '@RestoreBackBuffer@8', '@ScheduleEntityPoolReturn@4', '@SendCopAnnouncement@4',
        '@SendForkChoice@12', '@SendMessageToRider@12', '@SendRaceStateChange@8', '@SetChallengePair@12',
        '@SetChallengeState@4', '@SetControlFont@4', '@SetCopReleasePending@4', '@SetNetworkTimeout@4',
        '@SetNetworkTransition@12', '@StartRaceFromCourseSelect@4', '@StopMusicThread@4', '@SwitchScreen@4',
        '@ThrowRiderFromBike@16', '@TransmitRosterUpdate@4', '@UpdateRacerReadyState@8', '_ClearCopInWorldBits',
        '_ClearRosterBuffers', '_DAT_0046dcd8', '_DetectKeyboardLayout', '_DirectDrawCreate@12', '_FindGameCdRoot',
        '_GetNetworkClientCount', '_HandleRaceTransition', '_InitializePoolArena', '_InitializeRosterGlobals',
        '_InitializeScreenScratchBuffers', '_IsCopAnnouncementPending', '_LoadLocaleFonts', '_LoadLocaleLibrary',
        '_LoadUserSaveData', '_LockNetworkState', '_MainDialogProc@16', '_PublishCopState', '_RashInfoWndProc@16',
        '_RashRootWndProc@16', '_RegisterMusicThreadMessages', '_ReleaseLocaleFonts', '_ReleasePoolArena',
        '_RunGameLoop', '_SendInWorldMaskSnapshot', '_SendRaceChallenge', '_SendRacerOwnerSnapshot',
        '_SetupRaceEnvironment', '_ShowErrorMessage', '_ShutdownRaceState', '_ShutdownSubsystems', '_StartTimerEvent',
        '_StopTimerEvent', '_UpdateNetworkCounters', '__imp__CreateFontA@56', '__imp__CreateWindowExA@48',
        '__imp__DestroyWindow@4', '__imp__DialogBoxParamA@20', '__imp__DispatchMessageA@4', '__imp__DrawTextA@20',
        '__imp__EndDialog@8', '__imp__GetDlgItem@8', '__imp__GetKeyboardState@4', '__imp__GetMessageA@16',
        '__imp__GetStockObject@4', '__imp__InitCommonControls@0', '__imp__IsDlgButtonChecked@8',
        '__imp__LoadCursorA@8', '__imp__LoadIconA@8', '__imp__MoveWindow@24', '__imp__PeekMessageA@20',
        '__imp__RegCloseKey@4', '__imp__RegEnumKeyExA@32', '__imp__RegEnumValueA@32', '__imp__RegOpenKeyExA@20',
        '__imp__RegQueryValueExA@24', '__imp__RegSetValueExA@24', '__imp__RegisterClassA@4', '__imp__SelectObject@8',
        '__imp__SetBkMode@8', '__imp__SetCursor@4', '__imp__SetTextColor@8', '__imp__SetWindowTextA@8',
        '__imp__ShowCursor@4', '__imp__ShowWindow@8', '__imp__SystemParametersInfoA@16', '__imp__TranslateMessage@4',
        '__imp__UpdateWindow@4', '__imp__joyGetPosEx@8', '_g_RaceStateCritSec', '_g_RaceSyncLock',
        '_g_aControlBindings', '_g_aNetIncomingOwnerAssign', '_g_aNetIncomingOwnerRequest', '_g_aNetRacerStateOut',
        '_g_aNetRecvFork', '_g_aNetRecvRaceCommand', '_g_aNetSendFork', '_g_aNetSendRaceCommand',
        '_g_aNetSentOwnerAssign', '_g_aNetworkReceivedRacerStatus', '_g_aRaceSyncOutList',
        '_g_aRaceSyncStateInBuffer', '_g_aRaceSyncStateOutBuf', '_g_aRaceSyncTransitionsInPerClient',
        '_g_aSendOwnerRequest', '_g_abChallengeRecord', '_g_abFullBrightPalette', '_g_abHalfBrightPalette',
        '_g_abNetBikeMountState', '_g_abNetHazardRecords', '_g_abNetLightRecords', '_g_abNetPaceCorrections',
        '_g_abNetPaceRecords', '_g_abNetQueueDirtyHazards', '_g_abNetQueueDirtyTraffic', '_g_abNetQueueHazard',
        '_g_abNetQueueLight', '_g_abNetQueueTrafficSnapshots', '_g_abNetRecvBikePos', '_g_abNetRecvCopStatePackets',
        '_g_abNetRecvDamagePackets', '_g_abNetRecvRiderPos', '_g_abNetRelayDamage', '_g_abNetRelayDirtyCopState',
        '_g_abNetRelayDirtyDamage', '_g_abNetRelayDirtyEjection', '_g_abNetRelayDirtyInput',
        '_g_abNetRelayDirtyOwnerAssign', '_g_abNetRelayDirtyRacerStatus', '_g_abNetRelayDirtyRemountFlags',
        '_g_abNetRelayDirtyRiderPos', '_g_abNetRelayDirtyUnusedFlags', '_g_abNetRelayEjections',
        '_g_abNetRelayOwnerAssign', '_g_abNetRelayRacerStatusCopies', '_g_abNetRelayRecentBikePos',
        '_g_abNetRelayRemount', '_g_abNetRelayRiderPos', '_g_abNetSendCopStateBuf', '_g_abNetSendDamage',
        '_g_abNetSendEjection', '_g_abNetSendInputRecords', '_g_abNetSendRemount', '_g_abNetSendRiderPos',
        '_g_abNetSessionInWorldBuf', '_g_abNetSessionOwnerBuffer', '_g_abNetStageDirtyBikePos',
        '_g_abNetStageDirtyChallenge', '_g_abNetStageDirtyCopState', '_g_abNetStageDirtyDamage',
        '_g_abNetStageDirtyHazard', '_g_abNetStageDirtyInput', '_g_abNetStageDirtyLight',
        '_g_abNetStageDirtyOwnerAssign', '_g_abNetStageDirtyOwnerRequest', '_g_abNetStageDirtyPace',
        '_g_abNetStageDirtyRacerStatus', '_g_abNetStageDirtyRemount', '_g_abNetStageDirtyRiderPos',
        '_g_abNetStageDirtySessionInWorld', '_g_abNetStageDirtySessionOwners', '_g_abNetStageDirtyStateUpdate',
        '_g_abNetStageDirtyTraffic', '_g_abNetStageDirtyTransitions', '_g_abNetStageDirtyUnusedTable',
        '_g_abNetStageFrames', '_g_abNetTrafficRecords', '_g_abPendingNetRelayFrames', '_g_adwNetRelayRecordCounts',
        '_g_adwNetStageRecordCounts', '_g_anPredictedRacerState', '_g_anRacerNameLocaleIds', '_g_apRacers',
        '_g_awClientInWorldMasks', '_g_bChatState', '_g_bMiniDash', '_g_dwLatencyProbeFrame', '_g_dwNetRemoteFrame',
        '_g_dwNetTrafficPending', '_g_hAudioSyncSemaphore', '_g_nNetworkTransport', '_g_nRacerAcceleration',
        '_g_pCourseTree', '_g_pDirectDraw', '_g_szChatDraftText', '_g_szGamePath',
    ), (
        '@CalculateCorneringSpeed@4', '@HandleRacerStateCombatFollow@4', '@IntegrateBikeLeanAngle@12',
        '@LoadRacerPositionData@8', '@PredictRemoteRacerState@8', '@ReleaseGameResources@4',
        '@SetLaneCruiseTargets@4', '@SetRacerStartPosition@8', '@SpawnCopRacer@8', '@UpdateOpponentBehavior@4',
        '@UpdateRemoteFallenRiderWalk@4',
    )),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip("\"'"))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = os.environ.copy()
    env.update(INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/combat-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'COMBATPROBE.obj'), str(DECOMP / 'tests/COMBATPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['BIKEMOVE', 'RIVALAI', 'AISTATE', 'OBJQUERY', 'FIXMATH', 'RACEINPUT', 'RACEINPUTBSS', 'BIKEPHYSICS', 'RACEREPLICATION',
               'RANDOM', 'GAMEFREE', 'COURSEBSS', 'GAMEFREEBSS', 'TEXVIEWCOMMON', 'BIKEMOVECOMMON', 'FRAMEPUBLISHCOMMON', 'AIDRIVECOMMON', 'TILEBUILDCOMMON3', 'TILEBUILDCOMMON2']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'COMBATPROBE.exe'), str(out / 'COMBATPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'COMBATPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
