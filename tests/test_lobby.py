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
#
# SESSION, the lobby and session unit, supplies the lobby popups, mano controls and transport selector. Every
# unresolved symbol is referenced only by SESSION's other functions and control tables, none of which the probe's
# cases reach. The probe's own CloseDialogSession, DecrementSessionCounter, ExecuteDialogCallback,
# InitializeDialogState, InitializeRiderDataSlot and RouteNetworkMessage are the first definitions.
FORCED_LINKS = {
    'LOBBYPROBE.exe': ((
        '@AddRaceResult@24', '@BeginRaceLoading@4', '@CharacterToRacerIndex@4', '@CheckNetworkTimeout@4',
        '@DeactivateNetworkRacer@4', '@EndMessageDialog@4', '@FormatNumberedPlayerName@4', '@GetBikerName@4',
        '@GetNetworkPlayerData@4', '@HandleRaceCommands@4', '@InitializeTextInput@12', '@OpenNetworkSocket@4',
        '@ProcessNetworkMessage@20', '@ProcessRaceSyncPacket@4', '@ReceiveNetworkPacket@16', '@ReceiveUdpPacket@8',
        '@RecordRaceResult@20', '@RefreshDialogFocus@4', '@ReleaseClientRacerAssignments@4', '@RenderDialogItem@8',
        '@ScheduleClientClose@4', '@SendBroadcastPacket@8', '@SendNetworkMessage@24', '@SendNetworkPacket@12',
        '@SetGameMode@4', '@SetRandomSeed@4', '@SwitchScreen@4', '_CloseBroadcastSocket', '_CloseReceiveSocket',
        '_GetPlayerDisplayName', '_GetRandomInt', '_IsRaceActive', '_ProcessActiveRacers', '_ProcessNetworkTransmit',
        '_ProcessSerialNetwork', '_ResetDialogFocus', '_ResetGlobalNetworkState', '_ShutdownNetworkSockets',
        '_TeardownTelephonyLine', '__imp__RegCloseKey@4', '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24',
        '__imp__RegSetValueExA@24', '_g_abClientRaceFinished', '_g_abSessionRoster', '_g_awClientAddressPorts',
        '_g_bDialogTimerActive', '_g_bNetworkRaceEntered', '_g_bPeerConnected', '_g_bRaceOver', '_g_nChatLogLines',
        '_g_nMaxRacerCount', '_g_szChatInput', '_g_szChatLog', '_g_szDlgMessage', '_g_szLocalHostName',
        '_g_szQuickChatValueName',
    ), (
        '@CloseDialogSession@4', '@DecrementSessionCounter@8', '@ExecuteDialogCallback@4', '@InitializeDialogState@4',
        '@InitializeRiderDataSlot@4', '@RouteNetworkMessage@16',
    )),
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
    out = DECOMP / 'build/lobby-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'LOBBYPROBE.obj'), str(DECOMP / 'tests/LOBBYPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                    '-out:' + str(out / 'LOBBYPROBE.exe'), str(out / 'LOBBYPROBE.obj')]
                   + [str(DECOMP / 'build' / (obj + '.obj')) for obj in ('SESSION',)]
                   + ['kernel32.lib', 'user32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'LOBBYPROBE.exe'), str(retail)], cwd=out, check=True, timeout=180)


if __name__ == '__main__':
    main()
