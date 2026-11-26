"""Verify the reconstructed modem family against the pinned secondary binary.

The reference is mapped only inside the native test process. Its entry point is
never run. Serial I/O and time are deterministic test boundaries. Normal build
inputs/outputs and both reference files remain untouched.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import subprocess
import sys

HERE = Path(__file__).resolve().parent
FILECHECK = HERE.parent
DECOMP = FILECHECK.parents[1]
sys.path[:0] = [str(FILECHECK), str(DECOMP / 'tools/regmodel'), str(DECOMP / 'tests')]
from forcedlink import run_pinned_link
from filecheck import link_line
from overlaid import unit_source
from pecoff import Image, Obj, differences
from reloc_audit import prepare_tracer, trace_link, relocation_info, run
from toolchain import environment, msvc400, retail

REFERENCE_HASH = '9e40e25737149ab095061b7154797a35495faea97644fafc5a1e616f1400c968'
RETAIL_HASH = '73d7f9744b5b1a9482b3909950cdf3fe34119fe13d023b031e9c6739a60f18a2'
C2_HASH = '820ed4e4930db97bcba646afb88fdb7d1f329631ca8e5b84096c0d6daa82e9a9'
FLAGS = ['-nologo', '-c', '-W3', '-O2', '-G5', '-MT', '-Zi', '-Gy', '-DWIN32', '-D_WINDOWS']
SOURCES = {'SERIALMODEM': DECOMP / 'src/SERIALMODEM.CPP',
           'MODEMTICK': DECOMP / 'src/common/MODEMTICK.C'}
FORCED_LINKS = {
    name: ((), ('?DAT_0046d580@@3PADA', '?WriteSerialData@SerialPort@@QAEFPBXF@Z', '@CheckSerialData@4'))
    for name in ('MODEMPROBE.exe', 'inclusive-response-end.exe', 'late-timeout.exe')
}


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def payload(path):
    obj = Obj(path)
    return [(s.name, s.flags, s.size, s.raw,
             [(o, obj.by_index[i].name, k) for o, i, k in s.relocations()])
            for s in obj.sections if not s.name.startswith('.debug')]


def compile_one(source, obj, out, env):
    run([msvc400() / 'bin/cl.exe', *FLAGS, '-I' + str(DECOMP / 'src'),
         '-Fo' + str(obj), '-Fd' + str(out / 'probe.pdb'), source],
        out, env, obj.with_suffix('.log'))


def footprint(path):
    obj = Obj(path)
    rows = []
    for index, section in enumerate(obj.sections, 1):
        if not section.size or not section.flags & 0x20000000:
            continue
        names = [s.name for s in obj.symbols if s.section == index and s.type == 0x20]
        rows.append({'names': names, 'bytes': section.size,
                     'dir32': sum(k == 6 for _, _, k in section.relocations())})
    return rows


def link_probe(methods, timer, driver, exe, out, env):
    result = run_pinned_link([str(msvc400() / 'bin/link.exe'), '-nologo', '-subsystem:console', '-out:' + str(exe),
                             str(driver), str(methods), str(timer), str(DECOMP / 'build/SERIAL.obj'),
                             str(DECOMP / 'build/SERIALIO.obj'),
                             'kernel32.lib', 'user32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    exe.with_suffix('.link.log').write_text((result.stdout or '') + (result.stderr or ''), encoding='utf-8')


def paired(exe, reference, log, reject=False):
    result = subprocess.run([str(exe), str(reference)], cwd=exe.parent,
                            capture_output=True, text=True, errors='replace', timeout=120)
    text = result.stdout + result.stderr
    log.write_text(text, encoding='utf-8')
    if reject:
        if not result.returncode or 'Modem mismatch' not in text:
            raise ValueError('Negative control did not fail by a paired mismatch: ' + text)
    elif result.returncode or 'PASS: 5400 paired' not in text:
        raise ValueError('Paired modem verification failed: ' + text)
    return text.strip()


def link_proof(objects, out, env, retail_path):
    folder = out / 'link-proof'
    folder.mkdir(exist_ok=True)
    env = dict(env, PATH=str(DECOMP / 'build/linkbin') + os.pathsep + env['PATH'])
    tracer = prepare_tracer(folder, env)
    line = link_line()
    stems = {stem.lower() for stem in SOURCES}
    counts = {stem: sum(PureWindowsPath(p).stem.lower() == stem for p in line.objects) for stem in stems}
    if any(n != 1 for n in counts.values()):
        raise ValueError('Expected both modem inputs exactly once in the normal link: ' + repr(counts))
    without = [p for p in line.objects if PureWindowsPath(p).stem.lower() not in stems]
    with_modem = [str(objects[PureWindowsPath(p).stem.upper()])
                  if PureWindowsPath(p).stem.lower() in stems else p for p in line.objects]
    results = {}
    for label, inputs in [('without-modem', without), ('with-modem', with_modem)]:
        control = folder / (label + '-ordinary.exe')
        run([DECOMP / 'build/clock/clock.exe', DECOMP / 'build/linkbin/link.exe', *line.flags,
             '-OUT:' + str(control), *line.libs], DECOMP, dict(env, LINK=subprocess.list2cmdline(inputs)),
            folder / (label + '-ordinary.log'))
        exe, info, modules = trace_link(folder, label, inputs, line.flags, line.libs, tracer, env)
        if exe.read_bytes() != control.read_bytes():
            raise ValueError('Tracing changed the ' + label + ' link')
        results[label] = {'path': str(exe), 'sha256': digest(exe), 'info': info, 'modules': modules}
    before, after = Image(results['without-modem']['path']), Image(results['with-modem']['path'])
    if after.data != (DECOMP / 'build/ROADRASH.EXE').read_bytes():
        raise ValueError('The independently compiled modem input does not reproduce the normal EXE')
    if len(before.data) != len(after.data) or before.directories != after.directories or before.fixups() != after.fixups():
        raise ValueError('Modem input changes file size, directories or live fixups')
    for name in before.sections:
        if before.raw(name) != after.raw(name):
            raise ValueError('Changed live section: ' + name)
        if name != '.reloc' and before.sections[name] != after.sections[name]:
            raise ValueError('Changed live section layout: ' + name)
    diff = {name: len(values) for name, values in differences(before, after).items()}
    # Every differing byte must belong to .reloc's four-byte virtual-size field.
    import struct
    pe = struct.unpack_from('<I', before.data, 0x3c)[0]
    opt = struct.unpack_from('<H', before.data, pe + 20)[0]
    field = pe + 24 + opt + 40 * list(before.sections).index('.reloc') + 8
    offsets = {i for i, (a, b) in enumerate(zip(before.data, after.data)) if a != b}
    if not offsets <= set(range(field, field + 4)):
        raise ValueError('Modem input changes bytes outside the reservation-size field')
    old, new = results['without-modem']['info'], results['with-modem']['info']
    reference_info, _ = relocation_info(Image(retail_path))
    delta = new['inferred_input_count'] - old['inferred_input_count']
    if delta != sum(row['dir32'] for row in footprint(objects['SERIALMODEM'])):
        raise ValueError('Additional contributions are not explained by the modem object')
    return {'additional_contributions': delta, 'remaining_slots': reference_info['inferred_input_count'] - new['inferred_input_count'],
            'reserved_before': old['reserved_bytes'], 'reserved_after': new['reserved_bytes'],
            'differences': diff, 'normal_reproduced': True, 'runs': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/modem-check')
    parser.add_argument('--link-proof', action='store_true')
    args = parser.parse_args()
    args.reference = args.reference.resolve()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    retail_path = retail()
    if digest(args.reference) != REFERENCE_HASH or digest(retail_path) != RETAIL_HASH:
        raise ValueError('Reference executable identity mismatch')
    if digest(msvc400() / 'bin/c2.exe') != C2_HASH:
        raise ValueError('Unexpected VC4 compiler backend')
    protected_paths = [DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                       DECOMP / 'build/debug/ROADRASH.pdb',
                       args.reference, retail_path, *SOURCES.values(), DECOMP / 'src/SERIAL.H',
                       DECOMP / 'build/SERIAL.obj', DECOMP / 'build/SERIALIO.obj', msvc400() / 'bin/c2.exe',
                       *(DECOMP / 'build' / (stem + '.obj') for stem in SOURCES)]
    protected = {p: digest(p) for p in protected_paths}
    if out == (DECOMP / 'build').resolve() or any(p.resolve().parent == out for p in protected_paths):
        raise ValueError('Output directory overlaps protected inputs')
    env = environment()
    units = {stem: unit_source(source, out) for stem, source in SOURCES.items()}
    objects = {}
    for stem, source in units.items():
        obj = out / (stem + '.obj')
        control = out / (stem + '-control.obj')
        compile_one(source, obj, out, env)
        compile_one(source, control, out, env)
        if payload(obj) != payload(control) or payload(obj) != payload(DECOMP / 'build' / obj.name):
            raise ValueError('Ordinary compiles do not reproduce the normal ' + stem + ' object')
        objects[stem] = obj
    methods = footprint(objects['SERIALMODEM'])
    if len(methods) != 12 or sum(row['dir32'] for row in methods) != 19:
        raise ValueError('The documented twelve-procedure, nineteen-contribution footprint changed')
    timer = Obj(objects['MODEMTICK'])
    matches = [s for s in timer.symbols if s.name == '_g_dwSerialModemTick']
    if len(matches) != 1 or matches[0].section != 0 or matches[0].value != 4:
        raise ValueError('The modem timer is not a four-byte common symbol')
    driver = out / 'MODEMPROBE.obj'
    compile_one(HERE / 'MODEMPROBE.CPP', driver, out, env)
    exe = out / 'MODEMPROBE.exe'
    link_probe(objects['SERIALMODEM'], objects['MODEMTICK'], driver, exe, out, env)
    print(paired(exe, args.reference, out / 'paired.log'))
    rejected = []
    for label, old, new in [('inclusive-response-end', 'nOffset < nQueueWrite - nLength', 'nOffset <= nQueueWrite - nLength'),
                            ('late-timeout', 'nPolls-- <= 0', 'nPolls-- < 0')]:
        text = units['SERIALMODEM'].read_text()
        if text.count(old) != 1:
            raise ValueError('Negative-control anchor changed: ' + label)
        source = out / (label + '.CPP')
        source.write_text(text.replace(old, new))
        obj, exe = out / (label + '.obj'), out / (label + '.exe')
        compile_one(source, obj, out, env)
        link_probe(obj, objects['MODEMTICK'], driver, exe, out, env)
        paired(exe, args.reference, out / (label + '.paired.log'), reject=True)
        rejected.append(label)
    result = {'paired_cases': 5400, 'rejected_controls': rejected, 'footprint': methods,
              'reference_sha256': REFERENCE_HASH, 'compiler_sha256': C2_HASH,
              'ordinary_compiles_match_normal_objects': True, 'timer_common_bytes': 4}
    print('Both ordinary compiles match the normal objects; negative controls rejected:', rejected)
    if args.link_proof:
        result['link_proof'] = link_proof(objects, out, env, retail_path)
        print('Isolated link:', {k: v for k, v in result['link_proof'].items() if k != 'runs'})
    if any(digest(p) != value for p, value in protected.items()):
        raise ValueError('A protected input or normal output changed')
    result['normal_outputs_unchanged'] = True
    (out / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
    print('PASS. Normal outputs unchanged. Report:', out / 'result.json')


if __name__ == '__main__':
    main()
