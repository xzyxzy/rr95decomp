"""Read LINK 3.00's relocation reservation and optionally trace an isolated link.

The tracing helper is diagnostic-only. No normal game object, pinned linker
binary or normal executable is rewritten. See docs/PE_RELOC_RESERVATION.md.
"""
import argparse
import bisect
import collections
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import struct
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'regmodel'))
from filecheck import link_line
from pecoff import EXTERNAL, Image, Obj, Section, Symbol, make_object
from toolchain import DECOMP, environment, msvc400, retail

BUILD = DECOMP / 'build'
DEFAULT_OUT = BUILD / 'reloc-audit'
LINK_HASH = '81109c8cb534debc0c5645db7c3a1b99dd646d982b0fd545070ceb1c77f9cb6c'


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def save_json(path, value):
    path.write_text(json.dumps(value, indent=2) + '\n', encoding='utf-8')


def relocation_info(image):
    pe = struct.unpack_from('<I', image.data, 0x3c)[0]
    machine = struct.unpack_from('<H', image.data, pe + 4)[0]
    magic = struct.unpack_from('<H', image.data, pe + 24)[0]
    if machine != 0x14c or magic != 0x10b:
        raise ValueError('This audit requires an i386 PE32 image')
    if image.data[pe + 26:pe + 28] != bytes((3, 0)):
        raise ValueError('This reservation formula is specific to LINK 3.00')
    base_of_code = struct.unpack_from('<I', image.data, pe + 24 + 20)[0]
    section = image.sections['.reloc']
    rva, size = image.directories[5]
    start = image.offset(rva)
    at, end = start, start + size
    sites, padding, blocks = [], 0, 0
    while at < end:
        page, block = struct.unpack_from('<II', image.data, at)
        if block < 8 or block % 4 or at + block > end:
            raise ValueError('Malformed relocation block')
        blocks += 1
        for word in struct.unpack_from('<%dH' % ((block - 8) // 2), image.data, at + 8):
            kind = word >> 12
            if kind == 3:
                sites.append(page + (word & 0xfff))
            elif kind == 0:
                padding += 1
            else:
                raise ValueError('Unexpected i386 base-relocation type %d' % kind)
        at += block
    pages = (section.rva - base_of_code + 0xfff) // 0x1000
    # LINK @ 0x00427363..0x004273b3: 2*N + 10*min(N, pages).
    # This inverse assumes the observed non-incremental LINK 3.00 path, not
    # arbitrary linkers or additional user contributions to a .reloc section.
    count = (section.vsize - 10 * pages) // 2
    if count < pages:
        count = section.vsize // 12
    if 2 * count + 10 * min(count, pages) != section.vsize:
        raise ValueError('Virtual size does not fit the observed LINK 3.00 sizing rule')
    return {'file_size': len(image.data), 'reloc_rva': section.rva,
            'base_of_code': base_of_code, 'reserved_bytes': section.vsize,
            'raw_bytes': section.rawsize, 'directory_bytes': size,
            'blocks': blocks, 'highlow_count': len(sites), 'absolute_padding_entries': padding,
            'possible_pages': pages, 'inferred_input_count': count,
            'zero_tail': not any(image.data[at:section.rawptr + section.rawsize])}, sites


def run(args, cwd, env, log):
    result = subprocess.run([str(a) for a in args], cwd=cwd, env=env,
                            capture_output=True, text=True, errors='replace', timeout=180)
    log.write_text(result.stdout + result.stderr, encoding='utf-8')
    if result.returncode:
        raise RuntimeError('Command failed; see %s\n%s%s' % (log, result.stdout, result.stderr))


def prepare_tracer(out, env):
    linker = BUILD / 'linkbin/link.exe'
    if digest(linker) != LINK_HASH:
        raise ValueError('Staged LINK differs from the Ghidra-verified 3.00 binary')
    if not (BUILD / 'clock/clock.exe').is_file():
        raise ValueError('Run build.bat before tracing')
    tracer = out / 'RELOCTRACE.exe'
    run([msvc400() / 'bin/cl.exe', '-nologo', '-W3', '-O2', '-G5', '-MT',
         '-Fo' + str(out / 'RELOCTRACE.obj'), '-Fe' + str(tracer),
         DECOMP / 'tools/filecheck/RELOCTRACE.C'], out, env, out / 'compile.log')
    return tracer


def parse_trace(path):
    counts = collections.Counter()
    reserve, emit, events = [], [], None
    for line in path.read_text(encoding='utf-8', errors='replace').splitlines():
        fields = line.split('\t')
        if fields[0] == 'COUNT':
            counts[(fields[4], fields[5])] += int(fields[1])
        elif fields[0] == 'RESERVE':
            reserve.append({'count': int(fields[1]), 'reloc_rva': int(fields[2], 16),
                            'base_of_code': int(fields[3], 16)})
        elif fields[0] == 'EMIT':
            emit.append(int(fields[1]))
        elif fields[0] == 'TRACE_EVENTS':
            events = [int(n) for n in fields[1:]]
    if len(reserve) != 1 or len(emit) != 1 or not events or not all(events):
        raise ValueError('Incomplete or multi-image trace')
    if sum(counts.values()) != reserve[0]['count']:
        raise ValueError('Per-module scans do not explain the complete reservation counter')
    rows = [{'object': obj, 'library': lib, 'counted': n} for (obj, lib), n in counts.items()]
    return reserve[0], emit[0], rows


def trace_link(out, label, objects, flags, libs, tracer, env):
    log = out / (label + '.tsv')
    exe = out / (label + '.exe')
    link_env = dict(env, LINK=subprocess.list2cmdline([str(p) for p in objects]), RR95_RELOC_TRACE_LOG=str(log))
    run([tracer, BUILD / 'linkbin/link.exe', *flags, '-MAP:' + str(out / (label + '.map')),
         '-OUT:' + str(exe), *libs], DECOMP, link_env, out / (label + '.log'))
    reserve, emitted, rows = parse_trace(log)
    info, _ = relocation_info(Image(exe))
    if reserve['count'] != info['inferred_input_count'] or emitted != info['highlow_count']:
        raise ValueError('Trace and emitted image disagree')
    return exe, info, rows


def comparison_target():
    from reccmp.project.detect import argparse_add_project_target_args, argparse_parse_project_target
    parser = argparse.ArgumentParser()
    argparse_add_project_target_args(parser)
    previous = Path.cwd()
    try:
        os.chdir(BUILD)
        return argparse_parse_project_target(parser.parse_args(['--target', 'ROADRASH']))
    finally:
        os.chdir(previous)


def attribute_live(rows, target):
    from reccmp.cvdump.runner import Cvdump
    image = Image(target.recompiled_path)
    info, sites = relocation_info(image)
    pdb = Cvdump(str(target.recompiled_pdb)).modules().section_contributions().run()
    sections = list(image.sections.values())
    modules = {m.id: m for m in pdb.modules}
    intervals = []
    for item in pdb.sizerefs:
        if 0 < item.section <= len(sections) and item.size:
            start = sections[item.section - 1].rva + item.offset
            intervals.append((start, start + item.size, item.module))
    intervals.sort()
    starts, prefix_end = [], []
    for start, end, _ in intervals:
        starts.append(start)
        prefix_end.append(max(end, prefix_end[-1] if prefix_end else end))

    def key(obj, lib):
        return (str(PureWindowsPath(obj)).lower(), str(PureWindowsPath(lib)).lower() if lib else '')

    counts = {key(row['object'], row['library']): dict(row, live=0) for row in rows}
    for site in sites:
        owners = set()
        index = bisect.bisect_right(starts, site) - 1
        while index >= 0 and prefix_end[index] >= site + 4:
            start, end, module = intervals[index]
            if start <= site and site + 4 <= end and module in modules:
                m = modules[module]
                owners.add(key(m.obj, m.lib))
            index -= 1
        if len(owners) != 1 or next(iter(owners)) not in counts:
            raise ValueError('No unique counted module for comparison-image fixup at 0x%08x' % (image.base + site))
        counts[owners.pop()]['live'] += 1
    result = list(counts.values())
    for row in result:
        # "live" here means a final HIGHLOW entry, not retained instructions:
        # DIR32 references to absolute symbols (for example __except_list)
        # contribute to the sizing count but never enter that directory.
        row['not_live'] = row['counted'] - row['live']
        if row['not_live'] < 0:
            raise ValueError('PDB ownership and traced inputs disagree: ' + row['object'])
    if sum(row['live'] for row in result) != info['highlow_count']:
        raise ValueError('Not all live relocations were attributed')
    return sorted(result, key=lambda row: (-row['not_live'], row['object']))


def trace_native(out, tracer, env, reference_info):
    line = link_line()
    target = comparison_target()
    protected = {Path(p): digest(p) for p in (BUILD / 'ROADRASH.EXE', target.recompiled_path, target.recompiled_pdb)}
    link_env = dict(env, LINK=subprocess.list2cmdline(line.objects))
    control = out / 'control.exe'
    run([BUILD / 'clock/clock.exe', BUILD / 'linkbin/link.exe', *line.flags,
         '-OUT:' + str(control), *line.libs], DECOMP, link_env, out / 'control.log')
    exe, info, rows = trace_link(out, 'traced', line.objects, line.flags, line.libs, tracer, env)
    if control.read_bytes() != exe.read_bytes():
        raise ValueError('Tracing changed the scratch link output')
    comparison_info, _ = relocation_info(Image(target.recompiled_path))
    if comparison_info['highlow_count'] != info['highlow_count']:
        raise ValueError('The configured comparison image does not have the traced live count')
    attributed = attribute_live(rows, target)
    for path, previous in protected.items():
        if digest(path) != previous:
            raise ValueError('Protected normal/comparison output changed: ' + str(path))
    summary = {'traced_input_count': info['inferred_input_count'], 'live_count': info['highlow_count'],
               'counted_but_not_live': sum(row['not_live'] for row in attributed),
               'retail_inferred_count': reference_info['inferred_input_count'],
               'unexplained_slots': reference_info['inferred_input_count'] - info['inferred_input_count'],
               'trace_output_identical_to_control': True, 'normal_outputs_unchanged': True,
               'ownership_exe': str(target.recompiled_path), 'ownership_pdb': str(target.recompiled_pdb)}
    save_json(out / 'trace-summary.json', summary)
    save_json(out / 'modules.json', attributed)
    print(json.dumps(summary, indent=2))
    print('Counted contributions absent from the final comparison-image directory:')
    print('These include retained absolute-target fixups, not only discarded sections.')
    for row in attributed:
        if row['not_live']:
            print('  %4d  %s%s' % (row['not_live'], row['object'], ' [' + Path(row['library']).name + ']' if row['library'] else ''))


def self_test(out, tracer, env):
    folder = out / 'self-test'
    folder.mkdir(exist_ok=True)
    (folder / 'ROOT.C').write_text('volatile int value = 1;\nvolatile int *volatile pointer = &value;\n'
                                  'int probe_entry(void) { return *pointer; }\n')
    (folder / 'DEAD.C').write_text('extern volatile int value;\nint unused_function(void) { return value; }\n')
    (folder / 'LIVE_ABS.C').write_text('volatile int value = 1;\nvolatile int *volatile pointer = &value;\n'
                                     'extern int reloc_audit_absolute;\n'
                                     'int probe_entry(void) { return *pointer + (int)&reloc_audit_absolute; }\n')
    for stem in ('ROOT', 'DEAD', 'LIVE_ABS'):
        run([msvc400() / 'bin/cl.exe', '-nologo', '-c', '-O2', '-G5', '-Gy',
             '-Fo' + str(folder / (stem + '.obj')), folder / (stem + '.C')],
            folder, env, folder / (stem + '.log'))
    # Like LIBCMT's __except_list, this symbol is absolute zero, not storage.
    # Its DIR32 reference is retained in the entry function but needs no HIGHLOW.
    absolute = Obj()
    absolute.add(Symbol(0, '_reloc_audit_absolute', 0, -1, 0, EXTERNAL))
    absolute.write(folder / 'ABSOLUTE.obj')
    # Deliberately synthetic data controls, confined to the diagnostic folder.
    # They demonstrate that a reservation count alone cannot identify code.
    name = '_reloc_audit_unused_data'
    for stem in ('DATA_A', 'DATA_B'):
        make_object(folder / (stem + '.obj'), Section('.rdata', 0x40301040, bytes(4), 4),
                    {0: (name, 6)}, {name: 0})
    flags = ['-nologo', '-NODEFAULTLIB', '-ENTRY:probe_entry', '-SUBSYSTEM:CONSOLE', '-OPT:REF', '-INCREMENTAL:NO']
    results = []
    for label, names in (('base', ['ROOT']), ('dead-code', ['ROOT', 'DEAD']),
                         ('dead-data', ['ROOT', 'DATA_A']), ('duplicate-data', ['ROOT', 'DATA_A', 'DATA_B']),
                         ('live-absolute', ['LIVE_ABS', 'ABSOLUTE'])):
        _, info, _ = trace_link(folder, label, [folder / (name + '.obj') for name in names], flags, [], tracer, env)
        results.append({'case': label, 'counted': info['inferred_input_count'], 'live': info['highlow_count'],
                        'reserved': info['reserved_bytes']})
    expected = [('base', 2, 2, 24), ('dead-code', 3, 2, 26),
                ('dead-data', 3, 2, 26), ('duplicate-data', 3, 2, 26), ('live-absolute', 3, 2, 26)]
    if [(r['case'], r['counted'], r['live'], r['reserved']) for r in results] != expected:
        raise ValueError('Reservation control changed: ' + repr(results))
    save_json(folder / 'results.json', results)
    print('PASS: dead code/data and retained absolute-target fixups reserve slots; duplicate COMDAT data is counted once.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--trace', action='store_true', help='A/B link existing normal objects and attribute the counter by module')
    parser.add_argument('--self-test', action='store_true', help='test isolated code/data/duplicate COMDATs and retained absolute fixups')
    parser.add_argument('--out', type=Path, default=DEFAULT_OUT, help='diagnostic output folder (default: build/reloc-audit)')
    args = parser.parse_args()
    reference_path = retail()
    pinned = re.search(r'sha256:\s*(\w+)', (DECOMP / 'reccmp-project.yml').read_text()).group(1)
    if digest(reference_path) != pinned:
        raise ValueError('Retail identity differs from reccmp-project.yml')
    reference_info, _ = relocation_info(Image(reference_path))
    normal_info, _ = relocation_info(Image(BUILD / 'ROADRASH.EXE'))
    print('Image       counted*    live   blocks   used bytes   reserved bytes   raw bytes')
    for label, info in (('retail', reference_info), ('normal', normal_info)):
        print('%-10s %9d %7d %8d %12d %16d %11d' % (label, info['inferred_input_count'], info['highlow_count'],
              info['blocks'], info['directory_bytes'], info['reserved_bytes'], info['raw_bytes']))
    print('* Inferred under the verified non-incremental LINK 3.00 sizing rule; --trace observes the rebuild directly.')
    if args.trace or args.self_test:
        out = args.out.resolve()
        out.mkdir(parents=True, exist_ok=True)
        env = environment()
        env['PATH'] = str(BUILD / 'linkbin') + os.pathsep + env['PATH']
        tracer = prepare_tracer(out, env)
        if args.self_test:
            self_test(out, tracer, env)
        if args.trace:
            trace_native(out, tracer, env, reference_info)


if __name__ == '__main__':
    main()
