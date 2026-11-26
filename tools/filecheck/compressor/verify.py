"""Verify the reconstructed compressor procedures against the pinned secondary binary.

The reference is mapped only inside the native test process. Its entry point is
never run and no file is opened for writing. File position, writes, allocation,
messages and exit are deterministic test boundaries. Normal build inputs/outputs
and both reference files remain untouched.
"""
import argparse
import collections
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import struct
import subprocess
import sys

HERE = Path(__file__).resolve().parent
FILECHECK = HERE.parent
DECOMP = FILECHECK.parents[1]
sys.path[:0] = [str(FILECHECK), str(DECOMP / 'tools/regmodel')]
from filecheck import link_line
from overlaid import unit_source
from pecoff import COMDAT, Image, Obj, differences
from reloc_audit import prepare_tracer, trace_link, relocation_info, run
from toolchain import environment, msvc400, retail

REFERENCE_HASH = '9e40e25737149ab095061b7154797a35495faea97644fafc5a1e616f1400c968'
RETAIL_HASH = '73d7f9744b5b1a9482b3909950cdf3fe34119fe13d023b031e9c6739a60f18a2'
C2_HASH = '820ed4e4930db97bcba646afb88fdb7d1f329631ca8e5b84096c0d6daa82e9a9'
FLAGS = ['-nologo', '-c', '-W3', '-O2', '-G5', '-MT', '-Zi', '-Gy', '-DWIN32', '-D_WINDOWS']
SOURCE = DECOMP / 'src/DECOMPRESS.C'
MARKER = "// The archive builder's half of the same record."
# The probe's copy points the CRT boundaries at shared test substitutes.
RENAMES = {'ftell': 'ProbeFtell', 'fwrite': 'ProbeFwrite', 'malloc': 'ProbeMalloc',
           'free': 'ProbeFree', 'puts': 'ProbePuts', 'exit': 'ProbeExit'}
LEDGER = {'@ReadCompressorInput@12': 0, '@WriteCompressorOutput@12': 1, '@CompressBuffer@12': 2,
          '@WritePackedAssetBlock@16': 1, '@WriteStoredAssetBlock@16': 0}
DECODER = ['@ReadDecompressorInput@12', '@DecompressChunk@12', '@InitializeDecompressor@8',
           '@DecompressAssetBlock@20']
LITERALS = ['??_C@_0DP@NAGB@Compressed?5data?5will?5overflow?5bu@',
            '??_C@_0CH@OLDP@Unable?5to?5allocate?5destination?5b@']
PROBE_LINK = ['HUFFMAN', 'IMPLODE', 'RACERSBSS', 'BINDUIBSS']
CONTROLS = [
    ('inclusive-overflow', '*pnSize + pContext->dwInputLeft > pContext->dwOutputSize',
     '*pnSize + pContext->dwInputLeft >= pContext->dwOutputSize'),
    ('late-count-reset', '    pContext->dwInputLeft = 0;\n    pWorkspace = malloc(CMP_BUFFER_SIZE);\n'
     '    if (!pWorkspace) {\n        return -1;\n    }\n',
     '    pWorkspace = malloc(CMP_BUFFER_SIZE);\n    if (!pWorkspace) {\n        return -1;\n    }\n'
     '    pContext->dwInputLeft = 0;\n'),
    ('zero-crc-seed', '    pContext->dwOutputOffset = 0;\n    pContext->dwCrc = 0xffffffff;\n    nResult = implode(',
     '    pContext->dwOutputOffset = 0;\n    pContext->dwCrc = 0;\n    nResult = implode('),
]


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def items(path, names=None):
    """Non-debug sections keyed by the symbol they define; relocation targets by name."""
    obj = Obj(path)
    names = names or {}
    rename = lambda n: names.get(n, n)
    result, plain = {}, []
    for index, section in enumerate(obj.sections, 1):
        if section.name.startswith('.debug'):
            continue
        row = (section.name, section.flags, section.size, section.raw,
               tuple((o, rename(obj.by_index[i].name), k) for o, i, k in section.relocations()))
        defined = [s.name for s in obj.symbols if s.section == index and not s.name.startswith('.')]
        if section.flags & COMDAT and defined:
            result[rename(defined[0])] = row
        else:
            plain.append(row)
    return result, plain


def compile_one(source, obj, out, env, defines=()):
    run([msvc400() / 'bin/cl.exe', *FLAGS, *defines, '-I' + str(DECOMP / 'src'),
         '-Fo' + str(obj), '-Fd' + str(out / 'probe.pdb'), source],
        out, env, obj.with_suffix('.log'))


def footprint(path):
    obj = Obj(path)
    rows = {}
    for index, section in enumerate(obj.sections, 1):
        if not section.size or not section.flags & 0x20000000:
            continue
        for s in obj.symbols:
            if s.section == index and s.type == 0x20:
                rows[s.name] = {'bytes': section.size, 'dir32': sum(k == 6 for _, _, k in section.relocations())}
    return rows


def probe_defines():
    return ['-D%s=%s' % pair for pair in RENAMES.items()]


def link_probe(decompress, driver, exe, out, env):
    run([msvc400() / 'bin/link.exe', '-nologo', '-subsystem:console', '-out:' + str(exe),
         driver, decompress, *(DECOMP / 'build' / (n + '.obj') for n in PROBE_LINK),
         'kernel32.lib', 'libcmt.lib'], out, env, exe.with_suffix('.link.log'))


def paired(exe, reference, log, reject=False):
    result = subprocess.run([str(exe), str(reference)], cwd=exe.parent,
                            capture_output=True, text=True, errors='replace', timeout=600)
    text = result.stdout + result.stderr
    log.write_text(text, encoding='utf-8')
    if reject:
        if not result.returncode or 'Compressor mismatch' not in text:
            raise ValueError('Negative control did not fail by a paired mismatch: ' + text)
    elif result.returncode or not re.search(r'PASS: \d+ paired', text):
        raise ValueError('Paired compressor verification failed: ' + text)
    return text.strip()


def module_counts(rows):
    counts = collections.Counter()
    for row in rows:
        counts[(PureWindowsPath(row['object']).name.lower(),
                PureWindowsPath(row['library']).name.lower() if row['library'] else '')] += row['counted']
    return counts


def link_proof(fresh, base, out, env, retail_path):
    folder = out / 'link-proof'
    folder.mkdir(exist_ok=True)
    env = dict(env, PATH=str(DECOMP / 'build/linkbin') + os.pathsep + env['PATH'])
    tracer = prepare_tracer(folder, env)
    line = link_line()
    stem = 'decompress'
    if sum(PureWindowsPath(p).stem.lower() == stem for p in line.objects) != 1:
        raise ValueError('Expected DECOMPRESS exactly once in the normal link')
    results = {}
    for label, obj in [('without-compressor', base), ('with-compressor', fresh)]:
        inputs = [str(obj) if PureWindowsPath(p).stem.lower() == stem else p for p in line.objects]
        control = folder / (label + '-ordinary.exe')
        run([DECOMP / 'build/clock/clock.exe', DECOMP / 'build/linkbin/link.exe', *line.flags,
             '-OUT:' + str(control), *line.libs], DECOMP, dict(env, LINK=subprocess.list2cmdline(inputs)),
            folder / (label + '-ordinary.log'))
        exe, info, modules = trace_link(folder, label, inputs, line.flags, line.libs, tracer, env)
        if exe.read_bytes() != control.read_bytes():
            raise ValueError('Tracing changed the ' + label + ' link')
        results[label] = {'path': str(exe), 'sha256': digest(exe), 'info': info, 'modules': modules}
    before, after = Image(results['without-compressor']['path']), Image(results['with-compressor']['path'])
    if after.data != (DECOMP / 'build/ROADRASH.EXE').read_bytes():
        raise ValueError('The independently compiled DECOMPRESS input does not reproduce the normal EXE')
    if len(before.data) != len(after.data) or before.directories != after.directories or before.fixups() != after.fixups():
        raise ValueError('The compressor changes file size, directories or live fixups')
    if before.imports() != after.imports():
        raise ValueError('The compressor changes the import table')
    for name in before.sections:
        if before.raw(name) != after.raw(name):
            raise ValueError('Changed live section: ' + name)
        if name != '.reloc' and before.sections[name] != after.sections[name]:
            raise ValueError('Changed live section layout: ' + name)
    pe = struct.unpack_from('<I', before.data, 0x3c)[0]
    opt = struct.unpack_from('<H', before.data, pe + 20)[0]
    field = pe + 24 + opt + 40 * list(before.sections).index('.reloc') + 8
    offsets = {i for i, (a, b) in enumerate(zip(before.data, after.data)) if a != b}
    if not offsets <= set(range(field, field + 4)):
        raise ValueError('The compressor changes bytes outside the reservation-size field')
    mapped = folder / 'with-compressor.map'
    live = set(re.findall(r'^ \d{4}:[0-9a-f]{8}\s+(\S+)', mapped.read_text(encoding='latin1'), re.M))
    survivors = sorted(live & ({'_ftell'} | set(LEDGER) | set(LITERALS)))
    if survivors:
        raise ValueError('Compressor code or its runtime survived the link: ' + ', '.join(survivors))
    old = module_counts(results['without-compressor']['modules'])
    new = module_counts(results['with-compressor']['modules'])
    changed = {'%s(%s)' % (o, l) if l else o: new[(o, l)] - old[(o, l)]
               for o, l in set(old) | set(new) if new[(o, l)] != old[(o, l)]}
    expected = {'decompress.obj': sum(LEDGER.values()), 'ftell.obj(libcmt.lib)': 2}
    if changed != expected:
        raise ValueError('Contribution changes are not the compressor ledger plus ftell.obj: ' + repr(changed))
    old_info, new_info = results['without-compressor']['info'], results['with-compressor']['info']
    reference_info, _ = relocation_info(Image(retail_path))
    return {'additional_contributions': new_info['inferred_input_count'] - old_info['inferred_input_count'],
            'by_module': changed,
            'remaining_slots': reference_info['inferred_input_count'] - new_info['inferred_input_count'],
            'reserved_before': old_info['reserved_bytes'], 'reserved_after': new_info['reserved_bytes'],
            'differences': {name: len(values) for name, values in differences(before, after).items()},
            'normal_reproduced': True, 'runs': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/compressor-check')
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
    normal = DECOMP / 'build/DECOMPRESS.obj'
    protected_paths = [DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                       DECOMP / 'build/debug/ROADRASH.pdb',
                       args.reference, retail_path, SOURCE, DECOMP / 'src/DECODECTX.H', normal,
                       msvc400() / 'bin/c2.exe', *(DECOMP / 'build' / (n + '.obj') for n in PROBE_LINK)]
    protected = {p: digest(p) for p in protected_paths}
    if out == (DECOMP / 'build').resolve() or any(p.resolve().parent == out for p in protected_paths):
        raise ValueError('Output directory overlaps protected inputs')
    env = environment()
    unit = unit_source(SOURCE, out)

    fresh, control = out / 'DECOMPRESS.obj', out / 'DECOMPRESS-control.obj'
    compile_one(unit, fresh, out, env)
    compile_one(unit, control, out, env)
    if items(fresh) != items(control) or items(fresh) != items(normal):
        raise ValueError('Ordinary compiles do not reproduce the normal DECOMPRESS object')
    rows = footprint(fresh)
    if {n: rows[n]['dir32'] for n in LEDGER if n in rows} != LEDGER or any(n not in rows for n in DECODER):
        raise ValueError('The documented five-procedure, four-contribution footprint changed: ' + repr(rows))

    text = unit.read_bytes().decode('ascii').replace('\r\n', '\n')
    if text.count(MARKER) != 1:
        raise ValueError('Compressor section marker changed')
    base_source = out / 'base' / 'DECOMPRESS.C'
    base_source.parent.mkdir(exist_ok=True)
    base_source.write_text(text[:text.index(MARKER)].rstrip('\n') + '\n')
    base = base_source.parent / 'DECOMPRESS.obj'
    compile_one(base_source, base, out, env)
    full_items, full_plain = items(fresh)
    base_items, base_plain = items(base)
    removed = set(LEDGER) | set(LITERALS)
    if base_plain != full_plain or base_items != {k: v for k, v in full_items.items() if k not in removed} \
            or not removed <= set(full_items):
        raise ValueError('The decoder procedures or literals depend on the compressor section')

    probe_obj = out / 'DECOMPRESS-probe.obj'
    compile_one(unit, probe_obj, out, env, probe_defines())
    back = {'_' + new: '_' + old for old, new in RENAMES.items()}
    if items(probe_obj, back) != items(fresh):
        raise ValueError('The probe object differs from the normal one beyond its CRT boundary names')
    driver = out / 'COMPRESSPROBE.obj'
    compile_one(HERE / 'COMPRESSPROBE.C', driver, out, env)
    exe = out / 'COMPRESSPROBE.exe'
    link_probe(probe_obj, driver, exe, out, env)
    summary = paired(exe, args.reference, out / 'paired.log')
    print(summary)
    rejected = []
    for label, old, new in CONTROLS:
        if text.count(old) != 1:
            raise ValueError('Negative-control anchor changed: ' + label)
        source = out / 'controls' / label / 'DECOMPRESS.C'
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(text.replace(old, new))
        obj, control_exe = out / (label + '.obj'), out / (label + '.exe')
        compile_one(source, obj, out, env, probe_defines())
        link_probe(obj, driver, control_exe, out, env)
        paired(control_exe, args.reference, out / (label + '.paired.log'), reject=True)
        rejected.append(label)
    result = {'paired': summary, 'rejected_controls': rejected,
              'footprint': {n: rows[n] for n in LEDGER}, 'reference_sha256': REFERENCE_HASH,
              'compiler_sha256': C2_HASH, 'ordinary_compiles_match_normal_object': True,
              'decoder_independent_of_compressor_section': True}
    print('Both ordinary compiles match the normal object; negative controls rejected:', rejected)
    if args.link_proof:
        result['link_proof'] = link_proof(fresh, base, out, env, retail_path)
        print('Isolated link:', {k: v for k, v in result['link_proof'].items() if k != 'runs'})
    if any(digest(p) != value for p, value in protected.items()):
        raise ValueError('A protected input or normal output changed')
    result['normal_outputs_unchanged'] = True
    (out / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
    print('PASS. Normal outputs unchanged. Report:', out / 'result.json')


if __name__ == '__main__':
    main()
