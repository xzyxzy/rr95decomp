"""Update the README status list from source and intervention records; --check only compares."""
import argparse
import difflib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'overlay'))
from report import records

README = ROOT / 'README.md'
BEGIN, END = '<!-- status:begin -->', '<!-- status:end -->'


def render():
    sources = sum(p.suffix.lower() in ('.c', '.cpp') for p in (ROOT / 'src').iterdir() if p.is_file())
    rows = records()
    kept = json.loads((ROOT / 'docs' / 'kept-invented.json').read_text(encoding='utf-8'))
    return [BEGIN, '## Source status', '',
            f'- **{sources}** top-level C/C++ source files',
            f'- **{len(rows):,}** build-time intervention records in **{len({r["unit"] for r in rows})}** files',
            f'- **{sum(r["cost"] for r in rows):,}** declarations or preprocessor lines inserted by those records',
            f'- **{len(kept)}** [documented exceptions still in source](docs/kept-invented.json)', END]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    text = README.read_bytes().decode('utf-8')
    newline = '\r\n' if '\r\n' in text else '\n'
    lines = text.split(newline)
    if lines.count(BEGIN) != 1 or lines.count(END) != 1 or lines.index(BEGIN) > lines.index(END):
        raise SystemExit('README.md is missing its status block')
    updated = newline.join(lines[:lines.index(BEGIN)] + render() + lines[lines.index(END) + 1:])
    if text == updated:
        print('README.md status is current.')
        return 0
    if args.check:
        sys.stdout.writelines(difflib.unified_diff(text.splitlines(True), updated.splitlines(True),
                                                   'README.md', 'README.md (from the tree)'))
        return 1
    README.write_bytes(updated.encode('utf-8'))
    print('README.md status updated.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
