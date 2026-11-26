"""The kept-invented-line registry must remain present and carry measured proof."""
import json
import re
from pathlib import Path

DECOMP = Path(__file__).resolve().parents[1]


def validate(rows, source=None):
    seen = set()
    source = source or (DECOMP / 'src')
    for row in rows:
        identity = (row['file'], row['line'])
        assert identity not in seen, 'Repeated kept line: %s' % (identity,)
        seen.add(identity)
        assert row['category'] in ('symbol order', 'file-scope table', 'header', 'other'), identity
        path = source / row['file']
        assert path.is_file(), 'Kept file is gone: ' + row['file']
        lines = [line.split('//')[0].rstrip() for line in path.read_text(encoding='ascii').splitlines()]
        assert row['line'] in lines, 'Kept line is gone: %s: %s' % identity
        assert row.get('proof'), 'No measured proof: %s: %s' % identity
        for proof in row['proof']:
            assert proof.get('unit') and proof.get('anchor'), 'Proof lacks its measured unit/anchor: %s' % (identity,)
            assert (source / proof['unit']).is_file(), 'Proof unit is gone: ' + proof['unit']
            assert proof.get('functions') or proof.get('diagnostics'), 'Proof has no changed function or diagnostic: %s' % (identity,)
            for code in proof.get('diagnostics', []):
                assert re.fullmatch(r'C[0-9]{4}', code), 'Not a compiler diagnostic: ' + code
            for function in proof.get('functions', []):
                assert re.fullmatch(r'[A-Za-z_]\w*', function), 'Not a function name: ' + function
    return seen


def main():
    rows = json.loads((DECOMP / 'docs' / 'kept-invented.json').read_text(encoding='ascii'))
    validate(rows)
    guide = (DECOMP / 'docs' / 'INTERVENTIONS.md').read_text(encoding='utf-8')
    assert '](kept-invented.json)' in guide, 'The guide must link to the kept-line registry'
    # Guard against a proof-free row even when it still names real source.
    if rows:
        invalid = dict(rows[0], proof=[])
        try:
            validate([invalid])
        except AssertionError:
            pass
        else:
            raise AssertionError('A kept line without proof was accepted')
        invalid = dict(rows[0], line=rows[0]['line'] + ' NOT_IN_SOURCE')
        try:
            validate([invalid])
        except AssertionError:
            pass
        else:
            raise AssertionError('A kept line absent from source was accepted')
    print('PASS: %d kept invented lines are still in src and carry measured proof; documentation agrees' % len(rows))
    print('PASS: missing-source and proof-free negative controls are rejected')


if __name__ == '__main__':
    main()
