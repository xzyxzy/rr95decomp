import re

from test_huffman import DECOMP

PLACEHOLDER = re.compile(r'\b(?:FUN|DAT)_[0-9A-Fa-f]{6,8}\b')


def kept_names(text):
    kept, in_table = set(), False
    for line in text.splitlines():
        if line.startswith('| Placeholder |'):
            in_table = True
        elif in_table and line.startswith('|'):
            kept.update(PLACEHOLDER.findall(line.split('|')[1]))
        else:
            in_table = False
    return kept


def main():
    used = {}
    for path in sorted((DECOMP / 'src').rglob('*')):
        if path.suffix.upper() in ('.C', '.CPP', '.H'):
            for name in PLACEHOLDER.findall(path.read_text(encoding='latin-1')):
                used.setdefault(name, path.relative_to(DECOMP / 'src').as_posix())
    kept = kept_names((DECOMP / 'docs' / 'RE_GLOBAL_NAMING.md').read_text(encoding='utf-8', errors='replace'))
    unlisted = sorted(set(used) - kept)
    assert not unlisted, 'Placeholders with no reason in docs/RE_GLOBAL_NAMING.md: ' + ', '.join(
        '%s (%s)' % (name, used[name]) for name in unlisted)
    print('Placeholders: all %d names left in src are listed with their reason.' % len(used))


if __name__ == '__main__':
    main()
