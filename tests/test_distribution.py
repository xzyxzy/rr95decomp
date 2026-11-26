"""Reject private inputs and built executables before publishing the source tree."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PRIVATE_NAMES = ('ROADRASH.EXE.gzf', 'docs/enu_strings.txt', 'ROADRASH.EXE.enc', 'ROADRASH.EXE')


def main():
    # Also test in an empty or unstaged checkout. Tracked files must be checked even when ignored.
    for name in PRIVATE_NAMES + ('build/ROADRASH.EXE', 'reccmp-user.yml', 'toolchain.local.bat'):
        subprocess.run(['git', 'check-ignore', '--no-index', '-q', '--', name], cwd=ROOT, check=True)
    output = subprocess.check_output(['git', 'ls-files', '-z', '--cached', '--others', '--exclude-standard'], cwd=ROOT)
    rejected = []
    for raw in output.split(b'\0'):
        if not raw:
            continue
        path = ROOT / raw.decode('utf-8')
        name = path.name.lower()
        if (path.suffix.lower() in {'.gzf', '.enc', '.exe'} or
                name in {'enu_strings.txt', 'reccmp-user.yml', 'toolchain.local.bat'}):
            rejected.append(raw.decode('utf-8'))
        elif path.is_file():
            with path.open('rb') as source:
                if source.read(2) == b'MZ':
                    rejected.append(raw.decode('utf-8'))
    if rejected:
        raise SystemExit('Remove private files from the distribution:\n' + '\n'.join(rejected))
    print('PASS: private inputs and built executables are excluded from the source distribution')


if __name__ == '__main__':
    main()
