import hashlib
import os
from pathlib import Path
import re
import subprocess

from test_huffman import DECOMP, EXPECTED_HASH, build_environment, msvc400
from forcedlink import run_pinned_link


# For each pinned probe: the symbols LINK leaves unresolved, which link to stubs forcedlink.py generates, then the
# symbols the probe defines ahead of an object's own definition, which link with -force:multiple. A probe not listed
# links as it is. The driver fails if either set changes.
FORCED_LINKS = {
    'SCREENPROBE.exe': ((
        '@AbsDifference@8', '@ApplyBikeImpact@16', '@ApplyReceivedRemount@4', '@ApplyReceivedRiderEjection@4',
        '@AverageCurveAngle@8', '@BuildAssetPath@12', '@CalculateBearingToward@8', '@CalculateFollowSpeed@40',
        '@CalculateRacerFinishDistance@4', '@CheckNetworkTimeout@4', '@ClampRiderToWorldEdge@8',
        '@ClearRiderCommands@4', '@CloseNetworkSocket@4', '@ComputeVectorAngle@8', '@CreateEntity@20',
        '@CreateObjectPool@12', '@DeactivateNetworkRacer@4', '@DestroyObjectPool@4', '@DrawBikeSpritePasses@8',
        '@DrawRiderSpriteAndHazardEffect@8', '@EncodeHexString@12', '@EndMessageDialog@4', '@EndRaceWithOutcome@8',
        '@FindEntityOfKindAheadOrBehind@16', '@FindNearestEntityOfKind@12', '@FindSoonestEntityInPath@32',
        '@FreeAssetCache@4', '@GetCameraScrollBase@4', '@GetEntityAvoidanceWidth@4', '@GetLocalAddress@8',
        '@GetNetworkPlayerData@4', '@GetSineForAngle@4', '@HandleBikeCollisionResponse@4', '@HandleDialogKeyboard@12',
        '@HandlePlayerRacerInput@4', '@HandleRaceCommands@4', '@HandleRacerBikeLeaveWorld@8',
        '@HandleRiderCollisionResponse@4', '@InitRacerAnimChannel@8', '@InitializeNetworkClient@8',
        '@InitializeTextInput@12', '@LoadMixerSettings@4', '@LoadRacerPositionData@8', '@LoadTaggedChunk@12',
        '@OpenIndexedArchive@12', '@OpenNetworkSocket@4', '@PlaceNodeAtNativeScale@12', '@PlayVideoClip@12',
        '@PredictRemoteRacerState@8', '@ProcessNetworkMessage@20', '@ProcessRaceSyncPacket@4',
        '@PublishWeaponHandover@8', '@ReadAssetHeader@8', '@ReceiveNetworkPacket@16', '@ReceiveUdpPacket@8',
        '@ReleaseClientRacerAssignments@4', '@ResetAllNetworkClients@8', '@ResetClientConnection@4',
        '@ResetRiderState@4', '@ScheduleClientClose@4', '@SelectPlayerLevel@4', '@SendBroadcastPacket@8',
        '@SendNetworkDatagram@16', '@SendNetworkMessage@24', '@SendNetworkPacket@12', '@SetNetworkTimeout@4',
        '@SetRacerStartPosition@8', '@SetRacerTableReady@4', '@SetRandomSeed@4', '@SetupOpponentAI@16',
        '@StartRaceFromCourseSelect@4', '@StepTileByDistance@8', '@StopMusicThread@4', '@TakeReceivedRacerInput@4',
        '@TickAnimSequenceState@4', '@UpdateBikeAnimation@4', '@UpdateOpponentBehavior@4', '@UpdateRacerMovement@4',
        '@UpdateRacerPhysicsFrame@4', '@UpdateRacerStateMachine@4', '@UpdateRemoteRider@4',
        '@jpeg_create_decompress@4', '@jpeg_destroy_decompress@4', '@jpeg_finish_decompress@4', '@jpeg_read_header@8',
        '@jpeg_read_scanlines@12', '@jpeg_start_decompress@4', '@jpeg_std_error@4', '@jpeg_stdio_src@8',
        '_ClearRacerAnimChunks', '_ConfirmSaveBeforeLeaving', '_DirectDrawCreate@12', '_FindGameCdRoot',
        '_GetRandomInt', '_GetSelectedPhonebookName', '_HandleRaceTransition', '_InitializeEntitySystem',
        '_InitializeNetworkLayer', '_InitiateNetworkConnection', '_MarkRacerTableReady', '_PauseGameLoop',
        '_ProcessActiveRacers', '_ProcessNetworkTransmit', '_ProcessSerialNetwork', '_RegisterMusicThreadMessages',
        '_ResetForkCommandIndex', '_ResetGlobalNetworkState', '_RosterDialogProc@16', '_RunGameLoop',
        '_SetupRaceEnvironment', '_ShowErrorMessage', '_ShowMessageDialog', '_ShowNetworkSetupDialog',
        '_ShutdownNetworkSockets', '_ShutdownRaceState', '_StartTimerEvent', '_StopTimerEvent',
        '_TeardownTelephonyLine', '__imp__InitCommonControls@0', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8',
        '__imp__joyReleaseCapture@4', '__imp__joySetCapture@16', '__imp__timeKillEvent@4', '__imp__timeSetEvent@20',
        '_g_JoystickCaps', '_g_NetSendLock', '_g_QuickChatRegistryState', '_g_RaceStateCritSec', '_g_RaceSyncLock',
        '_g_aFadePalette', '_g_aInitialBlankPalette', '_g_aSaveFileImage', '_g_abClientRaceFinished',
        '_g_abFullBrightPalette', '_g_abHalfBrightPalette', '_g_abNetRecvEjection', '_g_abNetRecvRemount',
        '_g_abSessionRoster', '_g_anAttackChanceByLevel', '_g_anAttackDamageScale', '_g_apBikeTypeSpecChunks',
        '_g_aszControlLabels', '_g_awClientAddressPorts', '_g_bAltHeld', '_g_bChatState', '_g_bCopNameIndex',
        '_g_bMiniDash', '_g_bNetworkRaceEntered', '_g_bPeerConnected', '_g_bScreenSaverWasActive',
        '_g_dwFlatPolygonMask', '_g_dwFrameCounter', '_g_dwInputMask', '_g_hActiveDialog', '_g_hAudioSyncSemaphore',
        '_g_hPaintUpdateRegion', '_g_hPopupPreviousFocus', '_g_nChatLogLines', '_g_nGraphicsControlCount',
        '_g_nHorizonHeight', '_g_nJukeboxControlCount', '_g_nMaxRacerCount', '_g_nNetworkBikerMode',
        '_g_nNetworkTrafficEnabled', '_g_nNextPaceFrame', '_g_nPaletteFadeStepsLeft', '_g_nRestroomControlCount',
        '_g_pBikeSpecArchive', '_g_pCopRacer', '_g_pDirectDraw', '_g_pRebindingItem', '_g_pSegmentTable',
        '_g_pVersionString', '_g_pfnLobbyPopupApplySelection', '_g_pszLocaleBuffer', '_g_szChatInput', '_g_szEmpty',
        '_g_szGamePath', '_g_szLocalHostName', '_g_szTextInputBuffer',
    ), (
        '@AcknowledgeRaceResult@4', '@BuildRosterStatus@8', '@CloseDialogSession@4', '@CloseSplashScreen@4',
        '@CreateRiderDataPacket@8', '@FormatFraction@12', '@HandleDialogCommand@4', '@InitializeDialogState@4',
        '@IntegrateBikeLeanAngle@12', '@LoadLocalizedStrings@12', '@OnCourseSelected@4', '@PaintDialogWindow@4',
        '@PrepareResultsScreen@4', '@RebindControls@4', '@RefreshDialogFocus@4', '@RestoreBackBuffer@8',
        '_IsMetricUnits', '_ProcessRosterEvent', '_g_aSchmoozeDrawFlags', '_g_aSchmoozeLines',
        '_g_abSchmoozeAttitudeIndex', '_rand',
    )),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = build_environment()
    out = DECOMP / 'build/screen-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'SCREENPROBE.obj'), str(DECOMP / 'tests/SCREENPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['SESSION', 'RACERS',
               'MENUSCREENS', 'LOCLIB', 'FONTNAMES', 'GAMEFREE', 'RACENAME', 'SAVELOAD', 'RACEFADE', 'POOL', 'INPUT', 'SCREENIMAGE',
               'KEYSEQUENCES', 'CHEATS', 'AISTATE', 'VIDEOBSS', 'POOLBSS', 'RACENAMEBSS', 'SURFLOCKBSS', 'SCREENARTBSS', 'SCREENARTBSS2', 'BACKRESTBSS', 'ROOTWINDOWBSS', 'ROOTWINDOWBSS3', 'DIALDRAWBSS', 'ROOTWINDOWBSS4', 'ROOTWINDOWBSS5', 'SCREENFLOWBSS', 'CHARPICKBSS', 'LOCLIBBSS', 'HUDCOMMON3', 'TEXVIEWCOMMON', 'NETQUEUEINCOMMON3']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'SCREENPROBE.exe'), str(out / 'SCREENPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'user32.lib', 'gdi32.lib', 'advapi32.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'SCREENPROBE.exe'), str(retail)], cwd=out, check=True,
                   timeout=int(os.environ.get('RR95_SCREEN_TIMEOUT', 600)))


if __name__ == '__main__':
    main()
