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
# Several telephony objects hold more than one probe target: TAPISESSION (session start, line initialization and line
# shutdown, the telephony state, the application name, the pooled empty string, the answer setup, dialing, call
# parameters, the line loop, the line callbacks, local buffers, line queries, error prompts, the network dialog and
# its phonebook getter), TAPIKEY (the registry value name, the line-device helpers and the phone-number formatting) and
# PHONEREG (the phonebook registry helpers, the phonebook dialog and the country list). Every unresolved symbol is
# referenced only by those objects' other functions, none of which the probes' cases reach; the probes link without
# tapi32.lib, so TAPI imports among them stay unresolved. The duplicates are the probes' existing spies, the first
# definitions, such as TAPIDIALOGPROBE's EnableNetworkDialogControls, PopulateLineDeviceList and ValidateLineDevice and
# TAPISESSIONPROBE's TeardownTelephonyLine and InitializeTelephony.
FORCED_LINKS = {
    'SERCONNECTPROBE.exe': ((), ('@StartSerialRead@4',)),
    'TAPIQUERYPROBE.exe': ((
        '@CreateDirectConnection@4', '@CreatePhonebookEntry@12', '@CreateSerialConnection@4',
        '@DeletePhonebookEntry@8', '@EndMessageDialog@4', '@EnumerateLocations@16', '@FindPhonebookEntry@4',
        '@LoadPhonebookRegistry@4', '@PopulateLineDeviceList@4', '@RefreshDialogFocus@4', '@SavePhonebookEntry@4',
        '@SetControlFont@4', '@TranslatePhoneNumber@4', '@UpdateRedialFields@8', '@ValidateLineDevice@4',
        '_CloseSerialConnection', '_FreePhonebookEntries', '_PhonebookDialogProc@16', '_SetRaceTermination',
        '_ShowErrorMessage', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '_g_CurrentPhonebookEntry',
        '_g_JoystickCaps', '_g_abControlByVk', '_g_abLineDeviceRetired', '_g_aszControlLabels',
        '_g_bBindingAnyButtonPressed', '_g_bRaceChallengeInProgress', '_g_bSkipJoystickButtonsUp',
        '_g_dwLineDevConfigSize', '_g_dwMainWindow', '_g_dwSessionCounter', '_g_hActiveDialog', '_g_hTapiInstance',
        '_g_nAwaitedLineRequest', '_g_nCallStateChanged', '_g_nCallStateWaitDone', '_g_nLineReplyReceived',
        '_g_nLineReplyWaitDone', '_g_nLineRequestResult', '_g_pLocaleStrings', '_g_pPhonebookHead',
        '_g_pRebindingItem', '_g_szRegTapi', '_lineAnswer@12', '_lineClose@4', '_lineDeallocateCall@4',
        '_lineDial@12', '_lineDrop@12', '_lineGetID@24', '_lineInitialize@20', '_lineMakeCall@20', '_lineOpen@36',
        '_lineSetDevConfig@16', '_lineSetStatusMessages@12', '_lineShutdown@4', '_lineTranslateDialog@20',
    ), ('@AllocOrClearLocalBuffer@12', '@HandleLineError@4')),
    'PHONEBOOKPROBE.exe': ((
        '@CreateDirectConnection@4', '@CreateSerialConnection@4', '@EndMessageDialog@4', '@RefreshDialogFocus@4',
        '_CloseSerialConnection', '_SetRaceTermination', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8',
        '_g_JoystickCaps', '_g_abControlByVk', '_g_aszControlLabels', '_g_bBindingAnyButtonPressed',
        '_g_bRaceChallengeInProgress', '_g_bSkipJoystickButtonsUp', '_g_dwSessionCounter', '_g_hTapiInstance',
        '_g_nCallStateChanged', '_g_nLineReplyReceived', '_g_nLineRequestResult', '_g_pRebindingItem',
        '_lineAnswer@12', '_lineClose@4', '_lineDeallocateCall@4', '_lineDial@12', '_lineDrop@12',
        '_lineGetAddressCaps@24', '_lineGetAddressStatus@12', '_lineGetCallStatus@8', '_lineGetCountry@12',
        '_lineGetDevCaps@20', '_lineGetID@24', '_lineGetIcon@12', '_lineGetTranslateCaps@12', '_lineInitialize@20',
        '_lineMakeCall@20', '_lineNegotiateAPIVersion@24', '_lineOpen@36', '_lineSetCurrentLocation@8',
        '_lineSetDevConfig@16', '_lineSetStatusMessages@12', '_lineShutdown@4', '_lineTranslateAddress@28',
        '_lineTranslateDialog@20',
    ), ('@EnumerateLocations@16', '@PopulateCountryList@8', '@TranslatePhoneNumber@4')),
    'PHONEFMTPROBE.exe': ((
        '@CreateDirectConnection@4', '@CreateSerialConnection@4', '@EndMessageDialog@4', '@RefreshDialogFocus@4',
        '@SetControlFont@4', '_CloseSerialConnection', '_SetRaceTermination', '__imp__joyGetDevCapsA@12',
        '__imp__joyGetPosEx@8', '_g_CurrentPhonebookEntry', '_g_JoystickCaps', '_g_abControlByVk',
        '_g_abLineDeviceRetired', '_g_aszControlLabels', '_g_bBindingAnyButtonPressed', '_g_bRaceChallengeInProgress',
        '_g_bSkipJoystickButtonsUp', '_g_dwLineDevConfigSize', '_g_dwSessionCounter', '_g_hActiveDialog',
        '_g_hTapiInstance', '_g_nAwaitedLineRequest', '_g_nCallStateChanged', '_g_nCallStateWaitDone',
        '_g_nLineReplyReceived', '_g_nLineReplyWaitDone', '_g_nLineRequestResult', '_g_pPhonebookHead',
        '_g_pRebindingItem', '_lineAnswer@12', '_lineClose@4', '_lineDeallocateCall@4', '_lineDial@12',
        '_lineDrop@12', '_lineGetAddressCaps@24', '_lineGetAddressStatus@12', '_lineGetCallStatus@8',
        '_lineGetDevCaps@20', '_lineGetID@24', '_lineGetIcon@12', '_lineInitialize@20', '_lineMakeCall@20',
        '_lineNegotiateAPIVersion@24', '_lineOpen@36', '_lineSetDevConfig@16', '_lineSetStatusMessages@12',
        '_lineShutdown@4', '_lineTranslateDialog@20',
    ), ('@AllocOrClearLocalBuffer@12', '@HandleLineError@4')),
    'TAPIDEVICEPROBE.exe': ((
        '@CreateDirectConnection@4', '@CreateSerialConnection@4', '@EndMessageDialog@4', '@RefreshDialogFocus@4',
        '@SetControlFont@4', '_CloseSerialConnection', '_SetRaceTermination', '__imp__joyGetDevCapsA@12',
        '__imp__joyGetPosEx@8', '_g_JoystickCaps', '_g_abControlByVk', '_g_aszControlLabels',
        '_g_bBindingAnyButtonPressed', '_g_bRaceChallengeInProgress', '_g_bSkipJoystickButtonsUp',
        '_g_dwSessionCounter', '_g_hActiveDialog', '_g_nAwaitedLineRequest', '_g_nCallStateChanged',
        '_g_nCallStateWaitDone', '_g_nLineReplyReceived', '_g_nLineReplyWaitDone', '_g_nLineRequestResult',
        '_g_pRebindingItem', '_lineAnswer@12', '_lineDeallocateCall@4', '_lineDial@12', '_lineDrop@12',
        '_lineGetAddressCaps@24', '_lineGetAddressStatus@12', '_lineGetCallStatus@8', '_lineGetCountry@12',
        '_lineGetDevCaps@20', '_lineGetTranslateCaps@12', '_lineInitialize@20', '_lineMakeCall@20',
        '_lineSetCurrentLocation@8', '_lineSetDevConfig@16', '_lineSetStatusMessages@12', '_lineShutdown@4',
        '_lineTranslateAddress@28', '_lineTranslateDialog@20',
    ), (
        '@AllocOrClearLocalBuffer@12', '@GetLineAddressStatus@12', '@GetLineDeviceCaps@12', '@HandleLineError@4',
        '@NegotiateApiVersion@4',
    )),
    'TAPIDIALOGPROBE.exe': ((
        '@CreateDirectConnection@4', '@CreateSerialConnection@4', '@EndMessageDialog@4', '@RefreshDialogFocus@4',
        '_CloseSerialConnection', '_SetRaceTermination', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8',
        '_g_JoystickCaps', '_g_abControlByVk', '_g_abLineDeviceRetired', '_g_aszControlLabels',
        '_g_bBindingAnyButtonPressed', '_g_bRaceChallengeInProgress', '_g_bSkipJoystickButtonsUp',
        '_g_dwLineDevConfigSize', '_g_dwSessionCounter', '_g_hTapiInstance', '_g_nAwaitedLineRequest',
        '_g_nCallStateChanged', '_g_nCallStateWaitDone', '_g_nLineReplyReceived', '_g_nLineReplyWaitDone',
        '_g_nLineRequestResult', '_g_pPhonebookHead', '_g_pRebindingItem', '_lineAnswer@12', '_lineClose@4',
        '_lineDeallocateCall@4', '_lineDial@12', '_lineDrop@12', '_lineGetAddressCaps@24', '_lineGetAddressStatus@12',
        '_lineGetCallStatus@8', '_lineGetCountry@12', '_lineGetDevCaps@20', '_lineGetID@24', '_lineGetIcon@12',
        '_lineGetTranslateCaps@12', '_lineInitialize@20', '_lineMakeCall@20', '_lineNegotiateAPIVersion@24',
        '_lineOpen@36', '_lineSetCurrentLocation@8', '_lineSetDevConfig@16', '_lineSetStatusMessages@12',
        '_lineShutdown@4', '_lineTranslateAddress@28', '_lineTranslateDialog@20',
    ), (
        '@CreatePhonebookEntry@12', '@DeletePhonebookEntry@8', '@EnableNetworkDialogControls@4',
        '@EnumerateLocations@16', '@FindPhonebookEntry@4', '@LoadPhonebookRegistry@4', '@PopulateLineDeviceList@4',
        '@SavePhonebookEntry@4', '@TranslatePhoneNumber@4', '@UpdateRedialFields@8', '@ValidateLineDevice@4',
        '_FreePhonebookEntries', '_PhonebookDialogProc@16',
    )),
    'MODEMPROBE.exe': ((
        '@CreateDirectConnection@4', '@CreateSerialConnection@4', '@EndMessageDialog@4', '@RefreshDialogFocus@4',
        '_CloseSerialConnection', '_SetRaceTermination', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8',
        '_g_JoystickCaps', '_g_abControlByVk', '_g_abLineDeviceRetired', '_g_aszControlLabels',
        '_g_bBindingAnyButtonPressed', '_g_bRaceChallengeInProgress', '_g_bSkipJoystickButtonsUp',
        '_g_dwLineDevConfigSize', '_g_dwSessionCounter', '_g_hTapiInstance', '_g_nAwaitedLineRequest',
        '_g_nCallStateChanged', '_g_nCallStateWaitDone', '_g_nLineReplyReceived', '_g_nLineReplyWaitDone',
        '_g_nLineRequestResult', '_g_pPhonebookHead', '_g_pRebindingItem', '_g_szRegTapi', '_lineAnswer@12',
        '_lineClose@4', '_lineDeallocateCall@4', '_lineDial@12', '_lineDrop@12', '_lineGetAddressCaps@24',
        '_lineGetAddressStatus@12', '_lineGetCallStatus@8', '_lineGetDevCaps@20', '_lineGetID@24',
        '_lineInitialize@20', '_lineMakeCall@20', '_lineNegotiateAPIVersion@24', '_lineOpen@36',
        '_lineSetDevConfig@16', '_lineSetStatusMessages@12', '_lineShutdown@4', '_lineTranslateDialog@20',
    ), ()),
    'TAPISESSIONPROBE.exe': ((
        '@CreatePhonebookEntry@12', '@CreateSerialConnection@4', '@DeletePhonebookEntry@8', '@EnumerateLocations@16',
        '@FindPhonebookEntry@4', '@LoadPhonebookRegistry@4', '@PopulateLineDeviceList@4', '@RefreshDialogFocus@4',
        '@SavePhonebookEntry@4', '@SetControlFont@4', '@TranslatePhoneNumber@4', '@UpdateRedialFields@8',
        '@ValidateLineDevice@4', '_CloseSerialConnection', '_FreePhonebookEntries', '_PhonebookDialogProc@16',
        '_SetRaceTermination', '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '_g_CurrentPhonebookEntry',
        '_g_JoystickCaps', '_g_abControlByVk', '_g_abLineDeviceRetired', '_g_aszControlLabels',
        '_g_bBindingAnyButtonPressed', '_g_bRaceChallengeInProgress', '_g_bSkipJoystickButtonsUp', '_g_hActiveDialog',
        '_g_hTapiInstance', '_g_nAwaitedLineRequest', '_g_nCallStateChanged', '_g_nCallStateWaitDone',
        '_g_nLineReplyReceived', '_g_nLineReplyWaitDone', '_g_nLineRequestResult', '_g_pPhonebookHead',
        '_g_pRebindingItem', '_g_szRegTapi', '_lineAnswer@12', '_lineClose@4', '_lineDeallocateCall@4',
        '_lineDial@12', '_lineDrop@12', '_lineGetAddressCaps@24', '_lineGetAddressStatus@12', '_lineGetCallStatus@8',
        '_lineGetDevCaps@20', '_lineGetID@24', '_lineInitialize@20', '_lineMakeCall@20',
        '_lineNegotiateAPIVersion@24', '_lineShutdown@4', '_lineTranslateDialog@20',
    ), (
        '@DialPhoneNumber@12', '@GetLineAddressStatus@12', '@GetLineDeviceCaps@12', '@HandleLineError@4',
        '@NegotiateApiVersion@4', '_ClearGlobalNetworkState', '_HandleNetworkDialogInit', '_InitializeTelephony',
        '_NetworkDialogProc@16', '_TeardownTelephonyLine', '_g_szDataModemClass',
    )),
    'TAPICALLPROBE.exe': ((
        '@CreateDirectConnection@4', '@CreatePhonebookEntry@12', '@DeletePhonebookEntry@8', '@EnumerateLocations@16',
        '@FindPhonebookEntry@4', '@LoadPhonebookRegistry@4', '@PopulateLineDeviceList@4', '@RefreshDialogFocus@4',
        '@SavePhonebookEntry@4', '@SetControlFont@4', '@TranslatePhoneNumber@4', '@UpdateRedialFields@8',
        '@ValidateLineDevice@4', '_CloseSerialConnection', '_FreePhonebookEntries', '_PhonebookDialogProc@16',
        '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '_g_CurrentPhonebookEntry', '_g_JoystickCaps',
        '_g_abControlByVk', '_g_abLineDeviceRetired', '_g_aszControlLabels', '_g_bBindingAnyButtonPressed',
        '_g_bSkipJoystickButtonsUp', '_g_dwLineDevConfigSize', '_g_dwMainWindow', '_g_hActiveDialog',
        '_g_hTapiInstance', '_g_nCallStateWaitDone', '_g_nLineReplyWaitDone', '_g_pPhonebookHead',
        '_g_pRebindingItem', '_g_szRegTapi', '_lineClose@4', '_lineDeallocateCall@4', '_lineDial@12', '_lineDrop@12',
        '_lineGetAddressCaps@24', '_lineGetAddressStatus@12', '_lineGetCallStatus@8', '_lineGetDevCaps@20',
        '_lineInitialize@20', '_lineMakeCall@20', '_lineNegotiateAPIVersion@24', '_lineOpen@36',
        '_lineSetDevConfig@16', '_lineSetStatusMessages@12', '_lineShutdown@4', '_lineTranslateDialog@20',
    ), (
        '@AllocOrClearLocalBuffer@12', '@HandleLineError@4', '_ShutdownTelephonyLine', '_TeardownTelephonyLine',
        '_g_szDataModemClass',
    )),
    'TAPIDIALPROBE.exe': ((
        '@CreateDirectConnection@4', '@CreatePhonebookEntry@12', '@CreateSerialConnection@4',
        '@DeletePhonebookEntry@8', '@EndMessageDialog@4', '@EnumerateLocations@16', '@FindPhonebookEntry@4',
        '@LoadPhonebookRegistry@4', '@PopulateLineDeviceList@4', '@RefreshDialogFocus@4', '@SavePhonebookEntry@4',
        '@SetControlFont@4', '@TranslatePhoneNumber@4', '@UpdateRedialFields@8', '@ValidateLineDevice@4',
        '_CloseSerialConnection', '_FreePhonebookEntries', '_PhonebookDialogProc@16', '_SetRaceTermination',
        '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '_g_CurrentPhonebookEntry', '_g_JoystickCaps',
        '_g_abControlByVk', '_g_abLineDeviceRetired', '_g_aszControlLabels', '_g_bBindingAnyButtonPressed',
        '_g_bRaceChallengeInProgress', '_g_bSkipJoystickButtonsUp', '_g_dwLineDevConfigSize', '_g_dwMainWindow',
        '_g_dwSessionCounter', '_g_hActiveDialog', '_g_hTapiInstance', '_g_nAwaitedLineRequest',
        '_g_nCallStateChanged', '_g_nCallStateWaitDone', '_g_nLineReplyReceived', '_g_nLineReplyWaitDone',
        '_g_nLineRequestResult', '_g_pPhonebookHead', '_g_pRebindingItem', '_g_szRegTapi', '_lineAnswer@12',
        '_lineClose@4', '_lineDeallocateCall@4', '_lineDrop@12', '_lineGetAddressCaps@24', '_lineGetAddressStatus@12',
        '_lineGetCallStatus@8', '_lineGetDevCaps@20', '_lineGetID@24', '_lineInitialize@20',
        '_lineNegotiateAPIVersion@24', '_lineOpen@36', '_lineSetDevConfig@16', '_lineSetStatusMessages@12',
        '_lineShutdown@4', '_lineTranslateDialog@20',
    ), (
        '@AllocOrClearLocalBuffer@12', '@GetCallStatus@8', '@GetLineAddressCaps@20', '@HandleLineError@4',
        '@RunMessageLoop@4', '@WaitForLineCallback@4', '_ShowOutOfMemoryError',
    )),
    'TAPIINITPROBE.exe': ((
        '@CreateDirectConnection@4', '@CreatePhonebookEntry@12', '@CreateSerialConnection@4',
        '@DeletePhonebookEntry@8', '@EndMessageDialog@4', '@EnumerateLocations@16', '@FindPhonebookEntry@4',
        '@LoadPhonebookRegistry@4', '@PopulateLineDeviceList@4', '@RefreshDialogFocus@4', '@SavePhonebookEntry@4',
        '@SetControlFont@4', '@TranslatePhoneNumber@4', '@UpdateRedialFields@8', '@ValidateLineDevice@4',
        '_CloseSerialConnection', '_FreePhonebookEntries', '_PhonebookDialogProc@16', '_SetRaceTermination',
        '__imp__joyGetDevCapsA@12', '__imp__joyGetPosEx@8', '_g_CurrentPhonebookEntry', '_g_JoystickCaps',
        '_g_abControlByVk', '_g_abLineDeviceRetired', '_g_aszControlLabels', '_g_bBindingAnyButtonPressed',
        '_g_bRaceChallengeInProgress', '_g_bSkipJoystickButtonsUp', '_g_dwLineDevConfigSize', '_g_dwMainWindow',
        '_g_dwSessionCounter', '_g_hActiveDialog', '_g_nAwaitedLineRequest', '_g_nCallStateChanged',
        '_g_nCallStateWaitDone', '_g_nLineReplyReceived', '_g_nLineReplyWaitDone', '_g_nLineRequestResult',
        '_g_pPhonebookHead', '_g_pRebindingItem', '_g_szRegTapi', '_lineAnswer@12', '_lineClose@4',
        '_lineDeallocateCall@4', '_lineDial@12', '_lineDrop@12', '_lineGetAddressCaps@24', '_lineGetAddressStatus@12',
        '_lineGetCallStatus@8', '_lineGetDevCaps@20', '_lineGetID@24', '_lineMakeCall@20',
        '_lineNegotiateAPIVersion@24', '_lineOpen@36', '_lineSetDevConfig@16', '_lineSetStatusMessages@12',
        '_lineShutdown@4', '_lineTranslateDialog@20',
    ), ('@HandleLineError@4', '_ConfirmDialPrompt', '_TapiLineCallback@24', '_g_szTapiAppName')),
}


def main():
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('\"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    tools = msvc400()
    env = dict(os.environ, INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/tapi-tests'
    out.mkdir(exist_ok=True)
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    for probe, objects in (
        ('TAPIQUERYPROBE', ('TAPISESSION',)),
        ('PHONEBOOKPROBE', ('TAPIKEY', 'TAPISESSION', 'LINELOOPBSS', 'PHONEEDITBSS')),
        ('PHONEFMTPROBE', ('TAPIKEY', 'TAPISESSION')),
        ('TAPIDEVICEPROBE', ('TAPIKEY', 'TAPISESSION', 'TAPIINITBSS', 'PHONEEDITBSS')),
        ('TAPIDIALOGPROBE', ('TAPISESSION', 'TAPIKEY')),
        ('TAPICALLPROBE', ('TAPISESSION',)),
        ('TAPIINITPROBE', ('TAPISESSION',)),
        ('MODEMPROBE', ('TAPISESSION',)),
        ('TAPIDIALPROBE', ('TAPISESSION',)),
        ('TAPISESSIONPROBE', ('TAPISESSION',)),
        ('SERCONNECTPROBE', ('SERIAL', 'SERIALIO', 'SERCREATE', 'SERDIRECTCREATE', 'SERCLOSE', 'COPTRANSBSS')),
    ):
        if 'TAPISESSION' in objects:
            objects = ('INPUT',) + objects
        source = DECOMP / 'tests' / (probe + ('.CPP' if probe == 'SERCONNECTPROBE' else '.C'))
        flags = ['-GX'] if source.suffix == '.CPP' else []
        subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT']
                       + flags + ['-Fo' + str(out / (probe + '.obj')), str(source)],
                       cwd=out, env=env, check=True)
        run_pinned_link([str(tools / 'bin/link.exe'), '-nologo', '-subsystem:console',
                         '-out:' + str(out / (probe + '.exe')), str(out / (probe + '.obj'))]
                        + [str(DECOMP / 'build' / (name + '.obj')) for name in objects]
                        + ['kernel32.lib', 'user32.lib', 'advapi32.lib', 'libcmt.lib'],
                        FORCED_LINKS, cwd=out, env=env)
        command = [str(out / (probe + '.exe')), str(retail)]
        if probe == 'TAPIDIALOGPROBE':
            command.append(str(DECOMP / 'build/ROADRASH.EXE'))
        subprocess.run(command, cwd=out, check=True, timeout=120)


if __name__ == '__main__':
    main()
