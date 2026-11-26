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
    'BITMAPPROBE.exe': ((
        '@AddRaceResult@24', '@ArrangeDialogControls@12', '@BeginRaceLoading@4', '@BlitRemappedSkinBitmap@4',
        '@CaptureJoystick@8', '@CharacterToRacerIndex@4', '@CheckNetworkTimeout@4', '@CloseNetworkSocket@4',
        '@DeactivateNetworkRacer@4', '@EncodeHexString@12', '@EndMessageDialog@4', '@FormatNumberedPlayerName@4',
        '@GetBikerName@4', '@GetLocalAddress@8', '@GetNetworkPlayerData@4', '@HandleRaceCommands@4',
        '@InitializeNetworkClient@8', '@InitializeTextInput@12', '@OpenNetworkSocket@4', '@ProcessGameFrame@4',
        '@ProcessNetworkMessage@20', '@ProcessRaceSyncPacket@4', '@ReceiveNetworkPacket@16', '@ReceiveUdpPacket@8',
        '@RecordRaceResult@20', '@RefreshDialogFocus@4', '@ReleaseClientRacerAssignments@4', '@ReleaseJoystick@4',
        '@RenderDialogItem@8', '@ResetAllNetworkClients@8', '@ResetClientConnection@4', '@RestoreLostSurface@4',
        '@RunPaletteFade@4', '@ScheduleClientClose@4', '@SelectPlayerLevel@4', '@SendBroadcastPacket@8',
        '@SendNetworkDatagram@16', '@SendNetworkMessage@24', '@SendNetworkPacket@12', '@SetGameMode@4',
        '@SetNetworkTimeout@4', '@SetRandomSeed@4', '@ShutdownAudioOutput@4', '@StagePendingScreen@8',
        '@StepRaceFrame@4', '@StopMusicThread@4', '@SwitchScreen@4', '_AnimatePaletteFade@20',
        '_AnimatePaletteFadeOut@20', '_CaptureGameBuffers', '_CloseBroadcastSocket', '_CloseReceiveSocket',
        '_DrawTexturedQuad', '_GetNetworkTimeout', '_GetPlayerDisplayName', '_GetRandomInt',
        '_GetSelectedPhonebookName', '_InitializeGameTimer', '_InitializeNetworkLayer', '_InitializeRaceAudio',
        '_InitiateNetworkConnection', '_IsRaceActive', '_LoadRace', '_PopDialogCursor', '_ProcessActiveRacers',
        '_ProcessNetworkTransmit', '_ProcessSerialNetwork', '_PushDialogCursor', '_RenderGameScreen', '_RenderHUD',
        '_ResetDialogFocus', '_ResetGlobalNetworkState', '_RosterDialogProc@16', '_ShowErrorMessage',
        '_ShowMessageDialog', '_ShowNetworkSetupDialog', '_ShutdownNetworkSockets', '_ShutdownRace',
        '_TeardownTelephonyLine', '__imp__DialogBoxParamA@20', '__imp__DispatchMessageA@4',
        '__imp__GetKeyboardLayoutNameA@4', '__imp__GetKeyboardState@4', '__imp__GetMessageA@16', '__imp__KillTimer@8',
        '__imp__LoadCursorA@8', '__imp__PeekMessageA@20', '__imp__PostMessageA@16', '__imp__PostQuitMessage@4',
        '__imp__RegCloseKey@4', '__imp__RegFlushKey@4', '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24',
        '__imp__RegSetValueExA@24', '__imp__SetCursor@4', '__imp__SetTimer@16', '__imp__TranslateMessage@4',
        '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '_g_JoystickCaps', '_g_SelectedHostEntry',
        '_g_aBlackPalette', '_g_aTextureQuadVertices', '_g_abControlByVk', '_g_abHalfBrightPalette',
        '_g_aszControlLabels', '_g_bBindingAnyButtonPressed', '_g_bChatState', '_g_bHasJoinedNetwork', '_g_bInset',
        '_g_bIsNetworkHost', '_g_bLinkLatencyFrames', '_g_bOpponentList', '_g_bPlayerFinishOrder',
        '_g_bRaceChallengeInProgress', '_g_bRaceMessageIsPinned', '_g_bRaceOver', '_g_bSkipJoystickButtonsUp',
        '_g_bSkipRaceFades', '_g_bSnapshotRequest', '_g_bSuppressFramesCatchUp', '_g_dwGameMode', '_g_dwInsetX',
        '_g_dwInsetY', '_g_dwMainWindow', '_g_dwNetPublishBits', '_g_dwNetRemoteFrame', '_g_dwRaceLoopActive',
        '_g_dwRenderBottom', '_g_dwRenderLeftBound', '_g_dwRenderTop', '_g_dwRenderWidth', '_g_dwSavedNetworkTimeout',
        '_g_dwScreenWidth', '_g_dwSessionCounter', '_g_liPerfFrequency', '_g_liRaceClockOrigin', '_g_nClipHighX',
        '_g_nClipHighY', '_g_nClipLowX', '_g_nClipLowY', '_g_nCountdownRemaining', '_g_nCountdownStart',
        '_g_nGameRaceState', '_g_nMatteLoadCount', '_g_nMaxRacerCount', '_g_nNetworkBikerMode',
        '_g_nNetworkTrafficEnabled', '_g_nRaceEndDelay', '_g_nRaceTickCount', '_g_pFrameBuffer', '_g_pLocaleStrings',
        '_g_pPrimaryDDSurface', '_g_pQuadQueueNextNode', '_g_pRebindingItem', '_g_pScreenPalette', '_g_szChatLog',
        '_g_szDlgMessage', '_g_szHudRaceMessage', '_g_szLocalHostName', '_g_szQuickChatValueName',
    ), ('@OpenAssetFile@4',)),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = build_environment()
    out = DECOMP / 'build/bitmap-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'BITMAPPROBE.obj'), str(DECOMP / 'tests/BITMAPPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = [str(DECOMP / 'build' / (name + '.obj'))
               for name in ('INPUT', 'RACESTART', 'SESSION', 'NETMSGBSS', 'HUDDRAW', 'HUDDRAWBSS', 'HUDCOMMON3', 'NETQUEUEINCOMMON2', 'AIDRIVECOMMON')]
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'BITMAPPROBE.exe'), str(out / 'BITMAPPROBE.obj'), *objects,
                     'kernel32.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'BITMAPPROBE.exe'), str(retail)], cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
