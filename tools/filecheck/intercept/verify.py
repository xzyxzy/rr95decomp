"""Verify the geometry helper reconstructed from unchanged anniversary source.

The normal executable is never modified. Defined arithmetic inputs are paired;
zero-slope compiler differences are explicitly reported, not claimed equivalent.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent
FILECHECK = HERE.parent
DECOMP = FILECHECK.parents[1]
sys.path[:0] = [str(FILECHECK), str(DECOMP / 'tools/regmodel')]
from pecoff import COMDAT, Image, Obj
from filecheck import link_line
from overlaid import unit_source
from reloc_audit import prepare_tracer, trace_link, run
from toolchain import environment, msvc400, retail

REFERENCE_HASH = '9e40e25737149ab095061b7154797a35495faea97644fafc5a1e616f1400c968'
RETAIL_HASH = '73d7f9744b5b1a9482b3909950cdf3fe34119fe13d023b031e9c6739a60f18a2'
C2_HASH = '820ed4e4930db97bcba646afb88fdb7d1f329631ca8e5b84096c0d6daa82e9a9'
SOURCE = DECOMP / 'src/RENDERLIST.C'
OBJECT = SOURCE.stem
FIXTURE = HERE / 'INTERCEPTFIXTURE.C'
MARKER = '// The x-intercept helper retained'
SYMBOL = '@FUN_00422c70@16'
FLAGS = ['-nologo', '-c', '-W3', '-O2', '-G5', '-MT', '-Zi', '-Gy', '-DWIN32', '-D_WINDOWS']
SECONDARY_BYTES = bytes.fromhex(
    '558bec568b75083bf175078bc15e5dc208008b450c2bf12bc2660f6eca99f7fef30fe6c95e'
    '660f6ec0f30fe6c0660f6ed1f20f5ec8f30fe6d2f20f5cd1f20f2cc25dc20800')


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def items(path):
    obj = Obj(path)
    result, plain = {}, []
    for index, section in enumerate(obj.sections, 1):
        if section.name.startswith('.debug'):
            continue
        row = (section.name, section.flags, section.size, section.raw,
               tuple((o, obj.by_index[i].name, k) for o, i, k in section.relocations()))
        names = [s.name for s in obj.symbols if s.section == index and not s.name.startswith('.')]
        if section.flags & COMDAT and names:
            result[names[0]] = row
        else:
            plain.append(row)
    return result, plain


def compile_one(source, obj, out, env):
    run([msvc400() / 'bin/cl.exe', *FLAGS, '-I' + str(DECOMP / 'src'),
         '-Fo' + str(obj), '-Fd' + str(out / 'probe.pdb'), source], out, env, obj.with_suffix('.log'))


def paired(obj, driver, fixture, out, label, reference, env, reject=False):
    exe = out / (label + '.exe')
    run([msvc400() / 'bin/link.exe', '-nologo', '-subsystem:console', '-out:' + str(exe),
         driver, fixture, obj, 'kernel32.lib', 'libcmt.lib'], out, env, out / (label + '-link.log'))
    result = subprocess.run([str(exe), str(reference)], cwd=out, env=env, capture_output=True,
                            text=True, errors='replace', timeout=120)
    text = result.stdout + result.stderr
    (out / (label + '-paired.log')).write_text(text, encoding='utf-8')
    if 'control-word=9001f' not in text:
        raise ValueError('Unexpected floating-point control word: ' + text)
    if reject:
        if result.returncode != 1 or 'defined-cases=295660 defined-mismatches=219108' not in text:
            raise ValueError('The floating-slope negative control did not fail as expected: ' + text)
    elif result.returncode or 'defined-cases=295660 defined-mismatches=0' not in text or \
            'cases=380627 mismatches=84967 zero-slope=84967 zero-mismatches=84967' not in text:
        raise ValueError('The paired arithmetic or disclosed zero-slope behavior changed: ' + text)
    return text.strip()


def link_proof(fresh, base, out, env):
    folder = out / 'link-proof'
    folder.mkdir(exist_ok=True)
    env = dict(env, PATH=str(DECOMP / 'build/linkbin') + os.pathsep + env['PATH'])
    tracer = prepare_tracer(folder, env)
    line = link_line()
    if sum(PureWindowsPath(p).stem.lower() == OBJECT.lower() for p in line.objects) != 1:
        raise ValueError('Expected %s exactly once in the normal link' % OBJECT)
    results = {}
    for label, obj in [('without-intercept', base), ('with-intercept', fresh)]:
        inputs = [str(obj) if PureWindowsPath(p).stem.lower() == OBJECT.lower() else p for p in line.objects]
        control = folder / (label + '-ordinary.exe')
        run([DECOMP / 'build/clock/clock.exe', DECOMP / 'build/linkbin/link.exe', *line.flags,
             '-OUT:' + str(control), *line.libs], DECOMP, dict(env, LINK=subprocess.list2cmdline(inputs)),
            folder / (label + '-ordinary.log'))
        exe, info, modules = trace_link(folder, label, inputs, line.flags, line.libs, tracer, env)
        if exe.read_bytes() != control.read_bytes():
            raise ValueError('Tracing changed the ' + label + ' link')
        results[label] = {'path': str(exe), 'info': info, 'modules': modules, 'sha256': digest(exe)}
    before, after = (Path(results[n]['path']).read_bytes() for n in ('without-intercept', 'with-intercept'))
    offsets = {i for i, (a, b) in enumerate(zip(before, after)) if a != b}
    if len(before) != len(after) or not offsets or not offsets <= set(range(0x248, 0x24c)):
        raise ValueError('The helper changed more than the relocation reservation')
    if after != (DECOMP / 'build/ROADRASH.EXE').read_bytes() or hashlib.sha256(after).hexdigest() != RETAIL_HASH:
        raise ValueError('The fresh helper does not reproduce the byte-identical normal build')
    count = lambda label: {(PureWindowsPath(r['object']).name.lower(), r['library']): r['counted']
                           for r in results[label]['modules']}
    old, new = count('without-intercept'), count('with-intercept')
    delta = {key: new.get(key, 0) - old.get(key, 0) for key in old.keys() | new.keys()
             if new.get(key, 0) != old.get(key, 0)}
    if delta != {(OBJECT.lower() + '.obj', ''): 1}:
        raise ValueError('The helper changes contributions beyond its one DIR32: ' + repr(delta))
    maps = [(folder / (label + '.map')).read_text(encoding='latin1')
            for label in ('without-intercept', 'with-intercept')]
    publics = lambda text: {name: address for address, name in
                            re.findall(r'^ (\d{4}:[0-9a-f]{8})\s+(\S+)', text, re.M)}
    if publics(maps[0]) != publics(maps[1]) or any(SYMBOL in text for text in maps):
        raise ValueError('The helper survived the link or changed a public symbol')
    return {'additional_contributions': 1, 'normal_reproduced': True, 'retail_identical': True, 'runs': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/intercept-check')
    parser.add_argument('--link-proof', action='store_true')
    args = parser.parse_args()
    args.reference = args.reference.resolve()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    retail_path = retail()
    if digest(args.reference) != REFERENCE_HASH or digest(retail_path) != RETAIL_HASH or \
            digest(msvc400() / 'bin/c2.exe') != C2_HASH:
        raise ValueError('Reference or compiler identity mismatch')
    normal = DECOMP / 'build' / (OBJECT + '.obj')
    protected_paths = [SOURCE, normal, FIXTURE, HERE / 'INTERCEPTPROBE.C', args.reference, retail_path,
                       DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                       DECOMP / 'build/debug/ROADRASH.pdb', msvc400() / 'bin/c2.exe']
    if out == (DECOMP / 'build').resolve() or any(p.resolve().parent == out for p in protected_paths):
        raise ValueError('Output directory overlaps protected inputs')
    protected = {p: digest(p) for p in protected_paths}
    image = Image(args.reference)
    start = image.offset(0x00422c70 - image.base)
    if image.data[start:start + 69] != SECONDARY_BYTES:
        raise ValueError('The secondary helper bytes changed')
    env = environment()
    unit = unit_source(SOURCE, out)
    fresh, control = out / (OBJECT + '.obj'), out / 'control.obj'
    compile_one(unit, fresh, out, env)
    compile_one(unit, control, out, env)
    if items(fresh) != items(control) or items(fresh) != items(normal):
        raise ValueError('Ordinary compiles do not reproduce the normal object')
    full, plain = items(fresh)
    row = full[SYMBOL]
    if row[2] != 96 or [(n, k) for _, n, k in row[4]] != \
            [('__adjust_fdiv', 6), ('__adj_fdiv_r', 20), ('__ftol', 20)]:
        raise ValueError('The helper no longer has its documented one-contribution footprint')
    text = unit.read_text()
    if text.count(MARKER) != 1:
        raise ValueError('Helper section marker changed')
    source = out / 'base' / SOURCE.name
    source.parent.mkdir(exist_ok=True)
    source.write_text(text[:text.index(MARKER)])
    base = source.with_suffix('.obj')
    compile_one(source, base, out, env)
    if items(base) != ({n: v for n, v in full.items() if n != SYMBOL}, plain):
        raise ValueError('The helper changes existing code or data')
    driver = out / 'INTERCEPTPROBE.obj'
    compile_one(HERE / 'INTERCEPTPROBE.C', driver, out, env)
    fixture = out / 'INTERCEPTFIXTURE.obj'
    compile_one(FIXTURE, fixture, out, env)
    summary = paired(fresh, driver, fixture, out, 'normal', args.reference, env)
    old = '((nY2 - nY1) / (nX2 - nX1))'
    if text.count(old) != 1:
        raise ValueError('Negative-control anchor changed')
    source = out / 'wrong-slope.C'
    source.write_text(text.replace(old, '((double)(nY2 - nY1) / (nX2 - nX1))'))
    negative = out / 'wrong-slope.obj'
    compile_one(source, negative, out, env)
    negative_items, negative_plain = items(negative)
    if negative_plain != plain or {n: v for n, v in negative_items.items() if n != SYMBOL} != \
            {n: v for n, v in full.items() if n != SYMBOL}:
        raise ValueError('The negative control changes another function or data section')
    paired(negative, driver, fixture, out, 'wrong-slope', args.reference, env, reject=True)
    result = {'defined_paired_cases': 295660, 'zero_slope_compiler_differences': 84967,
              'rejected_controls': ['floating-slope'], 'dir32': 1, 'ordinary_compiles_match_normal_object': True,
               'paired_report': summary, 'reference_sha256': REFERENCE_HASH, 'module': OBJECT,
               'negative_control_preserves_other_sections': True}
    print('PASS: 295660 defined-domain cases; 84967 zero-slope compiler differences explicitly retained')
    if args.link_proof:
        result['link_proof'] = link_proof(fresh, base, out, env)
        print('PASS: isolated links reproduce the exact normal image; one additional contribution')
    if any(digest(p) != value for p, value in protected.items()):
        raise ValueError('A protected input or normal output changed')
    result['normal_outputs_unchanged'] = True
    (out / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
    print('PASS. Normal outputs unchanged. Report:', out / 'result.json')


if __name__ == '__main__':
    main()
