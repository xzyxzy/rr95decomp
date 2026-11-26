"""Verify the reconstructed DirectDraw error-name routine against the pinned secondary binary.

The reference is mapped only inside the native test process. Its entry point is
never run and no file is opened for writing. The formatter is the one shared
test boundary. Normal build inputs/outputs and both reference files remain
untouched.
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
from pecoff import COMDAT, Image, Obj, differences, whole_file_differences
from reloc_audit import prepare_tracer, trace_link, relocation_info, run
from toolchain import environment, msvc400, retail

REFERENCE_HASH = '9e40e25737149ab095061b7154797a35495faea97644fafc5a1e616f1400c968'
RETAIL_HASH = '73d7f9744b5b1a9482b3909950cdf3fe34119fe13d023b031e9c6739a60f18a2'
C2_HASH = '820ed4e4930db97bcba646afb88fdb7d1f329631ca8e5b84096c0d6daa82e9a9'
FLAGS = ['-nologo', '-c', '-W3', '-O2', '-G5', '-MT', '-Zi', '-Gy', '-DWIN32', '-D_WINDOWS']
SOURCE = DECOMP / 'src/DDERRNAME.C'
ROUTINE = '@GetDirectDrawErrorName@4'
# The probe's copy points the formatter at the shared test substitute.
RENAMES = {'sprintf': 'ProbeSprintf'}
LEDGER = {ROUTINE: 131}
# The routine's DIR32 fixups by target.
FIXUPS = {'literal': 92, 'buffer': 2, 'jump table': 37}
LITERAL_COUNT = 92
BUFFER = (0x00481ff8, 32)
# Paired cases, results that are a name, results formatted as unknown.
PAIRED = (855376, 95, 855281)
# The unit this routine replaces: the 32 bytes retail leaves untouched, as a bare placeholder.
PLACEHOLDER = '#include <windows.h>\n\nextern "C" {\nBYTE g_abUnused481ff8[32];\n}\n'
PLACEHOLDER_SYMBOL = '_g_abUnused481ff8'
# The link proof's absolute figures on 0854e52b, with the placeholder and with the routine. The routine's own
# difference is checked on any base; these hold only while no other family has changed the placeholder link.
TABLE = {'contributions': (12179, 12310), 'reserved_bytes': (26438, 26700), 'remaining_slots': (190, 59),
         'virtual_shortfall': (380, 118), 'raw_shortfall': (512, 0), 'live_highlow': (11704, 11704),
         'file_size': (540672, 541184), 'bytes_differing_from_retail': (516, 1)}
CONTROLS = [
    ('unmasked-code', 'hr & 0xffff', 'hr'),
    ('swapped-name', 'return "DDERR_SURFACELOST";', 'return "DDERR_SURFACEBUSY";'),
    ('missing-case', '    case DDERR_XALIGN:\n        return "DDERR_XALIGN";\n', ''),
]
# The secondary routine, for the optional comparison with a modern compiler's output: address, bytes, the buffer
# it formats into, and its relocation fields by target. Measured with Visual Studio 2022's 14.41.34120 x86
# compiler, cl 19.41.34123. The anniversary build's own compiler and options are not known.
SECONDARY = (0x00422d20, 1655)
SECONDARY_BUFFER = 0x005aaa2c
SECONDARY_FIXUPS = {'literal': 92, 'buffer': 2, 'jump table': 92}
MODERN_FLAGS = ['/nologo', '/c', '/O2', '/Gy', '/GS-']
MODERN_MEASURED = '19.41.34123'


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


def fixup_targets(path):
    """The routine's DIR32 fixups, counted by what they point at."""
    obj = Obj(path)
    index = next(s.section for s in obj.symbols if s.name == ROUTINE)
    counts = collections.Counter()
    for _, target, kind in obj.sections[index - 1].relocations():
        if kind == 6:
            symbol = obj.by_index[target]
            counts['literal' if symbol.name.startswith('??_C@') else 'jump table' if symbol.section == index else
                   'buffer' if symbol.section > 0 and obj.sections[symbol.section - 1].flags & 0x80 else symbol.name] += 1
    return dict(counts)


def uninitialized(path):
    """Sizes of the object's uninitialized-data sections."""
    return [s.size for s in Obj(path).sections if s.flags & 0x80 and s.size]


def probe_defines():
    return ['-D%s=%s' % pair for pair in RENAMES.items()]


def link_probe(routine, driver, exe, out, env):
    run([msvc400() / 'bin/link.exe', '-nologo', '-subsystem:console', '-out:' + str(exe),
         driver, routine, 'kernel32.lib', 'libcmt.lib'], out, env, exe.with_suffix('.link.log'))


def paired(exe, reference, log, reject=False):
    result = subprocess.run([str(exe), str(reference)], cwd=exe.parent,
                            capture_output=True, text=True, errors='replace', timeout=600)
    text = result.stdout + result.stderr
    log.write_text(text, encoding='utf-8')
    if reject:
        if not result.returncode or 'Error-name mismatch' not in text:
            raise ValueError('Negative control did not fail by a paired mismatch: ' + text)
        return text.strip()
    counts = re.search(r'PASS: (\d+) paired secondary/error-name cases, (\d+) named and (\d+) formatted as unknown', text)
    if result.returncode or not counts:
        raise ValueError('Paired error-name verification failed: ' + text)
    if tuple(int(n) for n in counts.groups()) != PAIRED:
        raise ValueError('The paired totals are not the documented %d / %d / %d: %s' % (*PAIRED, text))
    return text.strip()


def modern_shape(cl, reference, out, env):
    """Optional: this source under a modern MSVC against the secondary routine's bytes and relocation fields.

    VC4 preprocesses the file, so the modern compiler sees the build's own headers. Every relocation field is
    resolved on both sides; the one call's displacement is the only field left uncompared.
    """
    if not Path(cl).is_file():
        raise ValueError('The modern compiler is not a file: %s' % cl)
    folder = out / 'modern'
    folder.mkdir(exist_ok=True)
    listing = subprocess.run([str(msvc400() / 'bin/cl.exe'), '-nologo', '-E', '-DWIN32', '-D_WINDOWS',
                              '-I' + str(DECOMP / 'src'), str(unit_source(SOURCE, out))],
                             cwd=folder, env=env, capture_output=True, timeout=180)
    if listing.returncode:
        raise ValueError('VC4 could not preprocess the source: ' + listing.stderr.decode('latin1'))
    source = folder / 'DDERRNAME.c'
    source.write_bytes(listing.stdout)
    banner = subprocess.run([str(cl)], capture_output=True, text=True, errors='replace', timeout=180)
    version = (banner.stderr + banner.stdout).strip().splitlines()[0]
    measured = 'measured with cl %s, this is "%s"' % (MODERN_MEASURED, version)
    path = folder / 'DDERRNAME.obj'
    run([cl, *MODERN_FLAGS, '/Fo' + str(path), source], folder, os.environ.copy(), folder / 'DDERRNAME.log')
    obj, image = Obj(path), Image(reference)
    start, size = SECONDARY
    index = next((s.section for s in obj.symbols if s.name == ROUTINE), 0)
    text = obj.sections[index - 1] if index else None
    if not text or text.size != size:
        raise ValueError('The modern compile is not the secondary routine\'s %d bytes; %s' % (size, measured))
    at = image.offset(start - image.base)
    theirs, ours = bytearray(image.data[at:at + size]), bytearray(text.raw)
    sites = [s + image.base - start for s in sorted(image.fixups())[::4] if start <= s + image.base < start + size]
    relocations = sorted(text.relocations())
    absolute = [o for o, _, k in relocations if k == 6]
    calls = [(o, obj.by_index[i].name) for o, i, k in relocations if k == 20]
    if absolute != sites or len(absolute) + len(calls) != len(relocations) or [n for _, n in calls] != ['_sprintf']:
        raise ValueError('The modern compile\'s relocation fields are not the secondary routine\'s; ' + measured)
    literals = {y.name: bytes(s.raw) for k, s in enumerate(obj.sections, 1) if s.flags & COMDAT
                for y in obj.symbols if y.section == k and y.name.startswith('??_C@')}
    counts, order = collections.Counter(), {}
    for offset, number, kind in relocations:
        if kind != 6:
            continue
        symbol = obj.by_index[number]
        addend, target = (struct.unpack_from('<I', side, offset)[0] for side in (ours, theirs))
        if symbol.name in literals:
            kind, there = 'literal', image.offset(target - image.base)
            same = not addend and image.data[there:there + len(literals[symbol.name])] == literals[symbol.name]
            order[target] = symbol.name
        elif symbol.section == index:
            kind, same = 'jump table', target - start == symbol.value + addend
        else:
            kind = 'buffer'
            same = (symbol.section > 0 and obj.sections[symbol.section - 1].flags & 0x80 and
                    target == SECONDARY_BUFFER + symbol.value + addend)
        if not same:
            raise ValueError('The %s field at +0x%x does not have the secondary routine\'s target; %s' % (kind, offset, measured))
        counts[kind] += 1
    if dict(counts) != SECONDARY_FIXUPS:
        raise ValueError('The relocation fields are not the documented %r: %r' % (SECONDARY_FIXUPS, dict(counts)))
    for offset in absolute + [o for o, _ in calls]:
        theirs[offset:offset + 4] = ours[offset:offset + 4] = bytes(4)
    if theirs != ours:
        raise ValueError('The modern compile differs from the secondary routine in %d bytes; %s' % (
            sum(a != b for a, b in zip(theirs, ours)), measured))
    emitted = [y.name for k, s in enumerate(obj.sections, 1) if s.flags & COMDAT for y in obj.symbols
               if y.section == k and y.name in literals]
    if emitted != [order[target] for target in sorted(order)] or len(emitted) != LITERAL_COUNT:
        raise ValueError('The secondary image does not hold the literals in the order this source gives them; ' + measured)
    texts = [literals[n].split(b'\0')[0].decode('ascii') for n in emitted]
    return {'compiler': version, 'flags': MODERN_FLAGS, 'bytes': size, 'relocation_fields': dict(counts),
            'uncompared_call_displacements': len(calls), 'literals_in_secondary_order': True, 'first_literals': texts[:3]}


def module_counts(rows):
    counts = collections.Counter()
    for row in rows:
        counts[(PureWindowsPath(row['object']).name.lower(),
                PureWindowsPath(row['library']).name.lower() if row['library'] else '')] += row['counted']
    return counts


def publics(path):
    return dict((name, address) for address, name in
                re.findall(r'^ (\d{4}:[0-9a-f]{8})\s+(\S+)', Path(path).read_text(encoding='latin1'), re.M))


def link_proof(fresh, base, literals, out, env, retail_path):
    folder = out / 'link-proof'
    folder.mkdir(exist_ok=True)
    env = dict(env, PATH=str(DECOMP / 'build/linkbin') + os.pathsep + env['PATH'])
    tracer = prepare_tracer(folder, env)
    line = link_line()
    stem = 'dderrname'
    if sum(PureWindowsPath(p).stem.lower() == stem for p in line.objects) != 1:
        raise ValueError('Expected DDERRNAME exactly once in the normal link')
    results = {}
    for label, obj in [('with-placeholder', base), ('with-routine', fresh)]:
        inputs = [str(obj) if PureWindowsPath(p).stem.lower() == stem else p for p in line.objects]
        control = folder / (label + '-ordinary.exe')
        run([DECOMP / 'build/clock/clock.exe', DECOMP / 'build/linkbin/link.exe', *line.flags,
             '-OUT:' + str(control), *line.libs], DECOMP, dict(env, LINK=subprocess.list2cmdline(inputs)),
            folder / (label + '-ordinary.log'))
        exe, info, modules = trace_link(folder, label, inputs, line.flags, line.libs, tracer, env)
        if exe.read_bytes() != control.read_bytes():
            raise ValueError('Tracing changed the ' + label + ' link')
        results[label] = {'path': str(exe), 'sha256': digest(exe), 'info': info, 'modules': modules}
    before, after = Image(results['with-placeholder']['path']), Image(results['with-routine']['path'])
    if after.data != (DECOMP / 'build/ROADRASH.EXE').read_bytes():
        raise ValueError('The independently compiled DDERRNAME input does not reproduce the normal EXE')
    if before.directories != after.directories or before.fixups() != after.fixups():
        raise ValueError('The routine changes directories or live fixups')
    if before.imports() != after.imports():
        raise ValueError('The routine changes the import table')
    grown = len(after.data) - len(before.data)
    if grown not in (0, 512) or any(after.data[len(before.data):]):
        raise ValueError('The routine changes the file by more than one zero-filled reservation sector')
    for name in before.sections:
        if name != '.reloc' and (before.raw(name) != after.raw(name) or before.sections[name] != after.sections[name]):
            raise ValueError('Changed live section: ' + name)
    old_reloc, new_reloc = before.raw('.reloc'), after.raw('.reloc')
    if new_reloc[:len(old_reloc)] != old_reloc or any(new_reloc[len(old_reloc):]) or len(new_reloc) - len(old_reloc) != grown:
        raise ValueError('The relocation section changed beyond its zero-filled tail')
    pe = struct.unpack_from('<I', before.data, 0x3c)[0]
    opt = struct.unpack_from('<H', before.data, pe + 20)[0]
    field = pe + 24 + opt + 40 * list(before.sections).index('.reloc') + 8
    allowed = set(range(field, field + 4)) | set(range(field + 8, field + 12)) | set(range(pe + 24 + 8, pe + 24 + 12))
    offsets = {i for i, (x, y) in enumerate(zip(before.data, after.data)) if x != y}
    if not offsets <= allowed:
        raise ValueError('The routine changes bytes outside the reservation sizes and the initialized-data total')
    retail_image = Image(retail_path)
    against_retail = [i for i, (x, y) in enumerate(zip(after.data, retail_image.data)) if x != y]
    if len(after.data) != len(retail_image.data) or not set(against_retail) <= {field}:
        raise ValueError('The normal EXE differs from retail beyond the low byte of the reservation\'s virtual size')
    old_map, new_map = publics(folder / 'with-placeholder.map'), publics(folder / 'with-routine.map')
    survivors = sorted(set(new_map) & ({ROUTINE} | set(literals)))
    if survivors:
        raise ValueError('The routine or its literals survived the link: ' + ', '.join(survivors))
    slot = old_map.pop(PLACEHOLDER_SYMBOL, None)
    if slot is None or PLACEHOLDER_SYMBOL in new_map or old_map != new_map:
        raise ValueError('Replacing the placeholder moved or changed a public symbol')
    section_rvas = [s.rva for s in before.sections.values()]
    address = before.base + section_rvas[int(slot[:4], 16) - 1] + int(slot[5:], 16)
    if address != BUFFER[0]:
        raise ValueError('The placeholder is not at 0x%08x' % BUFFER[0])
    old = module_counts(results['with-placeholder']['modules'])
    new = module_counts(results['with-routine']['modules'])
    changed = {'%s(%s)' % (o, l) if l else o: new[(o, l)] - old[(o, l)]
               for o, l in set(old) | set(new) if new[(o, l)] != old[(o, l)]}
    expected = {'dderrname.obj': LEDGER[ROUTINE]}
    if changed != expected:
        raise ValueError('Contribution changes are not the routine alone: ' + repr(changed))
    infos = [results[label]['info'] for label in ('with-placeholder', 'with-routine')]
    reference_info, _ = relocation_info(retail_image)
    reloc = retail_image.sections['.reloc']
    counts = tuple(info['inferred_input_count'] for info in infos)
    reserved = tuple(info['reserved_bytes'] for info in infos)
    if counts[1] - counts[0] != LEDGER[ROUTINE] or reserved[1] - reserved[0] != 2 * LEDGER[ROUTINE]:
        raise ValueError('The routine does not add exactly its %d contributions to the reservation' % LEDGER[ROUTINE])
    table = {'contributions': counts, 'reserved_bytes': reserved,
             'remaining_slots': tuple(reference_info['inferred_input_count'] - n for n in counts),
             'virtual_shortfall': tuple(reloc.vsize - n for n in reserved),
             'raw_shortfall': tuple(reloc.rawsize - image.sections['.reloc'].rawsize for image in (before, after)),
             'live_highlow': tuple(info['highlow_count'] for info in infos),
             'file_size': (len(before.data), len(after.data)),
             'bytes_differing_from_retail': tuple(whole_file_differences(retail_image, image) for image in (before, after))}
    on_base = counts[0] == TABLE['contributions'][0]
    if on_base and table != TABLE:
        raise ValueError('The link proof no longer measures the documented table: ' + repr(table))
    if not on_base:
        print('Note: the placeholder link counts %d contributions, not the %d of the documented base, so the table\'s '
              'absolute figures were not checked; the routine\'s own difference was.' % (counts[0], TABLE['contributions'][0]))
    return {'additional_contributions': counts[1] - counts[0], 'by_module': changed, 'table': table,
            'table_is_the_documented_one': on_base, 'buffer_address': '0x%08x' % address, 'file_growth': grown,
            'offsets_differing_from_retail': ['0x%x' % i for i in against_retail],
            'differences': {name: len(values) for name, values in differences(before, after).items()},
            'normal_reproduced': True, 'runs': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/errornames-check')
    parser.add_argument('--link-proof', action='store_true')
    parser.add_argument('--modern-cl', type=Path, default=os.environ.get('RR95_MODERN_CL') or None,
                        help='an x86-targeting modern MSVC cl.exe for the optional shape comparison; default: RR95_MODERN_CL')
    args = parser.parse_args()
    args.reference = args.reference.resolve()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    retail_path = retail()
    if digest(args.reference) != REFERENCE_HASH or digest(retail_path) != RETAIL_HASH:
        raise ValueError('Reference executable identity mismatch')
    if digest(msvc400() / 'bin/c2.exe') != C2_HASH:
        raise ValueError('Unexpected VC4 compiler backend')
    normal = DECOMP / 'build/DDERRNAME.obj'
    protected_paths = [DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                       DECOMP / 'build/debug/ROADRASH.pdb',
                       args.reference, retail_path, SOURCE, normal, msvc400() / 'bin/c2.exe']
    protected = {p: digest(p) for p in protected_paths}
    if out == (DECOMP / 'build').resolve() or any(p.resolve().parent == out for p in protected_paths):
        raise ValueError('Output directory overlaps protected inputs')
    env = environment()
    unit = unit_source(SOURCE, out)
    retail_image = Image(retail_path)
    slot = range(BUFFER[0], BUFFER[0] + BUFFER[1])
    sites = [retail_image.base + site for site in sorted(retail_image.fixups())[::4]]
    if any(site + k in slot for site in sites for k in range(4)):
        raise ValueError('Retail has a relocation site inside the buffer slot')
    if any(struct.unpack_from('<I', retail_image.data, retail_image.offset(site - retail_image.base))[0] in slot for site in sites):
        raise ValueError('Retail refers to the buffer slot')

    fresh, control = out / 'DDERRNAME.obj', out / 'DDERRNAME-control.obj'
    compile_one(unit, fresh, out, env)
    compile_one(unit, control, out, env)
    if items(fresh) != items(control) or items(fresh) != items(normal):
        raise ValueError('Ordinary compiles do not reproduce the normal DDERRNAME object')
    rows = footprint(fresh)
    if {n: rows[n]['dir32'] for n in rows} != LEDGER or fixup_targets(fresh) != FIXUPS:
        raise ValueError('The documented one-procedure footprint changed: %r %r' % (rows, fixup_targets(fresh)))
    full_items, full_plain = items(fresh)
    literals = sorted(n for n in full_items if n.startswith('??_C@'))
    if len(literals) != LITERAL_COUNT or set(full_items) != set(literals) | {ROUTINE}:
        raise ValueError('The object holds something besides the routine and its %d literals' % LITERAL_COUNT)
    if uninitialized(fresh) != [BUFFER[1]] or [(name, size) for name, _, size, _, _ in full_plain if name != '.drectve'] != [('.bss', BUFFER[1])]:
        raise ValueError('The object does not reserve exactly the %d-byte buffer and nothing else' % BUFFER[1])

    base_source = out / 'base' / 'DDERRNAME.CPP'
    base_source.parent.mkdir(exist_ok=True)
    base_source.write_text(PLACEHOLDER)
    base = base_source.parent / 'DDERRNAME.obj'
    compile_one(base_source, base, out, env)
    if uninitialized(base) != [BUFFER[1]] or footprint(base):
        raise ValueError('The placeholder unit is not 32 bare bytes')

    text = unit.read_bytes().decode('ascii').replace('\r\n', '\n')
    probe_obj = out / 'DDERRNAME-probe.obj'
    compile_one(unit, probe_obj, out, env, probe_defines())
    back = {'_' + new: '_' + old for old, new in RENAMES.items()}
    if items(probe_obj, back) != items(fresh):
        raise ValueError('The probe object differs from the normal one beyond its formatter name')
    driver = out / 'ERRORNAMEPROBE.obj'
    compile_one(HERE / 'ERRORNAMEPROBE.C', driver, out, env)
    exe = out / 'ERRORNAMEPROBE.exe'
    link_probe(probe_obj, driver, exe, out, env)
    summary = paired(exe, args.reference, out / 'paired.log')
    print(summary)
    rejected = []
    for label, old, new in CONTROLS:
        if text.count(old) != 1:
            raise ValueError('Negative-control anchor changed: ' + label)
        source = out / 'controls' / label / 'DDERRNAME.C'
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(text.replace(old, new))
        obj, control_exe = out / (label + '.obj'), out / (label + '.exe')
        compile_one(source, obj, out, env, probe_defines())
        link_probe(obj, driver, control_exe, out, env)
        paired(control_exe, args.reference, out / (label + '.paired.log'), reject=True)
        rejected.append(label)
    result = {'paired': summary, 'rejected_controls': rejected, 'footprint': rows, 'fixups': FIXUPS, 'literals': len(literals),
              'buffer_bytes': BUFFER[1], 'reference_sha256': REFERENCE_HASH, 'compiler_sha256': C2_HASH,
              'ordinary_compiles_match_normal_object': True, 'retail_buffer_slot_unreferenced': True}
    print('Both ordinary compiles match the normal object; negative controls rejected:', rejected)
    if args.modern_cl:
        result['modern_compiler'] = modern_shape(args.modern_cl, args.reference, out, env)
        print('Modern compiler:', result['modern_compiler'])
    else:
        result['modern_compiler'] = None
        print('Skipped the optional modern-compiler comparison: no --modern-cl and no RR95_MODERN_CL.')
    if args.link_proof:
        result['link_proof'] = link_proof(fresh, base, literals, out, env, retail_path)
        print('Isolated link:', {k: v for k, v in result['link_proof'].items() if k != 'runs'})
    if any(digest(p) != value for p, value in protected.items()):
        raise ValueError('A protected input or normal output changed')
    result['normal_outputs_unchanged'] = True
    (out / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
    print('PASS. Normal outputs unchanged. Report:', out / 'result.json')


if __name__ == '__main__':
    main()
