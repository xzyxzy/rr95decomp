"""List every intervention record, its cost and the count it supplies, and the totals.

A record's cost is the number of declarations it inserts: a filler's prototypes, or the declaration
statements in a declarations record's text. The total cost is the number of declarations the build adds
to src. A record's count is what the compiler counts for them, which can be more: a repeated prototype
counts its named parameters.

report.py            the table and the totals, from interventions/*.json
report.py --measure  also measures each record's count in the real compiler (regmodel, one unit at a time)
                     and fails if a measured count differs from the recorded one

A record's functions are the ones that compile differently without it alone, the unit's other records kept
(test_interventions.py checks them). Its count is measured as the change in the local and parameter symbol
numbers of the first function it names, between the unit compiled with the records before it and with it as
well (overlay -k). Not every
such symbol moves with the count (ResetAllNetworkClients keeps one at its number), so the count is the largest
change.

A record without which the unit does not compile cannot be measured by leaving it out. Its count is measured as
what a second copy of its one declaration counts, placed right after it, which is everything the declaration
counts but its own name, plus one for that name: the unit does not compile without it, so nothing ahead declares
it. Where leaving a record out for a measurement would also leave out a later record the unit cannot compile
without, that later record stays in.
Run build.bat first: --measure uses build/overlay/overlay.exe. See docs/INTERVENTIONS.md.
"""
import argparse
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

DECOMP = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(DECOMP / 'tools' / 'regmodel'))


def declared(record):
    """The cost a record must carry, as the overlay tool computes it."""
    if record['kind'] == 'preprocessor':
        return len(record['text'])
    if record['kind'] == 'filler':
        return record['prototypes']
    return sum(line.count(';') for line in record['text'])


def records():
    out = []
    for path in sorted((DECOMP / 'interventions').glob('*.json')):
        data = json.loads(path.read_text(encoding='ascii'))
        for index, item in enumerate(data['interventions'], 1):
            out.append(dict(item, unit=data['unit'], index=index, path=path))
    return out


def symbol_numbers(cfile, function, applied, outdir, args=None):
    import capture
    import model
    capture.OVERLAY_ARGS = list(args) if args is not None else ['-k', str(applied)]
    path = capture.capture(str(cfile), [function], str(outdir), quiet=True, quick=True, light=True)
    fn = model.load(path, function)[1]
    numbers = [e['num'] for e in fn.get('symtab') or [] if e.get('kind') in (1, 2, 3) and 'num' in e]
    if not numbers:
        raise SystemExit('%s has no locals or parameters to measure a count by' % function)
    return sorted(numbers)


class Tree:
    """A copy of the unit's tree for measuring with a record list of its own: the Makefile, src, the overlay
    tool and the unit's record file, written per measurement."""

    def __init__(self, unit):
        self.root = Path(tempfile.mkdtemp(dir=DECOMP / 'build', prefix='measure-'))
        shutil.copyfile(DECOMP / 'Makefile', self.root / 'Makefile')
        shutil.copytree(DECOMP / 'src', self.root / 'src')
        (self.root / 'build' / 'overlay').mkdir(parents=True)
        shutil.copyfile(DECOMP / 'build' / 'overlay' / 'overlay.exe', self.root / 'build' / 'overlay' / 'overlay.exe')
        (self.root / 'interventions').mkdir()
        self.unit = unit
        self.makefile = (self.root / 'Makefile').read_text()

    def write(self, items):
        import re
        text = self.makefile
        if not items:
            text = re.sub(r'^\t\$\(OVERLAY\) \$\(OVERLAY_FLAGS\) src\\' + re.escape(self.unit) + r'\s*\n', '', text, flags=re.M)
            text = text.replace('$(OUTDIR)\\overlay\\src\\' + self.unit, 'src\\' + self.unit)
        (self.root / 'Makefile').write_text(text)
        (self.root / 'interventions' / (Path(self.unit).stem + '.json')).write_text(
            json.dumps({'format': 1, 'unit': self.unit, 'interventions': items}), encoding='ascii')
        return self.root / 'src' / self.unit

    def compiles(self, items):
        import capture
        from toolchain import environment, msvc400
        cfile = self.write(items)
        capture.OVERLAY_ARGS = []
        cwd, args, src = capture.compile_args(str(cfile))
        work = self.root / 'work'
        shutil.rmtree(work, ignore_errors=True)
        work.mkdir()
        r = subprocess.run([str(msvc400() / 'bin' / 'cl.exe'), *args, '-Fo' + str(work) + chr(92),
                            '-Fd' + str(work / 'T.pdb'), src], cwd=cwd, env=dict(environment(), TMP=str(work), TEMP=str(work)),
                           capture_output=True, text=True)
        return r.returncode == 0

    def close(self):
        shutil.rmtree(self.root, ignore_errors=True)


def unit_rows(unit):
    return [r for r in records() if r['unit'] == unit]


def needed_to_compile(unit, tree):
    """The indexes of the unit's records without which, the others kept, the unit does not compile."""
    items = [{k: v for k, v in r.items() if k not in ('unit', 'index', 'path')} for r in unit_rows(unit)]
    return items, {j for j in range(1, len(items) + 1) if not tree.compiles(items[:j - 1] + items[j:])}


def measure_kept(r, out, cache):
    """A record's count when leaving records out to measure it would stop the unit compiling."""
    unit = r['unit']
    if unit not in cache:
        tree = Tree(unit)
        cache[unit] = (tree,) + needed_to_compile(unit, tree)
    tree, items, needed = cache[unit]
    idx, function = r['index'], r.get('measure_function') or r['functions'][0]
    later = [items[j - 1] for j in sorted(needed) if j > idx]
    if idx in needed:
        base = items[:idx] + later
        twice = items[:idx] + [dict(items[idx - 1], id=items[idx - 1]['id'] + '-copy')] + later
        before = symbol_numbers(tree.write(base), function, None, out, [])
        after = symbol_numbers(tree.write(twice), function, None, out, [])
        extra = 0 if r['kind'] == 'preprocessor' else 1
    else:
        before = symbol_numbers(tree.write(items[:idx - 1] + later), function, None, out, [])
        after = symbol_numbers(tree.write(items[:idx] + later), function, None, out, [])
        extra = 0
    if len(before) != len(after):
        raise SystemExit('%s: the records change how many locals %s has' % (r['id'], function))
    return max(a - b for a, b in zip(after, before)) + extra



def measure_effect(record):
    """A zero-count declaration proves its actual individual effect, not an invented numerical count."""
    sys.path.insert(0, str(DECOMP / 'tests'))
    import test_interventions as tests
    tree = Tree(record['unit'])
    try:
        items = [{k: v for k, v in row.items() if k not in ('unit', 'index', 'path')}
                 for row in unit_rows(record['unit'])]
        env = tests.environment()
        work = tree.root / 'effect'
        work.mkdir()
        tree.write(items)
        tests.overlay(tree.root, 'src' + chr(92) + record['unit'])
        source = str(tree.root / 'build' / 'overlay' / 'src' / record['unit'])
        full = tests.compile_unit(env, tree.root, source, str(tree.root / 'src'), work, 'full',
                                  tests.unit_flags(record['unit']))
        baseline = (work / 'full.log').read_text()
        built = tests.objects(full)
        tests.overlay(tree.root, '-x', str(record['index']), 'src' + chr(92) + record['unit'])
        other = tests.compile_unit(env, tree.root, source, str(tree.root / 'src'), work, 'omit',
                                   tests.unit_flags(record['unit']), allow_fail=True)
        effect = (tests.unbuilt(record['unit'], built, other, baseline) if isinstance(other, tests.Failed)
                  else tests.changed(record['unit'], built, tests.objects(other), 'omitting the symbol-order record'))
        if not effect or set(effect) != set(record['functions']):
            raise SystemExit(record['id'] + ': zero-count declaration has no proof of its exact effect')
        return 'effect'
    finally:
        tree.close()


def measure(rows):
    bad = 0
    out = DECOMP / 'build' / 'regmodel' / 'interventions'
    out.mkdir(parents=True, exist_ok=True)
    cache = {}
    try:
        for r in rows:
            if r['kind'] == 'symbol-order':
                r['measured'] = measure_effect(r)
                continue
            cfile = DECOMP / 'src' / r['unit']
            function = r.get('measure_function') or r['functions'][0]
            try:
                before = symbol_numbers(cfile, function, r['index'] - 1, out)
                after = symbol_numbers(cfile, function, r['index'], out)
            except SystemExit as e:
                if 'traced compile failed' not in str(e):
                    raise
                r['measured'] = measure_kept(r, out, cache)
                bad += r['measured'] != r['count']
                continue
            if len(before) != len(after):
                raise SystemExit('%s: the records change how many locals %s has' % (r['id'], function))
            r['measured'] = max(a - b for a, b in zip(after, before))
            bad += r['measured'] != r['count']
    finally:
        for tree, _, _ in cache.values():
            tree.close()
        # Leave build/overlay as the build writes it, with every record applied.
        for unit in sorted({r['unit'] for r in rows}):
            subprocess.run([str(DECOMP / 'build' / 'overlay' / 'overlay.exe'), 'src' + chr(92) + unit], cwd=DECOMP, check=True)
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--measure', action='store_true', help='measure each record\'s count with regmodel')
    a = ap.parse_args()
    rows = records()
    bad = measure(rows) if a.measure else 0
    print('%-13s %-14s %-12s %4s %5s %8s  %s' % ('unit', 'id', 'kind', 'cost', 'count', 'measured', 'functions'))
    for r in rows:
        print('%-13s %-14s %-12s %4d %5s %8s  %s' % (r['unit'], r['id'], r['kind'], r['cost'], 'n/a' if r['kind'] == 'symbol-order' else r['count'],
              r.get('measured', '-'), ', '.join(r['functions']) or ('file scope: ' + r['scope_diagnostic'] + ' at ' + r['scope_line'])))
    units = sorted({r['unit'] for r in rows})
    total = sum(r['cost'] for r in rows)
    print()
    print('Total cost: %d' % total)
    print('  the build adds %d declarations or preprocessor lines that are not in src: %s, in %d records'
          % (total, ', '.join('%s %d' % (Path(u).stem, sum(r['cost'] for r in rows if r['unit'] == u)) for u in units),
             len(rows)))
    print('  %d ordinary declarations, %d symbol-order declarations, %d preprocessor lines, %d made-up RrStandIn_ placeholders'
          % (sum(r['cost'] for r in rows if r['kind'] == 'declarations'),
             sum(r['cost'] for r in rows if r['kind'] == 'symbol-order'),
             sum(r['cost'] for r in rows if r['kind'] == 'preprocessor'),
             sum(r['cost'] for r in rows if r['kind'] == 'filler')))
    off = [r['id'] for r in rows if r['cost'] != declared(r)]
    if off:
        print('cost is not the number of declarations inserted: ' + ', '.join(off))
        return 1
    if bad:
        print('%d records measure a different count than they record' % bad)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
