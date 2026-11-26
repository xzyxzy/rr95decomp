"""The Status list in the repository's front-page README.md matches the tree: tools/status.py --check, no build."""
import subprocess
import sys
from pathlib import Path

DECOMP = Path(__file__).resolve().parents[1]


def main():
    result = subprocess.run([sys.executable, str(DECOMP / 'tools' / 'status.py'), '--check'],
                            capture_output=True, text=True, encoding='utf-8', errors='replace')
    print(result.stdout.rstrip())
    assert result.returncode == 0, 'README.md status is out of date: run python tools/status.py'


if __name__ == '__main__':
    main()
