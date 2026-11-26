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
    'ANIMPROBE.exe': ((
        '@AllocateEntity@20', '@ApplyBikeImpact@16', '@ComputeRacerViewAngles@12', '@EndRaceWithOutcome@8',
        '@FreeLocalizedStrings@8', '@InitializePixelFormatTable@4', '@LatchForkBranch@4', '@LoadChatMessages@4',
        '@LoadLocalizedString@4', '@LoadLocalizedStrings@12', '@LoadMixerSettings@4', '@PlayVideoClip@12',
        '@PoolAlloc@4', '@ReadAssetHeader@8', '@RefreshDialogFocus@4', '@RestoreBackBuffer@8',
        '@ScheduleEntityPoolReturn@4', '@SendForkChoice@12', '@SetControlFont@4', '@SetNetworkTimeout@4',
        '@SetTrafficSpacing@4', '@SpawnTrafficVehicle@20', '@StartRaceFromCourseSelect@4', '@StopMusicThread@4',
        '@SwitchScreen@4', '@ThrowRiderFromBike@16', '_DAT_0046dcd8', '_DirectDrawCreate@12', '_FindGameCdRoot',
        '_HandleRaceTransition', '_InitializePoolArena', '_InitializeScreenScratchBuffers', '_LoadLocaleFonts',
        '_LoadLocaleLibrary', '_LoadUserSaveData', '_MainDialogProc@16', '_RashInfoWndProc@16', '_RashRootWndProc@16',
        '_RegisterMusicThreadMessages', '_ReleaseLocaleFonts', '_ReleasePoolArena', '_RunGameLoop',
        '_SetupRaceEnvironment', '_ShowErrorMessage', '_ShutdownRaceState', '_ShutdownSubsystems', '_StartTimerEvent',
        '_StopTimerEvent', '__imp__CreateFontA@56', '__imp__GetStockObject@4', '__imp__InitCommonControls@0',
        '__imp__RegCloseKey@4', '__imp__RegEnumKeyExA@32', '__imp__RegEnumValueA@32', '__imp__RegOpenKeyExA@20',
        '__imp__RegQueryValueExA@24', '__imp__RegSetValueExA@24', '__imp__SelectObject@8', '__imp__SetBkMode@8',
        '__imp__SetTextColor@8', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '_g_JoystickCaps',
        '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_aInitialBlankPalette', '_g_abControlByVk',
        '_g_abFullBrightPalette', '_g_abHalfBrightPalette', '_g_abNetPaceCorrections', '_g_abNetworkRacerOwner',
        '_g_aszControlLabels', '_g_bBindingAnyButtonPressed', '_g_bChatState', '_g_bMiniDash',
        '_g_bScreenSaverWasActive', '_g_bSkipJoystickButtonsUp', '_g_hAudioSyncSemaphore', '_g_nHorizonHeight',
        '_g_nRacerAcceleration', '_g_pDirectDraw', '_g_pEntityList', '_g_pRebindingItem', '_g_pszLocaleBuffer',
        '_g_szGamePath', '_g_wNextTrafficLightNumber',
    ), (
        '@MoveRacerForward@12', '@ReleaseGameResources@4', '@SelectRacerAnimFrame@8', '@UpdateHazardActor@4',
        '@UpdatePassiveEntityMotion@4',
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
    out = DECOMP / 'build/anim-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / 'ANIMPROBE.obj'), str(DECOMP / 'tests/ANIMPROBE.C')],
                   cwd=out, env=env, check=True)
    objects = ['ANIMLOOK', 'CARANIM', 'RACERVIS',
               'BIKEPHYSICS', 'MAF', 'COURSETREE', 'COURSETREEBSS', 'GAMEFREE', 'INPUT', 'OBJQUERY', 'FIXMATH', 'PEDSTRN', 'TRAFFICLIGHT', 'MAFBSS', 'MAFBSS2', 'MAFBSS3', 'HUDDRAWBSS', 'PEDSTRNCOMMON', 'RACERVISCOMMON31', 'RACERVISCOMMON30', 'RACERVISCOMMON29', 'RACERVISCOMMON28', 'RACERVISCOMMON27', 'RACERVISCOMMON26', 'RACERVISCOMMON25', 'RACERVISCOMMON24', 'RACERVISCOMMON23', 'RACERVISCOMMON22', 'RACERVISCOMMON21', 'RACERVISCOMMON20', 'RACERVISCOMMON19', 'RACERVISCOMMON18', 'RACERVISCOMMON17', 'RACERVISCOMMON16', 'RACERVISCOMMON15', 'RACERVISCOMMON14', 'RACERVISCOMMON13', 'RACERVISCOMMON12', 'RACERVISCOMMON11', 'RACERVISCOMMON10', 'RACERVISCOMMON9', 'RACERVISCOMMON8', 'RACERVISCOMMON7', 'RACERVISCOMMON6', 'RACERVISCOMMON5', 'RACERVISCOMMON4', 'RACERVISCOMMON3', 'RACERVISCOMMON2', 'RACERVISCOMMON', 'CARANIMCOMMON', 'HUDCOMMON', 'BIKEMOVECOMMON', 'FRAMEPUBLISHCOMMON', 'MAFCOMMON', 'TILEBUILDCOMMON3', 'TILEBUILDCOMMON2']
    run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                     '-out:' + str(out / 'ANIMPROBE.exe'), str(out / 'ANIMPROBE.obj'),
                     *[str(DECOMP / ('build/' + name + '.obj')) for name in objects],
                     'kernel32.lib', 'user32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    subprocess.run([str(out / 'ANIMPROBE.exe'), str(retail)], cwd=out, check=True, timeout=180)


if __name__ == '__main__':
    main()
