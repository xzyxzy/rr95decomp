import os
from pathlib import Path
import re

DECOMP = Path(__file__).resolve().parents[2]
OUT = DECOMP / 'build' / 'regmodel'


def msvc400():
    path = os.environ.get('MSVC400')
    config = DECOMP / 'toolchain.local.bat'
    if not path and config.exists():
        m = re.search(r'^\s*set\s+"?MSVC400=([^"\r\n]+)', config.read_text(), re.I | re.M)
        path = m.group(1).strip() if m else None
    if not path or not (Path(path) / 'bin' / 'cl.exe').exists():
        raise SystemExit('MSVC 4.0 not found: set MSVC400, or write toolchain.local.bat as the README describes')
    return Path(path)


def directx_sdk():
    path = os.environ.get('DXSDK')
    config = DECOMP / 'toolchain.local.bat'
    if not path and config.exists():
        m = re.search(r'^\s*set\s+"?DXSDK=([^"\r\n]+)', config.read_text(), re.I | re.M)
        path = m.group(1).strip() if m else None
    if not path or not (Path(path) / 'include' / 'ddraw.h').exists() or not (Path(path) / 'lib' / 'ddraw.lib').exists():
        raise SystemExit('Period DirectDraw SDK not found: set DXSDK, or write toolchain.local.bat as the README describes')
    return Path(path)


def environment():
    tools, sdk = msvc400(), directx_sdk()
    env = os.environ.copy()
    env.update(INCLUDE=os.pathsep.join((str(tools / 'include'), str(sdk / 'include'))),
               LIB=os.pathsep.join((str(tools / 'lib'), str(sdk / 'lib'))))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    return env


def retail():
    config = DECOMP / 'reccmp-user.yml'
    m = re.search(r'^\s+path:\s*(.+)$', config.read_text(), re.M) if config.exists() else None
    if not m:
        raise SystemExit('no retail path: give one after --retail, or write reccmp-user.yml as the README describes')
    path = Path(m.group(1).strip().strip('"\''))
    return path if path.is_absolute() else DECOMP / path
