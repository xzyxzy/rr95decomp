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
    'QUEUEINPROBE.exe': ((
        '@SendMessageToRider@12', '@SetChallengePair@12', '_ClearCopInWorldBits', '_ClearRosterBuffers',
        '_InitializeRosterGlobals', '_SendInWorldMaskSnapshot', '_SendRaceChallenge', '_SendRacerOwnerSnapshot',
        '_UpdateNetworkCounters', '_g_abFloorLog2', '_g_abNetBikeMountState', '_g_abNetPaceCorrections',
        '_g_abNetQueueDirtyHazards', '_g_abNetQueueDirtyTraffic', '_g_abNetQueueHazard', '_g_abNetQueueLight',
        '_g_abNetQueueTrafficSnapshots', '_g_abNetRelayDirtyCopState', '_g_abNetRelayDirtyDamage',
        '_g_abNetRelayDirtyEjection', '_g_abNetRelayDirtyInput', '_g_abNetRelayDirtyOwnerAssign',
        '_g_abNetRelayDirtyRacerStatus', '_g_abNetRelayDirtyRemountFlags', '_g_abNetRelayDirtyUnusedFlags',
        '_g_abNetSendBikePos', '_g_abNetSendDamage', '_g_abNetSendEjection', '_g_abNetSendRemount',
        '_g_abNetSendRiderPos', '_g_abNetStageDirtyBikePos', '_g_abNetStageDirtyChallenge',
        '_g_abNetStageDirtyCopState', '_g_abNetStageDirtyDamage', '_g_abNetStageDirtyHazard',
        '_g_abNetStageDirtyInput', '_g_abNetStageDirtyLight', '_g_abNetStageDirtyOwnerAssign',
        '_g_abNetStageDirtyOwnerRequest', '_g_abNetStageDirtyPace', '_g_abNetStageDirtyRacerStatus',
        '_g_abNetStageDirtyRiderPos', '_g_abNetStageDirtySessionInWorld', '_g_abNetStageDirtySessionOwners',
        '_g_abNetStageDirtyStateUpdate', '_g_abNetStageDirtyTransitions', '_g_abNetStageFrames',
        '_g_adwNetStageRecordCounts', '_g_dwFrameCounter', '_g_dwInputMask', '_g_dwLatencyProbeFrame',
        '_g_dwNetTrafficPending', '_g_nMaxRacerCount', '_g_nNetworkTransport', '_g_pCopRacer', '_g_pPlayerRacer',
    ), (
        '@ApplyRacerDamage@4', '@FindRacerById@4', '@FlushNetworkStatus@4', '@HandleRacerIdByte@4',
        '@ProcessNetworkInput@8', '@PropagateNetworkByRider@16', '@PropagateNetworkToRider@12',
        '@PropagateNetworkUpdate@8', '@QueueNetworkUpdate@16', '@SyncPaceRecord@4', '@TransmitNetworkStatus@4',
        '_IsRacerTableReady',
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
    out = DECOMP / 'build/queue-input-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'QUEUEINPROBE.obj'), str(DECOMP / 'tests/QUEUEINPROBE.C')],
                   cwd=out, env=env, check=True)
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'QUEUEINPROBE.exe'), str(out / 'QUEUEINPROBE.obj'),
                     str(DECOMP / 'build/RACEREPLICATION.obj'), str(DECOMP / 'build/CAMSCROLLCOMMON.obj'), str(DECOMP / 'build/NETQUEUEINCOMMON.obj'), str(DECOMP / 'build/NETQUEUEINCOMMON2.obj'), str(DECOMP / 'build/NETSTAGEQUEUEBSS2.obj'), str(DECOMP / 'build/NETQUEUEINCOMMON3.obj'),
                     'kernel32.lib', 'libcmt.lib'],
                    FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'QUEUEINPROBE.exe'), str(retail)], cwd=out, check=True, timeout=300)


if __name__ == '__main__':
    main()
