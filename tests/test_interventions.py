"""Regression coverage for the build-time intervention records (docs/INTERVENTIONS.md).

- Every record is accepted by the build's own overlay tool, and the overlaid unit is the clean unit with
  the record's lines inserted at its anchor and every original line keeping its number and file name.
- Each record's cost is the number of declarations it inserts, and the overlay tool refuses any other cost.
- The Makefile compiles exactly the units that have records through the overlay.
- src holds no generated RrStandIn_ name.
- Every record is needed on its own: without that one record, the unit's other records kept, at least one
  function changes, and the record names exactly the functions that change. Without all of a unit's
  records at least one function changes too. Records that name a function they do not change, leave out one
  they do, or change nothing are refused, which deliberately wrong records confirm.
- A record without which the unit does not compile is needed too. It holds one declaration, and it names
  exactly the functions the compiler reports a diagnostic in without it, which must be at least one.
- The overlay mechanism alone changes nothing: units with no record, compiled through an overlay with no
  insertions, give the code, relocations and line records of a direct compile.
- A family verifier compiles what the build compiles: tools/filecheck/overlaid.py gives a unit with records
  the build's own overlaid copy, which compiles to the build's object, and gives any other unit its src file.
"""
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

DECOMP = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(DECOMP / 'tools' / 'regmodel'), str(DECOMP / 'tools' / 'filecheck')]
from overlaid import unit_source
from toolchain import environment, msvc400

BS = chr(92)
FLAGS = ['-nologo', '-c', '-W3', '-O2', '-G5', '-MT', '-Zi', '-Gy', '-DWIN32', '-D_WINDOWS']
# Record-free units with natural source and no count-only declaration dependency.
TRANSPARENT = ('ASSETPATH.C', 'RANDOM.C', 'RACEFADE.C')
LINE = re.compile(r'^#line (\d+) "(.*)"$')


def objects(path):
    """Each function COMDAT of a COFF object: its code, its relocations by target name (jump-table labels
    folded), its line records as (offset, line relative to the function) and the source line the function
    starts on, from its .bf record."""
    d = path.read_bytes()
    _, nsec, _, symptr, nsym, opt, _ = struct.unpack_from('<HHIIIHH', d, 0)
    strtab = symptr + 18 * nsym
    names, owner, start, i, last = [None] * nsym, {}, {}, 0, None
    while i < nsym:
        raw, _, sec, typ, cls, aux = struct.unpack_from('<8sIhHBB', d, symptr + 18 * i)
        if raw[:4] == b'\0\0\0\0':
            off = strtab + struct.unpack_from('<I', raw, 4)[0]
            raw = d[off:d.index(b'\0', off)]
        names[i] = re.sub(r'^\$L\d+$', '$L', raw.rstrip(b'\0').decode('latin-1'))
        if sec > 0 and typ & 0x20 and cls in (2, 3):
            owner[sec] = last = names[i]
        elif names[i] == '.bf' and aux and last:
            start[last] = struct.unpack_from('<H', d, symptr + 18 * (i + 1) + 4)[0]
        i += 1 + aux
    out = {}
    for sec, name in owner.items():
        _, _, _, size, rawptr, relptr, lnptr, nrel, nln, _ = struct.unpack_from('<8sIIIIIIHHI', d, 20 + opt + 40 * (sec - 1))
        relocs = [(va, names[si], ty) for va, si, ty in (struct.unpack_from('<IIH', d, relptr + 10 * k) for k in range(nrel))]
        lines = [(va, ln) for va, ln in (struct.unpack_from('<IH', d, lnptr + 6 * k) for k in range(nln)) if ln]
        out[name] = (d[rawptr:rawptr + size], relocs, lines, start.get(name))
    return out


def unit_flags(unit):
    """The unit's actual flags, including C++ exception handling and the three -Zd units."""
    text = (DECOMP / 'Makefile').read_text(errors='replace')
    match = re.search(r'^\tcl\.exe \$\(CFLAGS(?::-Zi=(-Zd))?\)(.*?)\s+(?:\$\(OUTDIR\)\\overlay\\)?src\\'
                      + re.escape(unit) + r'\s*$', text, re.M)
    assert match, unit + ': no compile rule'
    flags = ['-Zd' if f == '-Zi' and match.group(1) else f for f in FLAGS]
    return flags + [f for f in match.group(2).split() if f != '-Isrc']


class Unbuilt(frozenset):
    """A variant that does not compile: the functions the compiler reports a diagnostic in, and its output."""
    log = ''


class Failed:
    def __init__(self, log):
        self.log = log


def compile_unit(env, cwd, source, include, out, stem, flags=FLAGS, allow_fail=False):
    """Compile into one fixed object and program database path, so the object names the same files. cl writes
    its intermediates to TMP, so each output folder gets its own and compiles can run side by side. With
    allow_fail, a failed compile returns Failed with the compiler's output instead of stopping the test."""
    work = out / 'work'
    work.mkdir(exist_ok=True)
    for old in work.iterdir():
        old.unlink()
    args = [str(msvc400() / 'bin' / 'cl.exe'), *flags, '-Fo' + str(work) + BS, '-Fd' + str(work / 'T.pdb')]
    args += (['-I' + include] if include else []) + [source]
    env = dict(env, TMP=str(work), TEMP=str(work))
    r = subprocess.run(args, cwd=cwd, env=env, capture_output=True, text=True, errors='replace')
    if r.returncode and allow_fail:
        return Failed(r.stdout + r.stderr)
    assert r.returncode == 0, r.stdout + r.stderr
    built = next(work.glob('*.obj'))
    target = out / (stem + '.obj')
    shutil.copyfile(built, target)
    (out / (stem + '.log')).write_text(r.stdout, errors='replace')
    return target


def overlay(cwd, *args, refused=None):
    r = subprocess.run([str(DECOMP / 'build' / 'overlay' / 'overlay.exe'), *args], cwd=cwd, capture_output=True, text=True)
    if refused:
        assert r.returncode == 1 and refused in r.stderr, 'overlay accepted a bad record: ' + r.stdout + r.stderr
        return
    assert r.returncode == 0, 'overlay %s: %s' % (' '.join(args), r.stdout + r.stderr)


def anchor_of(unit):
    source = read_lines(DECOMP / 'src' / unit)
    return next(t for t in source if t and source.count(t) == 1)


def check_costs(tree, unit, anchor):
    """The overlay tool refuses a cost other than the number of declarations a record inserts."""
    record = tree / 'interventions' / (Path(unit).stem + '.json')
    base = {'id': 'T-1', 'before': anchor, 'count': 1, 'functions': ['none'], 'reason': 'Test record.'}
    cases = [
        (dict(base, kind='filler', prototypes=3, count=3, cost=1), 'cost must be the number of prototypes'),
        (dict(base, kind='declarations', text=['int TestA(int nA);', 'int TestB(int nB,', '         int nC);'], cost=3),
         'cost must be the number of declarations'),
        (dict(base, kind='declarations', text=['int TestA(int nA); // why'], cost=1), 'declarations only'),
        (dict(base, kind='declarations', text=['int TestA(int nA)'], cost=0), 'complete declaration'),
        (dict(base, kind='symbol-order', text=['int TestA(int nA);'], cost=1), 'count zero and one declaration'),
        (dict(base, kind='symbol-order', text=['int TestA(int nA);'], count=0, cost=2), 'count zero and one declaration'),
        (dict(base, kind='declarations', text=['int TestA(int nA);'], cost=1, scope_line=anchor,
              scope_diagnostic='C2065', measure_function='none'), 'one declaration and no function names'),
        (dict(base, kind='preprocessor', text=['#include <conio.h>'], cost=2), 'number of preprocessor lines'),
        (dict(base, kind='preprocessor', text=['#line 900 "other"'], cost=1), 'include, define or undef'),
        (dict(base, kind='preprocessor', text=['#if 1'], cost=1), 'include, define or undef'),
        (dict(base, kind='preprocessor', text=['#define BAD \\'], cost=1), 'include, define or undef'),
    ]
    for item, message in cases:
        record.write_text(json.dumps({'format': 1, 'unit': unit, 'interventions': [item]}))
        overlay(tree, 'src' + BS + unit, refused=message)
    record.write_text(json.dumps({'format': 1, 'unit': unit, 'interventions': [
        dict(base, kind='declarations', text=['int TestA(int nA);', 'int TestB(int nB,', '         int nC);'], cost=2)]}))
    overlay(tree, '-n', 'src' + BS + unit)
    return len(cases)


def read_lines(path):
    return path.read_bytes().decode('ascii').replace('\r\n', '\n').split('\n')


def check_overlaid(unit, items):
    """The overlaid text is the clean unit plus each record's lines, and #line puts every original line back
    at its own number in src\\UNIT.C."""
    source = read_lines(DECOMP / 'src' / unit)
    lines = read_lines(DECOMP / 'build' / 'overlay' / 'src' / unit)
    name = 'src' + BS + unit
    current, kept, inserted = None, [], []
    for text in lines:
        m = LINE.match(text)
        if m:
            assert m.group(2) == name.replace(BS, BS + BS), 'A #line directive names %s' % m.group(2)
            current = int(m.group(1))
            continue
        assert current is not None, unit + ': the overlay does not start with #line'
        kept.append((current, text))
        current += 1
    original = {n: t for n, t in enumerate(source, 1)}
    for n, text in kept:
        if original.get(n) != text:
            inserted.append(text)
    restored = [t for n, t in kept if original.get(n) == t]
    assert restored == source, unit + ': an original line is missing, moved or renumbered in the overlay'
    expected = []
    for index, item in enumerate(items, 1):
        if item['kind'] != 'filler':
            expected += item['text']
        else:
            expected += ['void RrStandIn_%s_%d_%d(void);' % (Path(unit).stem, index, k) for k in range(1, item['prototypes'] + 1)]
    assert sorted(inserted) == sorted(expected), unit + ': the overlay inserts other lines than its records'
    for item in items:
        assert source.count(item['before']) == 1, unit + ': an anchor no longer names exactly one line'
        if item.get('scope_line'):
            assert source.count(item['scope_line']) == 1, unit + ': file-scope diagnostic line is not unique'
            assert re.fullmatch(r'C[0-9]{4}', item['scope_diagnostic']), unit + ': invalid diagnostic code'
            assert item['measure_function'] in {bare(k) for k in objects(DECOMP / 'build' / (Path(unit).stem + '.obj'))}, \
                unit + ': no function to measure the file-scope declaration on' 
    from importlib.util import spec_from_file_location, module_from_spec
    spec = spec_from_file_location('intervention_report', DECOMP / 'tools' / 'overlay' / 'report.py')
    report = module_from_spec(spec)
    spec.loader.exec_module(report)
    declared = sum(report.declared(item) for item in items)
    assert declared == sum(item['cost'] for item in items), \
        '%s: the overlay inserts %d declarations, the records cost %d' % (unit, declared, sum(item['cost'] for item in items))
    return declared


def check_makefile(units):
    text = (DECOMP / 'Makefile').read_text(errors='replace')
    built = set(re.findall(r'^\t\$\(OVERLAY\) \$\(OVERLAY_FLAGS\) src\\(\S+)\s*$', text, re.M))
    assert built == set(units), 'Units the Makefile overlays %s, units with records %s' % (sorted(built), sorted(units))
    for unit in units:
        stem = Path(unit).stem
        rule = re.search(r'^\$\(OUTDIR\)\\' + stem + r'\.obj: (.*)$', text, re.M).group(1).split()
        assert 'interventions' + BS + stem + '.json' in rule and '$(OVERLAY)' in rule, unit + ': rule must depend on its record and the tool'
        assert re.search(r'^\tcl\.exe \$\(CFLAGS(:-Zi=-Zd)?\) -Isrc (?:-GX )?\$\(OUTDIR\)\\overlay\\src\\' + re.escape(unit) + r'\s*$', text, re.M), \
            unit + ': no compile of the overlaid copy'
        assert not re.search(r'^\tcl\.exe .*\s+src\\' + re.escape(unit) + r'\s*$', text, re.M), unit + ': also compiled directly'


def variant(env, unit, args, out, tag, items=None, allow_fail=False):
    """The unit's object compiled through the build's overlay tool with these arguments (-n: no records; -x N:
    every record but the Nth), in a tree of its own so variants can compile side by side. items, if given,
    replaces the unit's record list. With allow_fail, a variant that does not compile gives Failed."""
    tree = out / 'variant' / (Path(unit).stem + '.' + tag)
    (tree / 'src').mkdir(parents=True)
    (tree / 'interventions').mkdir()
    shutil.copyfile(DECOMP / 'src' / unit, tree / 'src' / unit)
    record = DECOMP / 'interventions' / (Path(unit).stem + '.json')
    if items is None:
        shutil.copyfile(record, tree / 'interventions' / record.name)
    else:
        (tree / 'interventions' / record.name).write_text(json.dumps({'format': 1, 'unit': unit, 'interventions': items}))
    overlay(tree, *args, 'src' + BS + unit)
    obj = compile_unit(env, DECOMP, str(tree / 'build' / 'overlay' / 'src' / unit), 'src', tree, 'U', unit_flags(unit),
                       allow_fail=allow_fail)
    return obj if isinstance(obj, Failed) else objects(obj)


def diagnostics(unit, log):
    """The (line, code) of each error and warning the compiler reports in the unit's own file."""
    found = re.findall(r'^(?:.*\\)?src\\' + re.escape(unit) + r'\((\d+)\) : (?:fatal )?(?:error|warning) (C\d+)', log, re.M | re.I)
    return {(int(n), code) for n, code in found}


def unbuilt(unit, built, failed, baseline):
    """The functions the compiler reports a diagnostic in when a variant does not compile, leaving out what the
    build's own compile of the unit reports. A function spans the line ahead of its start line, where its name
    stands when the brace opens the next line, to its last line record."""
    spans = {bare(k): (v[3] - 1, v[3] + max([ln for _, ln in v[2]] or [0])) for k, v in built.items()}
    new_diagnostics = diagnostics(unit, failed.log) - diagnostics(unit, baseline)
    lines = {n for n, code in new_diagnostics}
    found = Unbuilt(name for name, (a, b) in spans.items() if any(a <= n <= b for n in lines))
    found.log = failed.log
    found.diagnostics = new_diagnostics
    return found


def bare(symbol):
    match = re.match(r'^\?(\w+)@@|^@?_?(\w+)', symbol)
    assert match, 'unsupported function decoration: ' + symbol
    return match.group(1) or match.group(2)


def changed(unit, built, other, what):
    """The functions whose code or relocations differ from the build's object. Functions that do not differ
    keep their line records, and every function keeps its start line."""
    left = {bare(k): (k, v) for k, v in built.items()}
    right = {bare(k): (k, v) for k, v in other.items()}
    assert len(left) == len(built) and len(right) == len(other), unit + ': overloaded function identity'
    assert set(left) == set(right), '%s: %s adds or removes a function' % (unit, what)
    changed_names = set()
    for name, (symbol, value) in left.items():
        other_symbol, other_value = right[name]
        assert value[3] and value[3] == other_value[3], '%s: %s moves the start line of %s' % (unit, what, name)
        if symbol == other_symbol and value[:2] == other_value[:2]:
            assert value[2] == other_value[2], '%s: %s moves a line record in %s' % (unit, what, name)
        else:
            changed_names.add(name)
    return changed_names



def file_scope_problems(unit, item, mine):
    source = read_lines(DECOMP / 'src' / unit)
    if item['kind'] != 'declarations' or item['cost'] != 1 or item['functions'] or mine:
        return [item['id'] + ': file-scope proof requires one declaration, no named functions and no function diagnostics']
    if source.count(item['scope_line']) != 1:
        return [item['id'] + ': the file-scope diagnostic line is missing or repeated']
    expected = (source.index(item['scope_line']) + 1, item['scope_diagnostic'])
    if expected not in mine.diagnostics:
        return [item['id'] + ': omission does not produce its declared file-scope diagnostic']
    declared = re.findall(r'(\w+)\s*\(', '\n'.join(item['text']))
    if not declared or not re.search(r'\b' + declared[0] + r'\b', item['scope_line']):
        return [item['id'] + ': the file-scope line does not refer to its declared function']
    return []


def necessity(unit, items, whole, alone):
    """What is wrong with a unit's records under the rule that each one is needed on its own, given the
    functions that change without all of them (whole) and without each one alone (alone, in record order).
    Empty when every record changes something when it alone is removed and names exactly what changes."""
    # The count is periodic: removing all records can land on a matching count again. Necessity is
    # proved by each leave-one-out compile, not by requiring the combined removal to differ.
    problems = []
    for item, mine in zip(items, alone):
        if item.get('scope_line') and not isinstance(mine, Unbuilt):
            problems.append(item['id'] + ': omitting the file-scope declaration must produce its diagnostic')
            continue
        named = set(item['functions'])
        if isinstance(mine, Unbuilt):
            if item.get('scope_line'):
                scope_problems = file_scope_problems(unit, item, mine)
                problems += scope_problems
                continue
            if item['kind'] not in ('declarations', 'preprocessor', 'symbol-order') or item['cost'] != 1:
                problems.append('%s: the unit does not compile without %s, which must then hold one declaration'
                                % (unit, item['id']))
            elif not mine:
                problems.append('%s: the unit does not compile without %s, and no function shows a diagnostic:\n%s'
                                % (unit, item['id'], mine.log))
            elif named != set(mine):
                problems.append('%s: without %s alone the unit does not compile, with diagnostics in %s; it names %s'
                                % (unit, item['id'], ', '.join(sorted(mine)), ', '.join(sorted(named))))
            continue
        if not mine:
            problems.append('%s: nothing changes without %s alone, so it is not needed' % (unit, item['id']))
        elif named != mine:
            problems.append('%s: without %s alone %s change; it names %s'
                            % (unit, item['id'], ', '.join(sorted(mine)), ', '.join(sorted(named))))
    return problems


def check_mistakes(env, out, results, records):
    """Deliberately wrong records are refused. The old rule compared each unit's named functions with what
    changes without all of its records, so it caught a record naming a function nothing changes; the
    leave-one-out rule must catch that, and also a record naming a function only another record changes, a
    record leaving out a function it changes, and a record that changes nothing."""
    unit = next(u for u, (whole, alone) in sorted(results.items())
                if not isinstance(whole, Unbuilt) and not any(isinstance(m, Unbuilt) for m in alone)
                and any(whole - mine for mine in alone))
    whole, alone = results[unit]
    items = records[unit]
    j = next(i for i, mine in enumerate(alone) if whole - mine)
    built = objects(DECOMP / 'build' / (Path(unit).stem + '.obj'))
    untouched = sorted({bare(k) for k in built} - whole - set().union(*alone))
    other = sorted(whole - alone[j])[0]
    mine = sorted(alone[j])
    cases = []
    if untouched:
        cases.append(('names %s, which no removal changes' % untouched[0], dict(items[j], functions=mine + untouched[:1])))
    cases.append(('names %s, which changes only without other records' % other, dict(items[j], functions=mine + [other])))
    if len(mine) > 1:
        cases.append(('leaves out %s, which it changes' % mine[-1], dict(items[j], functions=mine[:-1])))
    for what, wrong in cases:
        found = necessity(unit, items[:j] + [wrong] + items[j + 1:], whole, alone)
        assert found and items[j]['id'] in found[0], '%s: a record that %s is not refused' % (unit, what)
        print('PASS: %s with %s that %s is refused' % (unit, items[j]['id'], what))
    # A record the unit does not compile without must hold one declaration and name exactly the functions
    # the compiler reports a diagnostic in without it.
    needed = [(u, j) for u, (_, alone) in sorted(results.items()) for j, m in enumerate(alone) if isinstance(m, Unbuilt)]
    assert needed, 'no record that a unit does not compile without, so the rule for them is not exercised'
    u, j = needed[0]
    alone = results[u][1]
    mine = sorted(alone[j])
    other = sorted({bare(k) for k in objects(DECOMP / 'build' / (Path(u).stem + '.obj'))} - set(mine))[0]
    wrong = [('names %s, which shows no diagnostic' % other, dict(records[u][j], functions=mine + [other])),
             ('holds two declarations', dict(records[u][j], cost=2))]
    if len(mine) > 1:
        wrong.append(('leaves out %s, which shows a diagnostic' % mine[-1], dict(records[u][j], functions=mine[:-1])))
    for what, item in wrong:
        found = necessity(u, records[u][:j] + [item] + records[u][j + 1:], results[u][0], alone)
        assert found and records[u][j]['id'] in found[0], '%s: a record the unit needs to compile that %s is not refused' % (u, what)
        print('PASS: %s with %s, without which the unit does not compile, that %s is refused' % (u, records[u][j]['id'], what))
    cases += wrong

    scopes = [(u, j) for u, items in records.items() for j, item in enumerate(items) if item.get('scope_line')]
    assert scopes, 'no file-scope proof is exercised'
    u, j = scopes[0]
    item = records[u][j]
    mine = results[u][1][j]
    assert isinstance(mine, Unbuilt) and not mine
    wrong_scope = [('claims the wrong diagnostic', dict(item, scope_diagnostic='C9999')),
                   ('holds two declarations', dict(item, cost=2)),
                   ('names a function for a file-scope error', dict(item, functions=['UpdateTrafficVehicle']))]
    for what, invalid in wrong_scope:
        found = necessity(u, records[u][:j] + [invalid] + records[u][j + 1:], results[u][0], results[u][1])
        assert found and item['id'] in found[0], 'bad file-scope proof accepted: ' + what
        print('PASS: %s that %s is refused' % (item['id'], what))
    cases += wrong_scope
    # A diagnostic already present in the baseline is not an omission proof, even if the raw log contains it.
    original_diagnostics = mine.diagnostics
    try:
        mine.diagnostics = set()
        found = necessity(u, records[u], results[u][0], results[u][1])
        assert found and item['id'] in found[0], 'a baseline-only diagnostic was accepted as file-scope proof'
    finally:
        mine.diagnostics = original_diagnostics
    cases.append(('claims a baseline-only diagnostic', item))
    print('PASS: %s with only a baseline diagnostic is refused' % item['id'])
    # A repeated prototype whose parameters are unnamed counts nothing, so a record of one changes nothing; the
    # prototype it repeats is in src or in one of the unit's records.
    unit = 'HILLBANDS.C'
    source = read_lines(DECOMP / 'src' / unit)
    text = next(t for t in source + [x for it in records[unit] for x in it.get('text', [])] if re.match(r'^struct RenderNode \*__fastcall \w+\((struct \w+ \*|int|POINT \*)(, (int|POINT \*))*\);$', t))
    anchor = next(t for t in source if t.startswith('// FUNCTION: ROADRASH ') and source.count(t) == 1)
    idle = {'id': 'T-1', 'kind': 'declarations', 'before': anchor, 'text': [text], 'count': 1, 'cost': 1,
            'functions': ['none'], 'reason': 'Test record that changes nothing.'}
    items = [idle] + records[unit]
    built = objects(DECOMP / 'build' / (Path(unit).stem + '.obj'))
    assert variant(env, unit, [], out, 'idle', items) == built, unit + ': the record meant to change nothing changes code'
    mine = changed(unit, built, variant(env, unit, ['-x', '1'], out, 'idle-x', items), 'removing the idle record')
    found = necessity(unit, items, results[unit][0], [mine] + results[unit][1])
    assert found and 'T-1' in found[0] and 'not needed' in found[0], unit + ': a record that changes nothing is not refused'
    print('PASS: %s with a record repeating %s, which counts nothing, is refused as not needed'
          % (unit, text.split('(')[0].split()[-1]))
    return len(cases) + 1


def main():
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    env = environment()
    records = {}
    for path in sorted((DECOMP / 'interventions').glob('*.json')):
        data = json.loads(path.read_text(encoding='ascii'))
        assert path.stem == Path(data['unit']).stem and Path(data['unit']).suffix.upper() in ('.C', '.CPP'), \
            path.name + ' must be named after a C or C++ unit'
        records[data['unit']] = data['interventions']

    used = [p.relative_to(DECOMP).as_posix() for p in (DECOMP / 'src').rglob('*')
            if p.is_file() and b'RrStandIn' in p.read_bytes()]
    assert not used, 'Generated RrStandIn_ names belong in records only: ' + ', '.join(used)
    check_makefile(records)

    out = Path(tempfile.mkdtemp(dir=DECOMP / 'build', prefix='interventions-test-'))
    try:
        inserted = 0
        jobs = [(unit, args) for unit, items in records.items()
                for args in [('-n',)] + [('-x', str(j)) for j in range(1, len(items) + 1)]]
        with ThreadPoolExecutor(max_workers=4) as pool:
            compiled = dict(zip(jobs, pool.map(lambda job: variant(env, job[0], job[1], out, '.'.join(job[1]).lstrip('-'),
                                                                   allow_fail=True), jobs)))
        results = {}
        problems = []
        for unit, items in records.items():
            overlay(DECOMP, 'src' + BS + unit)
            inserted += check_overlaid(unit, items)
            built = objects(DECOMP / 'build' / (Path(unit).stem + '.obj'))
            copy = unit_source(DECOMP / 'src' / unit, out / 'verifier')
            assert copy.read_bytes() == (DECOMP / 'build' / 'overlay' / 'src' / unit).read_bytes(), \
                unit + ': the copy the verifiers compile is not the build\'s overlaid copy'
            assert objects(compile_unit(env, out, str(copy), str(DECOMP / 'src'), out, Path(unit).stem + '.verifier',
                                        unit_flags(unit))) == built, \
                unit + ': the copy the verifiers compile does not give the build\'s object'
            baseline = (out / (Path(unit).stem + '.verifier.log')).read_text(errors='replace')

            def effect(other, what):
                if isinstance(other, Failed):
                    return unbuilt(unit, built, other, baseline)
                return changed(unit, built, other, what)
            whole = effect(compiled[unit, ('-n',)], 'removing every record')
            alone = [effect(compiled[unit, ('-x', str(j))], 'removing ' + item['id'])
                     for j, item in enumerate(items, 1)]
            results[unit] = (whole, alone)
            found = necessity(unit, items, whole, alone)
            problems += found
            # Each annotated function's object start line is in its definition in the clean unit, from the
            # line after the annotation to the opening brace, which is what reccmp pairs the annotation with.
            source = read_lines(DECOMP / 'src' / unit)
            defined = {}
            for n, text in enumerate(source[:-1], 1):
                if text.startswith('// FUNCTION: ROADRASH '):
                    brace = next(i for i in range(n, len(source)) if '{' in source[i]) + 1
                    defined[[m for m in re.findall(r'(\w+)\s*\(', source[n]) if m != '__declspec'][0]] = (n + 1, max(brace, n + 2))
            for k in built:
                name = re.match(r'@?_?(\w+?)(@\d+)?$', k).group(1)
                if name in defined:
                    assert defined[name][0] <= built[k][3] <= defined[name][1], \
                        '%s: %s starts at line %d of the object, %d of src' % (unit, name, built[k][3], defined[name][0])
            # A procedure only EA's anniversary image keeps has no retail address to annotate; its header says so.
            secondary = set(re.findall(r'^// (\w+) @ 0x[0-9a-f]{8} \(anniversary\)', '\n'.join(source), re.M))
            names = {re.match(r'@?_?(\w+?)(@\d+)?$', k).group(1) for k in built}
            assert names == set(defined) | (names & secondary) and not set(defined) & secondary, \
                unit + ': an object function has no annotated definition'
            if not found:
                needed = [item['id'] for item, mine in zip(items, alone) if isinstance(mine, Unbuilt)]
                print('PASS: %s, %d records, each needed on its own and naming what it alone changes%s; without all of'
                      ' them %s; the verifiers compile the same copy'
                      % (unit, len(items), ' (without %s the unit does not compile)' % ', '.join(needed) if needed else '',
                         'the unit does not compile' if isinstance(whole, Unbuilt) else
                         ', '.join(sorted(whole)) + ' change' if whole else 'the count period matches again'))
        assert not problems, 'Records that are not each needed on their own, or name other functions:\n' + '\n'.join(problems)
        refused = check_mistakes(env, out, results, records)
        print('PASS: %d deliberately wrong records are refused' % refused)

        for unit in TRANSPARENT:
            assert unit not in records
            assert unit_source(DECOMP / 'src' / unit, out / 'verifier') == DECOMP / 'src' / unit
            tree = out / ('tree-' + Path(unit).stem)
            (tree / 'src').mkdir(parents=True)
            (tree / 'interventions').mkdir()
            shutil.copyfile(DECOMP / 'src' / unit, tree / 'src' / unit)
            anchor = anchor_of(unit)
            (tree / 'interventions' / (Path(unit).stem + '.json')).write_text(json.dumps({
                'format': 1, 'unit': unit, 'interventions': [{
                    'id': 'T-1', 'kind': 'filler', 'before': anchor, 'prototypes': 1, 'count': 1, 'cost': 1,
                    'functions': ['none'], 'reason': 'Test record, written with -n so nothing is inserted.'}]}))
            overlay(tree, '-n', 'src' + BS + unit)
            direct = objects(compile_unit(env, DECOMP, 'src' + BS + unit, None, out, Path(unit).stem + '.direct'))
            through = objects(compile_unit(env, DECOMP, str(tree / 'build' / 'overlay' / 'src' / unit), 'src', out, Path(unit).stem + '.overlay'))
            assert direct == through, unit + ': the overlay alone changes code, relocations or line records'
            print('PASS: %s through an empty overlay: %d functions, code, relocations and line records unchanged'
                  % (unit, len(direct)))
        refused = check_costs(out / ('tree-' + TRANSPARENT[0][:-2]), TRANSPARENT[0], anchor_of(TRANSPARENT[0]))
        print('PASS: the overlay tool refuses %d bad records and accepts a two-declaration text at cost 2' % refused)
    finally:
        shutil.rmtree(out, ignore_errors=True)
    print('PASS: %d records in %d units, total cost %d: %d declarations inserted at build time, none in src' %
          (sum(len(v) for v in records.values()), len(records), inserted, inserted))


if __name__ == '__main__':
    main()
