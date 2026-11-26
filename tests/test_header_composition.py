"""Compile the formerly conflicting header/source interfaces in both orders, and show that a
conflicting declaration in each composition is still rejected."""
from collections import defaultdict
import re
import subprocess
import sys

from test_huffman import DECOMP

sys.path.insert(0, str(DECOMP / 'tools/regmodel'))
from toolchain import environment, msvc400

# C++ is relevant to the network transport headers and to the shared camera
# interface. The source-composition checks use the production files as C and
# stop after compilation; they neither link nor run the game.
COMPOSITIONS = (
    ('network', ('NETXMIT.H', 'NETSTAGE.H'), ('C', 'CPP')),
    ('camera', ('CAMERAFRAME.H', 'SPRITEQUAD.H'), ('C', 'CPP')),
    ('popup', ('MENUSCREENS.C', 'MENUINPUT.H'), ('C',)),
    ('dialog', ('MENUSCREENS.C', 'MENUINPUT.H'), ('C',)),
    ('screens', ('MENUSCREENS.C', 'SCREENFLOW.H'), ('C',)),
)

CHECKS = {
    'network': (
        ('TransportId', 'NETWORK_TRANSPORT_TAPI == 388 && RACE_FORWARD_TAPI == NETWORK_TRANSPORT_TAPI'),
        ('TransmitFrame', 'sizeof(NetworkTransmitFrame) == 0x4c'),
        ('StageFrame', 'sizeof(NetworkStageFrame) == 0x4c'),
    ),
    'camera': (
        ('CameraFrame', 'sizeof(g_anCameraFrame) == 40'),
        ('CameraSnapshot', 'sizeof(g_anRenderCameraSnapshot) == 40'),
    ),
    'popup': (('PopupFlag', 'CONTROL_POPUP_BACKGROUND == 0x80000'),),
    'dialog': (
        ('ScreenIds', 'MENU_SCREEN_CREDITS == 7 && MENU_SCREEN_TRACKS == 10 && MENU_SCREEN_NETWORK_TRACKS == 12 && '
                      'MENU_SCREEN_CHAT_MESSAGES == 13 && MENU_SCREEN_BULLETIN == 27 && MENU_SCREEN_END_CREDITS == 35'),
        ('ControlIds', 'CONTROL_CANCEL == 0x8000 && CONTROL_CITY == 16 && CONTROL_SIERRA == 17 && '
                       'CONTROL_PENINSULA == 18 && CONTROL_NAPA == 19 && CONTROL_PCH == 20'),
    ),
    'screens': (
        ('ManoId', 'MENU_SCREEN_MANO == 11'),
        ('SchmoozeId', 'MENU_SCREEN_SCHMOOZE == 26'),
    ),
}

# Each composition must still reject a conflicting declaration: a second definition of a shared
# name placed after both members.
CONFLICTS = {
    'network': (('Transport', 'after', 'enum { NETWORK_TRANSPORT_TAPI = 388 };'),),
    'camera': (('CameraFrame', 'after', 'extern int g_anCameraFrame[9];'),),
    'popup': (('PopupFlag', 'after', 'enum { CONTROL_POPUP_BACKGROUND = 0x80000 };'),),
    'dialog': (('ScreenId', 'after', 'enum { MENU_SCREEN_CREDITS = 7 };'),),
    'screens': (('ManoId', 'after', 'enum { MENU_SCREEN_MANO = 11 };'),),
}


HEADERS = ('SESSIONROSTER.H', 'NETXMIT.H', 'NETSTAGE.H', 'RACEFORWARD.H',
           'MENU.H', 'MENUINPUT.H', 'SCREENFLOW.H', 'HAZARDANIM.H', 'SPRITEQUAD.H',
           'BIKEIMPACT.H')


def check_header_dependencies():
    text = '\n'.join((DECOMP / name).read_text() for name in ('Makefile', 'jpeg.mak')).replace('\\\n', ' ')
    macros = dict(re.findall(r'^(\w+)[ \t]*=[ \t]*(.*)$', text, re.M))

    def expand(value):
        while '$(' in value:
            value = re.sub(r'\$\((\w+)\)', lambda m: macros.get(m.group(1), ''), value)
        return value.replace('\\', '/').lower()

    rules = defaultdict(set)
    for left, right in re.findall(r'^([^\s!#][^:\n]*):([^\n]*)$', text, re.M):
        for target in expand(left).split():
            if target.endswith('.obj'):
                rules[target].update(expand(right).split())
    files = {p.relative_to(DECOMP).as_posix().lower(): p
             for p in (DECOMP / 'src').rglob('*') if p.suffix.lower() in ('.c', '.cpp', '.h')}
    includes = defaultdict(set)
    for key, path in files.items():
        for inc in re.findall(r'^\s*#\s*include\s+"([^"]+)"', path.read_text(), re.M):
            candidates = ((path.parent / inc).relative_to(DECOMP).as_posix().lower(), 'src/' + inc.lower())
            target = next((name for name in candidates if name in files), None)
            if target:
                includes[key].add(target)
    count = 0
    for key, path in files.items():
        obj = 'build/' + path.stem.lower() + '.obj'
        if path.suffix.lower() not in ('.c', '.cpp') or obj not in rules:
            continue
        seen, pending = set(), list(includes[key])
        while pending:
            inc = pending.pop()
            if inc not in seen:
                seen.add(inc)
                pending.extend(includes[inc] - seen)
        for header in HEADERS:
            dependency = 'src/' + header.lower()
            if dependency in seen:
                assert dependency in rules[obj], '%s is missing the transitive prerequisite %s' % (obj, header)
                count += 1
    print('PASS: %d transitive prerequisites across %d shared interfaces' % (count, len(HEADERS)))


def compile_case(out, env, label, language, text):
    # A source file with intervention records is included as the build compiles it, from build/overlay/src.
    source = out / (label + '.' + language)
    source.write_text(text)
    result = subprocess.run([str(msvc400() / 'bin/cl.exe'), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                             '-DWIN32', '-D_WINDOWS', '-I' + str(DECOMP / 'build/overlay/src'), '-I' + str(DECOMP / 'src'),
                             '-Fo' + str(out / (label + '.obj')), str(source)],
                            cwd=out, env=env, capture_output=True, text=True, errors='replace', timeout=120)
    log = result.stdout + result.stderr
    (out / (label + '.log')).write_text(log)
    return result.returncode, log


def main():
    check_header_dependencies()
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    out = DECOMP / 'build/header-composition-tests'
    out.mkdir(exist_ok=True)
    env = environment()
    count = rejected = 0
    for group, includes, languages in COMPOSITIONS:
        for reverse in (False, True):
            ordered = tuple(reversed(includes)) if reverse else includes
            for language in languages:
                label = '%s-%s-%s' % (group, 'reverse' if reverse else 'forward', language.lower())
                text = ''.join('#include "%s"\n' % name for name in ordered)
                text += ''.join('typedef char HeaderCheck%s[(%s) ? 1 : -1];\n' % (name, condition)
                                for name, condition in CHECKS[group])
                code, log = compile_case(out, env, label, language, text)
                assert code == 0, '%s failed to compose:\n%s' % (label, log)
                assert 'warning C' not in log, '%s introduced a compiler warning:\n%s' % (label, log)
                count += 1
                for name, where, conflict in CONFLICTS[group]:
                    lines = ['#include "%s"\n' % include for include in ordered]
                    lines.insert(1 if where == 'between' else len(lines), conflict + '\n')
                    probe = '%s-conflict%s' % (label, name)
                    code, log = compile_case(out, env, probe, language, ''.join(lines))
                    assert code != 0 and 'error C' in log, '%s accepted a conflicting declaration:\n%s' % (probe, log)
                    rejected += 1
    print('PASS: %d header/source compositions, both orders, unchanged values/layouts and no warnings' % count)
    print('PASS: %d conflicting declarations rejected across the same compositions' % rejected)


if __name__ == '__main__':
    main()
