"""Verify the reconstructed course-tree builders against the pinned secondary binary.

The reference is mapped only inside the native test process. Its entry point is
never run and no file is opened for writing. Allocation is the one shared test
boundary. Normal build inputs/outputs and both reference files remain untouched.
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
from pecoff import COMDAT, EXTERNAL, Image, Obj, differences
from reloc_audit import prepare_tracer, trace_link, relocation_info, run
from toolchain import environment, msvc400, retail

REFERENCE_HASH = '9e40e25737149ab095061b7154797a35495faea97644fafc5a1e616f1400c968'
RETAIL_HASH = '73d7f9744b5b1a9482b3909950cdf3fe34119fe13d023b031e9c6739a60f18a2'
C2_HASH = '820ed4e4930db97bcba646afb88fdb7d1f329631ca8e5b84096c0d6daa82e9a9'
FLAGS = ['-nologo', '-c', '-W3', '-O2', '-G5', '-MT', '-Zi', '-Gy', '-DWIN32', '-D_WINDOWS']
SOURCE = DECOMP / 'src/COURSETREE.C'
MARKER = "// The tree builders. EA's anniversary image keeps these ten procedures among this file's, at"
# The probe's copy points the allocator at the shared test substitute.
RENAMES = {'PoolAlloc': 'ProbePoolAlloc'}
LEDGER = {'@InsertCourseSplit@4': 7, '@InsertCourseMerge@4': 7, '@NewForkNode@4': 0, '@NewCourseSegment@36': 0,
          '@NewSegmentNode@4': 0, '@SetSegmentEndCurve@12': 0, '@SetSegmentCurve@12': 0,
          '@CloneCourseSegment@4': 0, '@GetPathTileCount@4': 0, '@IsPathChunk@4': 0}
RETAIL_FUNCTIONS = ['@RelocateCourseTreeNode@8', '@NormalizeSegmentStreams@4', '@BindCourseTreeSegments@8',
                    '@RelocatePointers@4', '@SetSegmentLaneCounts@12', '@GetSegmentEndLaneCounts@16',
                    '@ReconcileForkLaneCounts@4', '_FinalizeCourseTree']
# The two terminator nodes: symbol, retail address, type and flags.
NODES = (('_g_BranchStartNode', 0x00475360, (3, 0)), ('_g_BranchEndNode', 0x00475368, (4, 0)))
NODE_BYTES = b''.join(struct.pack('<II', *value) for _, _, value in NODES)
# The unchanged course/cache prefix now shares COURSETREE's allocation with the
# nodes. The historical before-family control still substitutes the same three
# unexplained words for the two nodes, at the same native addresses.
CACHE_START = 0x00475330
CACHE_BYTES = bytes(0x30)
CACHE_SYMBOLS = {'_g_pCourseSgsChunk': 0, '_g_pCourseNodChunk': 4, '_DAT_00475338': 8,
                 '_g_pMafStreamConfig': 0x0c, '_DAT_00475340': 0x10}
NODE_PLACEHOLDER_DEFINITIONS = ('// GLOBAL: ROADRASH 0x00475360\nint DAT_00475360 = 3;\n// GLOBAL: ROADRASH 0x00475364\n'
                                'int DAT_00475364 = 0;\n// GLOBAL: ROADRASH 0x00475368\nint DAT_00475368 = 4;\n')
PLACEHOLDERS = {'_DAT_00475360': 0x00475360, '_DAT_00475364': 0x00475364, '_DAT_00475368': 0x00475368}
RPTH_TAG, DEFAULT_TILES = 0x52505448, 5320
# The probe's kinds of paired case, in the order it runs them: the two builders' walks, then each of the other
# eight procedures called directly.
KINDS = ('split walk', 'merge walk', 'fork node', 'segment record', 'road node', 'end curve', 'whole curve',
         'segment copy', 'tile count', 'tag test')
# Compiled negative controls: label, source text, its mutation and the kind of case that must reject it. The
# probe stops at its first mismatch, so a mutation a builder's walk reaches is rejected there. The first ten
# are one per procedure. The last six change only what no walk exercises, so they pass all 21,840 walks and
# are rejected by the direct cases of their own procedure.
CONTROLS = [
    ('split-wrong-terminator', 'pBranch->apLink[0] = (struct TileNode *)&g_BranchEndNode;',
     'pBranch->apLink[0] = (struct TileNode *)&g_BranchStartNode;', 'split walk'),
    ('merge-curve-sign', 'SetSegmentEndCurve(pNode, 1, -1);\n            SetSegmentEndCurve(pBranch, 1, 1);',
     'SetSegmentEndCurve(pNode, 1, 1);\n            SetSegmentEndCurve(pBranch, 1, -1);', 'merge walk'),
    ('fork-length', 'pNode->nLength = 100 << 8;', 'pNode->nLength = 100;', 'split walk'),
    ('segment-streams-swapped', '        pSegment->pLanes = pLanes;\n        pSegment->pHazards = pHazards;\n',
     '        pSegment->pLanes = pHazards;\n        pSegment->pHazards = pLanes;\n', 'segment record'),
    ('road-node-length', 'pNode->nLength = pSegment->nLength;', 'pNode->nLength = 0;', 'split walk'),
    ('end-curve-one-tile-early', 'int i = pPath->nCount - nTiles;', 'int i = pPath->nCount - nTiles - 1;',
     'merge walk'),
    ('curve-keeps-grade', '    for (i = 0; i < pPath->nCount; i++) {\n        pPath->abTile[i * 2] = bCurve;\n'
     '        pPath->abTile[i * 2 + 1] = 0;\n', '    for (i = 0; i < pPath->nCount; i++) {\n'
     '        pPath->abTile[i * 2] = bCurve;\n', 'split walk'),
    ('shared-lanes', '            case 4:\n            case 5:\n            case 6:\n',
     '            case 4:\n            case 6:\n', 'split walk'),
    ('default-tile-count', 'return 5320;', 'return 5321;', 'tile count'),
    ('inverted-tag-test', 'return pPath->dwTag == SEGMENT_RPTH_TAG;', 'return pPath->dwTag != SEGMENT_RPTH_TAG;',
     'tag test'),
    ('fork-type-byte', 'pNode->nType = nType;', 'pNode->nType = nType & 0xff;', 'fork node'),
    ('road-length-short', 'pNode->nLength = pSegment->nLength;', 'pNode->nLength = (short)pSegment->nLength;',
     'road node'),
    ('end-curve-zero-tiles', 'int i = pPath->nCount - nTiles;', 'int i = pPath->nCount - (nTiles ? nTiles : 1);',
     'end curve'),
    ('curve-capped-at-200', 'for (i = 0; i < pPath->nCount; i++) {',
     'for (i = 0; i < pPath->nCount && i < 200; i++) {', 'whole curve'),
    ('copy-skips-one-size', '            switch (i) {\n            case 0:\n',
     '            switch (i) {\n            case 0:\n                if (pChunk[1] == 0x101) break;\n', 'segment copy'),
    ('tile-count-ignores-high-bit', 'if (pPath->dwTag == SEGMENT_RPTH_TAG) return pPath->nCount;',
     'if ((pPath->dwTag & 0x7fffffff) == SEGMENT_RPTH_TAG) return pPath->nCount;', 'tile count'),
]
# Source shapes the secondary image cannot tell from the reconstruction, because its compiler emits nothing
# for a case that only breaks or for a case that repeats the default. Each must pass every paired case; cl 10
# counts some of them differently. They are measured for the README's limits, not built.
COPY_ARM = '                memcpy(*ppChunk, pChunk, pChunk[1]);\n                break;\n'
# The copy routine's switch with do-nothing slots named after its four copied ones: the slots, whether a
# default that only breaks follows, and the DIR32 count cl 10 gives the routine. Measured sets, not a rule.
COPY_SHAPES = [
    ((1,), False, 0), ((2,), False, 0), ((3,), False, 0), ((7,), False, 0), ((11,), False, 0),
    ((1, 7), False, 0), ((), True, 0),
    ((1, 2), False, 6), ((2, 3), False, 6), ((7, 8), False, 6), ((1, 2, 3), False, 6),
    ((1, 2, 3, 7), False, 6), ((1, 2, 3), True, 6),
    ((7, 8, 9, 10, 11), False, 7), ((1, 2, 3, 7, 8), False, 7), ((1, 2, 3, 7, 8, 9), False, 7),
    ((1, 2, 3, 7, 8, 9, 10), False, 8), ((1, 2, 3, 7, 8, 9, 10, 11), False, 8),
]


def copy_shape(slots, default, count):
    arm = COPY_ARM + ''.join('            case %d:\n' % i for i in slots)
    if slots:
        arm += '                break;\n'
    if default:
        arm += '            default:\n                break;\n'
    label = 'copy-names-' + '-'.join([str(i) for i in slots] + ['default'] * default)
    return label, [(COPY_ARM, arm)], {'@CloneCourseSegment@4': count} if count else {}


EQUIVALENT_SHAPES = [copy_shape(*shape) for shape in COPY_SHAPES] + [
    ('walks-stop-by-default',
     [('        case COURSE_NODE_SPLIT:\n            return;\n        case COURSE_NODE_MERGE:\n            pNode =',
       '        case COURSE_NODE_MERGE:\n            pNode ='),
      ('        case COURSE_NODE_MERGE:\n            return;\n        case COURSE_NODE_TYPE3:',
       '        case COURSE_NODE_TYPE3:')], {}),
]


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def items(path, names=None, labels=True):
    """Non-debug sections keyed by the symbol they define; relocation targets by name.

    cl numbers a jump table's label after every source label of the file, so the name of a retail function's
    table moves when procedures are added below it. With labels=False a label is named by its section and
    offset; the bytes and every other target must still agree.
    """
    obj = Obj(path)
    names = names or {}
    rename = lambda n: names.get(n, n)
    owners = {}
    for index, section in enumerate(obj.sections, 1):
        defined = [s.name for s in obj.symbols if s.section == index and not s.name.startswith(('.', '$L'))]
        owners[index] = rename(defined[0]) if defined else None

    def target(i):
        symbol = obj.by_index[i]
        if not labels and symbol.name.startswith('$L') and symbol.section > 0:
            return ('label', owners[symbol.section], symbol.value)
        return rename(symbol.name)

    result, plain = {}, []
    for index, section in enumerate(obj.sections, 1):
        if section.name.startswith('.debug'):
            continue
        row = (section.name, section.flags, section.size, section.raw,
               tuple((o, target(i), k) for o, i, k in section.relocations()))
        if section.flags & COMDAT and owners[index]:
            result[owners[index]] = row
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


def initialized(path):
    """The object's ordinary .data sections: raw bytes, relocation count and public symbols by offset."""
    obj = Obj(path)
    rows = []
    for index, section in enumerate(obj.sections, 1):
        if section.name == '.data' and not section.flags & COMDAT:
            rows.append((section.raw, len(section.relocations()),
                         {s.name: s.value for s in obj.symbols if s.section == index and s.storage == EXTERNAL}))
    return rows


def probe_defines():
    return ['-D%s=%s' % pair for pair in RENAMES.items()]


def link_probe(coursetree, driver, exe, out, env):
    run([msvc400() / 'bin/link.exe', '-nologo', '-subsystem:console', '-out:' + str(exe),
         driver, coursetree, 'kernel32.lib', 'libcmt.lib'], out, env, exe.with_suffix('.link.log'))


def paired(exe, reference, log, reject=None):
    """Run the probe. With reject, it must stop at a paired mismatch in that kind of case."""
    result = subprocess.run([str(exe), str(reference)], cwd=exe.parent, env=dict(os.environ, __COMPAT_LAYER='RunAsInvoker'),
                            capture_output=True, text=True, errors='replace', timeout=600)
    text = result.stdout + result.stderr
    log.write_text(text, encoding='utf-8')
    if reject:
        mismatch = re.search(r'Course-tree mismatch kind=(\d+) ', text)
        if not result.returncode or not mismatch:
            raise ValueError('Negative control did not fail by a paired mismatch: ' + text)
        if KINDS[int(mismatch.group(1))] != reject:
            raise ValueError('Negative control was rejected by the %s cases, not the %s cases: %s' %
                             (KINDS[int(mismatch.group(1))], reject, text))
    elif result.returncode or not re.search(r'PASS: \d+ paired', text):
        raise ValueError('Paired course-tree verification failed: ' + text)
    return text.strip()


def module_counts(rows):
    counts = collections.Counter()
    for row in rows:
        counts[(PureWindowsPath(row['object']).name.lower(),
                PureWindowsPath(row['library']).name.lower() if row['library'] else '')] += row['counted']
    return counts


def publics(path, image):
    rvas = [s.rva for s in image.sections.values()]
    return {name: image.base + rvas[int(section, 16) - 1] + int(offset, 16) for section, offset, name in
            re.findall(r'^ (\d{4}):([0-9a-f]{8})\s+(\S+)', Path(path).read_text(encoding='latin1'), re.M)
            if 0 < int(section, 16) <= len(rvas)}


def link_proof(fresh, base, out, env, retail_path):
    folder = out / 'link-proof'
    folder.mkdir(exist_ok=True)
    env = dict(env, PATH=str(DECOMP / 'build/linkbin') + os.pathsep + env['PATH'])
    tracer = prepare_tracer(folder, env)
    line = link_line()
    for stem in fresh:
        if sum(PureWindowsPath(p).stem.lower() == stem for p in line.objects) != 1:
            raise ValueError('Expected %s exactly once in the normal link' % stem.upper())
    results = {}
    for label, objects in [('without-builders', base), ('with-builders', fresh)]:
        inputs = [str(objects.get(PureWindowsPath(p).stem.lower(), p)) for p in line.objects]
        control = folder / (label + '-ordinary.exe')
        run([DECOMP / 'build/clock/clock.exe', DECOMP / 'build/linkbin/link.exe', *line.flags,
             '-OUT:' + str(control), *line.libs], DECOMP, dict(env, LINK=subprocess.list2cmdline(inputs)),
            folder / (label + '-ordinary.log'))
        exe, info, modules = trace_link(folder, label, inputs, line.flags, line.libs, tracer, env)
        if exe.read_bytes() != control.read_bytes():
            raise ValueError('Tracing changed the ' + label + ' link')
        results[label] = {'path': str(exe), 'sha256': digest(exe), 'info': info, 'modules': modules}
    before, after = Image(results['without-builders']['path']), Image(results['with-builders']['path'])
    if after.data != (DECOMP / 'build/ROADRASH.EXE').read_bytes():
        raise ValueError('The independently compiled COURSETREE input does not reproduce the normal EXE')
    if len(before.data) != len(after.data) or before.directories != after.directories or before.fixups() != after.fixups():
        raise ValueError('The builders change file size, directories or live fixups')
    if before.imports() != after.imports():
        raise ValueError('The builders change the import table')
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
        raise ValueError('The builders change bytes outside the reservation-size field')
    retail_data = Path(retail_path).read_bytes()
    against_retail = [i for i, (x, y) in enumerate(zip(after.data, retail_data)) if x != y]
    if len(after.data) != len(retail_data) or not set(against_retail) <= set(range(field, field + 4)):
        raise ValueError('The normal EXE differs from retail outside the reservation-size field')
    old_map = publics(folder / 'without-builders.map', before)
    new_map = publics(folder / 'with-builders.map', after)
    survivors = sorted(name for name in new_map if name in LEDGER or name.startswith('??_C@') and name not in old_map)
    if survivors:
        raise ValueError('A builder or a literal of theirs survived the link: ' + ', '.join(survivors))
    nodes = {name: address for name, address, _ in NODES}
    if {n: new_map.get(n) for n in nodes} != nodes or {n: old_map.get(n) for n in PLACEHOLDERS} != PLACEHOLDERS:
        raise ValueError('The terminator nodes or the words they replace are not at retail addresses')
    if any(n in old_map for n in nodes) or any(n in new_map for n in PLACEHOLDERS) or \
            {n: a for n, a in old_map.items() if n not in PLACEHOLDERS} != \
            {n: a for n, a in new_map.items() if n not in nodes}:
        raise ValueError('The builders moved or changed a public symbol besides the two nodes')
    first = NODES[0][1]
    at = after.offset(first - after.base)
    if after.data[at:at + len(NODE_BYTES)] != NODE_BYTES or before.data[at:at + len(NODE_BYTES)] != NODE_BYTES:
        raise ValueError('The linked terminator-node bytes differ from retail')
    old = module_counts(results['without-builders']['modules'])
    new = module_counts(results['with-builders']['modules'])
    changed = {'%s(%s)' % (o, l) if l else o: new[(o, l)] - old[(o, l)]
               for o, l in set(old) | set(new) if new[(o, l)] != old[(o, l)]}
    expected = {'coursetree.obj': sum(LEDGER.values())}
    if changed != expected:
        raise ValueError('Contribution changes are not the builders alone: ' + repr(changed))
    old_info, new_info = results['without-builders']['info'], results['with-builders']['info']
    reference_info, _ = relocation_info(Image(retail_path))
    return {'additional_contributions': new_info['inferred_input_count'] - old_info['inferred_input_count'],
            'by_module': changed,
            'counted_before': old_info['inferred_input_count'], 'counted_after': new_info['inferred_input_count'],
            'remaining_slots': reference_info['inferred_input_count'] - new_info['inferred_input_count'],
            'reserved_before': old_info['reserved_bytes'], 'reserved_after': new_info['reserved_bytes'],
            'retail_reserved': reference_info['reserved_bytes'], 'live_fixups': new_info['highlow_count'],
            'node_addresses': {name: '0x%08x' % address for name, address in nodes.items()},
            'bytes_differing_from_retail': len(against_retail),
            'differences': {name: len(values) for name, values in differences(before, after).items()},
            'normal_reproduced': True, 'runs': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/coursetree-check')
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
    normal = DECOMP / 'build/COURSETREE.obj'
    protected_paths = [DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                       DECOMP / 'build/debug/ROADRASH.pdb',
                       args.reference, retail_path, SOURCE, DECOMP / 'src/DISPLIST.H',
                       DECOMP / 'src/TILENODE.H', DECOMP / 'src/TRACKREC.H', normal,
                       msvc400() / 'bin/c2.exe']
    protected = {p: digest(p) for p in protected_paths}
    if out == (DECOMP / 'build').resolve() or any(p.resolve().parent == out for p in protected_paths):
        raise ValueError('Output directory overlaps protected inputs')
    env = environment()
    unit = unit_source(SOURCE, out)

    # Retail keeps the two nodes, refers to neither, and tests no chunk for the RPTH tag.
    retail_image = Image(retail_path)
    cache_at = retail_image.offset(CACHE_START - retail_image.base)
    if retail_image.data[cache_at:cache_at + len(CACHE_BYTES)] != CACHE_BYTES:
        raise ValueError('The native course/cache prefix is not the preserved zero image')
    first = NODES[0][1]
    at = retail_image.offset(first - retail_image.base)
    if retail_image.data[at:at + len(NODE_BYTES)] != NODE_BYTES:
        raise ValueError('Retail does not hold the two terminator nodes at 0x%08x' % first)
    sites = sorted(retail_image.fixups())[::4]
    targets = {struct.unpack_from('<I', retail_image.data, retail_image.offset(site))[0] for site in sites}
    if any(first <= t < first + len(NODE_BYTES) for t in targets) or \
            any(first <= retail_image.base + site < first + len(NODE_BYTES) for site in sites):
        raise ValueError('Retail refers to a terminator node or relocates a word inside one')
    code = retail_image.raw('.text')
    if struct.pack('<I', RPTH_TAG) in code or struct.pack('<I', DEFAULT_TILES) in code:
        raise ValueError('Retail code holds the RPTH tag or the default tile count')

    fresh, control = out / 'COURSETREE.obj', out / 'COURSETREE-control.obj'
    compile_one(unit, fresh, out, env)
    compile_one(unit, control, out, env)
    if items(fresh) != items(control) or items(fresh) != items(normal):
        raise ValueError('Ordinary compiles do not reproduce the normal COURSETREE object')
    rows = footprint(fresh)
    if {n: rows[n]['dir32'] for n in LEDGER if n in rows} != LEDGER or any(n not in rows for n in RETAIL_FUNCTIONS):
        raise ValueError('The documented ten-procedure, fourteen-contribution footprint changed: ' + repr(rows))
    full_items, full_plain = items(fresh, labels=False)
    if set(full_items) != set(LEDGER) | set(RETAIL_FUNCTIONS):
        raise ValueError('The object holds something besides the eight retail functions and the ten builders')
    node_offsets = {name: address - CACHE_START for name, address, _ in NODES}
    if initialized(fresh) != [(CACHE_BYTES + NODE_BYTES, 0, dict(CACHE_SYMBOLS, **node_offsets))]:
        raise ValueError('The object does not hold exactly the course/cache prefix and the two terminator nodes')

    text = unit.read_bytes().decode('ascii').replace('\r\n', '\n')
    if text.count(MARKER) != 1:
        raise ValueError('Builder section marker changed')
    base_source = out / 'base' / 'COURSETREE.C'
    base_source.parent.mkdir(exist_ok=True)
    base_source.write_text(text[:text.index(MARKER)].rstrip('\n') + '\n' + NODE_PLACEHOLDER_DEFINITIONS)
    base = base_source.parent / 'COURSETREE.obj'
    compile_one(base_source, base, out, env)
    base_items, base_plain = items(base, labels=False)
    if [p for p in base_plain if p[0] != '.data'] != [p for p in full_plain if p[0] != '.data'] or \
            base_items != {k: v for k, v in full_items.items() if k not in LEDGER}:
        raise ValueError('The retail functions depend on the builder section')

    # Keep the complete historical data control: the same prefix and public
    # symbols, followed by the first twelve node bytes as three placeholders.
    # Native alignment supplies the final four zero bytes in the isolated link.
    placeholder_offsets = {name: address - CACHE_START for name, address in PLACEHOLDERS.items()}
    if initialized(base) != [(CACHE_BYTES + NODE_BYTES[:12], 0, dict(CACHE_SYMBOLS, **placeholder_offsets))]:
        raise ValueError('The before-family object is not the same cache prefix with three placeholder words')

    probe_obj = out / 'COURSETREE-probe.obj'
    compile_one(unit, probe_obj, out, env, probe_defines())
    back = {'@%s@4' % new: '@%s@4' % old for old, new in RENAMES.items()}
    if items(probe_obj, back) != items(fresh):
        raise ValueError('The probe object differs from the normal one beyond its allocator name')
    driver = out / 'COURSETREEPROBE.obj'
    compile_one(HERE / 'COURSETREEPROBE.C', driver, out, env)
    exe = out / 'COURSETREEPROBE.exe'
    link_probe(probe_obj, driver, exe, out, env)
    summary = paired(exe, args.reference, out / 'paired.log')
    print(summary)
    if {kind for _, _, _, kind in CONTROLS} != set(KINDS):
        raise ValueError('A kind of paired case has no negative control that it must reject')
    rejected = {}
    for label, old, new, kind in CONTROLS:
        if text.count(old) != 1:
            raise ValueError('Negative-control anchor changed: ' + label)
        source = out / 'controls' / label / 'COURSETREE.C'
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(text.replace(old, new))
        obj, control_exe = out / (label + '.obj'), out / (label + '.exe')
        compile_one(source, obj, out, env, probe_defines())
        link_probe(obj, driver, control_exe, out, env)
        paired(control_exe, args.reference, out / (label + '.paired.log'), reject=kind)
        rejected[label] = kind
    shapes = {}
    for label, edits, counts in EQUIVALENT_SHAPES:
        shaped = text
        for old, new in edits:
            if shaped.count(old) != 1:
                raise ValueError('Equivalent-shape anchor changed: ' + label)
            shaped = shaped.replace(old, new)
        source = out / 'shapes' / label / 'COURSETREE.C'
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(shaped)
        obj, shape_exe = out / (label + '.obj'), out / (label + '.exe')
        compile_one(source, obj, out, env, probe_defines())
        measured = footprint(obj)
        if {n: measured[n]['dir32'] for n in LEDGER} != dict(LEDGER, **counts):
            raise ValueError('The documented count of an equivalent shape changed: ' + label)
        link_probe(obj, driver, shape_exe, out, env)
        if paired(shape_exe, args.reference, out / (label + '.paired.log')) != summary:
            raise ValueError('An equivalent shape did not pass the same paired cases: ' + label)
        shapes[label] = sum(dict(LEDGER, **counts).values())
    result = {'paired': summary, 'rejected_controls': rejected, 'equivalent_shapes': shapes,
              'footprint': {n: rows[n] for n in LEDGER}, 'contributions': sum(LEDGER.values()),
              'reference_sha256': REFERENCE_HASH, 'compiler_sha256': C2_HASH,
              'ordinary_compiles_match_normal_object': True,
              'retail_functions_independent_of_builder_section': True,
              'retail_nodes_unreferenced': True, 'retail_code_has_no_rpth_test': True}
    print('Both ordinary compiles match the normal object; %d negative controls rejected, each by the kind of '
          'case named:' % len(rejected), rejected)
    by_total = collections.defaultdict(list)
    for label, total in shapes.items():
        by_total[total].append(label)
    print('%d equivalent shapes pass the same cases; by family total:' % len(shapes), dict(sorted(by_total.items())))
    if args.link_proof:
        result['link_proof'] = link_proof({'coursetree': fresh}, {'coursetree': base}, out, env, retail_path)
        print('Isolated link:', {k: v for k, v in result['link_proof'].items() if k != 'runs'})
    if any(digest(p) != value for p, value in protected.items()):
        raise ValueError('A protected input or normal output changed')
    result['normal_outputs_unchanged'] = True
    (out / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
    print('PASS. Normal outputs unchanged. Report:', out / 'result.json')


if __name__ == '__main__':
    main()
