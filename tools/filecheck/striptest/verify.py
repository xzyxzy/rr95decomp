"""Verify the reconstructed reverse-strip test against the pinned secondary binary.

The reference is mapped only inside the native test process. Its entry point is
never run and no file is opened for writing. The procedure calls nothing in the
secondary image, so there is no boundary to substitute. Normal build
inputs/outputs and both reference files remain untouched.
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
sys.path[:0] = [str(FILECHECK), str(DECOMP / 'tools/regmodel'), str(DECOMP / 'tests')]
from forcedlink import run_pinned_link
from filecheck import link_line
from overlaid import unit_source
from pecoff import COMDAT, EXTERNAL, HIGHLOW, Image, Obj
from reloc_audit import prepare_tracer, trace_link, relocation_info, run
from toolchain import environment, msvc400, retail

REFERENCE_HASH = '9e40e25737149ab095061b7154797a35495faea97644fafc5a1e616f1400c968'
RETAIL_HASH = '73d7f9744b5b1a9482b3909950cdf3fe34119fe13d023b031e9c6739a60f18a2'
C2_HASH = '820ed4e4930db97bcba646afb88fdb7d1f329631ca8e5b84096c0d6daa82e9a9'
FLAGS = ['-nologo', '-c', '-W3', '-O2', '-G5', '-MT', '-Zi', '-Gy', '-DWIN32', '-D_WINDOWS']
DIR32 = 6
SOURCE = DECOMP / 'src/TILESTATE.C'
OBJECT = SOURCE.with_suffix('.obj').name.lower()
# The comment that opens the family's section, the procedure and the retail function it mirrors.
MARKER = '// The reverse-strip test.'
PROCEDURE, TWIN = '@IsReverseStrip@4', '@IsForwardStrip@4'
REVERSE, FORWARD = '_g_TileStripReverseTraversal', '_g_TileStripForwardTraversal'
# The reverse and the forward strip's address in each image. In the normal link both are 0x410-byte
# communal definitions of one data-only object.
STRIPS = {'retail': (0x0049ea20, 0x0049ee30), 'secondary': (0x005f3240, 0x005f3660)}
STRIP_BYTES, STRIP_OWNER = 0x410, 'segringcommon.obj'
# Where each image holds the ten-byte test of the reverse and of the forward strip. Retail has no
# reverse-strip test.
TESTS = {'retail': ([], [0x00453d00]), 'secondary': ([0x00474960], [0x00474950])}
# Each secondary test's jump-table entry and the calls that reach it. IsForwardStrip's counterpart is
# called once, from AdvanceTileStrip's, which shows the scan sees real references.
ENTRIES = {0x00474960: (0x00401cc6, []), 0x00474950: (0x004025d6, [0x004712a3])}
# Every relocation site that names each strip, by image.
STRIP_SITES = {
    'retail': {
        0x0049ea20: [0x00454167, 0x004541c6, 0x00455356, 0x0045538b, 0x004553b0],
        0x0049ee30: [0x00453d02, 0x00454186, 0x004541a1, 0x004541e2, 0x00455348, 0x00455368, 0x004554d5, 0x004554ed],
    },
    'secondary': {
        0x005f3240: [0x00474659, 0x00474690, 0x00474962, 0x004749b4, 0x00474a21],
        0x005f3660: [0x0047464b, 0x0047467b, 0x004747e7, 0x004747f9, 0x00474952, 0x004749d1, 0x004749f1, 0x00474a3c],
    },
}
# The one site naming the reverse strip that is not a register load. Retail's is the end bound of the
# segment table's fill loop, because that table ends where the strip starts; the secondary's is the procedure.
COMPARED = {'retail': 0x004553b0, 'secondary': 0x00474962}
# InitializeTileRendering and its secondary counterpart: the two adjacent CreateStrip calls (the
# forward strip with flag 1, then the reverse strip with flag 0), whether the strip is loaded before
# the tree pointer, and the sites holding the segment table's start and its fill loop's end bound.
CREATION = {
    'retail': (0x00455345, True, 0x004553a0, 0x004553b0),
    'secondary': (0x00474646, False, 0x0047469f, 0x004746af),
}
SEGMENT_TABLE_BYTES = 0x200
# AdvanceCameraTrack and its secondary counterpart, by extent. Both load the two strips into ECX
# (0xb9) and EDX (0xba) in this order.
CAMERA = {'retail': (0x00454120, 288), 'secondary': (0x00474970, 270)}
CAMERA_LOADS = [('reverse', 0xb9), ('forward', 0xba), ('forward', 0xb9), ('reverse', 0xba), ('forward', 0xb9)]
# Retail objects the probe needs beside TILESTATE: the strips' definitions and the graph's one global.
PROBE_LINK = ['SEGRINGCOMMON', 'TRACKGRAPHBSS']
# What TILESTATE's ring and seam procedures name, never called by the probe, which links to generated fail-fast
# stubs for them (tests/forcedlink.py). Every control's probe links the same object with one procedure changed.
PROBE_UNRESOLVED = (
    '@AllocateEntity@20', '@ComputeArcTanAngle@4', '@ProcessTrafficZoneRecord@8', '_g_aRingSegments',
    '_g_nFinishLinePosition', '_g_nRenderFarClip', '_g_nTrackPosition', '_g_nTrackScrollBase', '_g_pSegmentTable',
)
ANCHOR = '    return pStrip == &g_TileStripReverseTraversal;\n'
# The paired cases each procedure gets, by class.
CASES = {'own': 64, 'other': 64, 'before': 64, 'after': 64, 'inside': 2076, 'edge': 120, 'bits': 552,
         'nearby': 4096, 'foreign': 120, 'random': 32768}
# Each control: the line that replaces ANCHOR, the cases that must disagree in each class, and the
# classes where the number depends on where the probe's strips happen to be linked. The 8 edge cases
# come from the probe's strips lying as retail's do, the forward one directly after the reverse one,
# where the secondary image leaves 16 bytes between them: a record past the reverse strip is the
# forward strip, and the byte before the forward strip is inside the reverse record, on this side only.
CONTROLS = [
    ('forward-strip-tested', '    return pStrip == &g_TileStripForwardTraversal;\n',
     {'own': 64, 'other': 64, 'edge': 8}, set()),
    ('inverted-test', '    return pStrip != &g_TileStripReverseTraversal;\n', CASES, set()),
    ('either-strip-accepted',
     '    return pStrip == &g_TileStripReverseTraversal || pStrip == &g_TileStripForwardTraversal;\n',
     {'other': 64, 'edge': 8}, set()),
    ('next-byte-accepted',
     '    return pStrip == &g_TileStripReverseTraversal ||\n'
     '           (BYTE *)pStrip == (BYTE *)&g_TileStripReverseTraversal + 1;\n', {'after': 64}, set()),
    ('previous-byte-accepted',
     '    return pStrip == &g_TileStripReverseTraversal ||\n'
     '           (BYTE *)pStrip == (BYTE *)&g_TileStripReverseTraversal - 1;\n', {'before': 64}, set()),
    ('whole-record-accepted',
     '    return pStrip >= &g_TileStripReverseTraversal && pStrip < &g_TileStripReverseTraversal + 1;\n',
     {'after': 64, 'inside': 2076, 'edge': 8, 'bits': 80, 'nearby': 489}, set()),
    ('high-half-ignored', '    return (WORD)(DWORD)pStrip == (WORD)(DWORD)&g_TileStripReverseTraversal;\n',
     {'bits': 280}, {'foreign', 'random'}),
]


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def test(strip):
    """cmp ecx, strip; sete al; ret."""
    return b'\x81\xf9' + struct.pack('<I', strip) + b'\x0f\x94\xc0\xc3'


def label_name(obj, index, i):
    """A relocation target by name, except a code label in the same section (a jump table's entry), which is
    named by its offset: cl numbers those labels across the whole file, so a procedure later in the file
    renumbers them without changing the code."""
    symbol = obj.by_index[i]
    if re.match(r'\$L\d+$', symbol.name) and symbol.section == index:
        return '$L+%d' % symbol.value
    return symbol.name


def items(path):
    """Non-debug sections keyed by the symbol they define; relocation targets by name."""
    obj = Obj(path)
    result, plain = {}, []
    for index, section in enumerate(obj.sections, 1):
        if section.name.startswith('.debug'):
            continue
        row = (section.name, section.flags, section.size, section.raw,
               tuple((o, label_name(obj, index, i), k) for o, i, k in section.relocations()))
        defined = [s.name for s in obj.symbols if s.section == index and not s.name.startswith('.')]
        if section.flags & COMDAT and defined:
            result[defined[0]] = row
        else:
            plain.append(row)
    return result, plain


def externals(path):
    """The external names an object leaves undefined, and the communal storage it asks the linker for."""
    symbols = [s for s in Obj(path).symbols if s.storage == EXTERNAL and not s.section]
    return {s.name for s in symbols if not s.value}, sorted((s.name, s.value) for s in symbols if s.value)


def compile_one(source, obj, out, env):
    run([msvc400() / 'bin/cl.exe', *FLAGS, '-I' + str(DECOMP / 'src'),
         '-Fo' + str(obj), '-Fd' + str(out / 'probe.pdb'), source],
        out, env, obj.with_suffix('.log'))


def sites(image):
    """Every HIGHLOW base-relocation site of an image, as addresses."""
    rva, size = image.directories[5]
    at = image.offset(rva)
    end, out = at + size, []
    while at < end:
        page, block = struct.unpack_from('<II', image.data, at)
        if not block:
            break
        out += [image.base + page + (w & 0xfff)
                for w in struct.unpack_from('<%dH' % ((block - 8) // 2), image.data, at + 8) if w >> 12 == HIGHLOW]
        at += block
    return sorted(out)


def target(image, site):
    return struct.unpack_from('<I', image.data, image.offset(site - image.base))[0]


def branches(image):
    """Every address a five-byte call or jump in the image's code could reach, by a scan of all its bytes."""
    text = image.sections['.text']
    code, start = image.raw('.text'), image.base + text.rva
    reach = collections.defaultdict(list)
    for opcode in (0xe8, 0xe9):
        at = code.find(opcode)
        while 0 <= at <= len(code) - 5:
            reach[(start + at + 5 + struct.unpack_from('<i', code, at + 1)[0]) & 0xffffffff].append((start + at, opcode))
            at = code.find(opcode, at + 1)
    return reach


def creation(image, address, strip_first):
    """One CreateStrip(strip, tree, flag) call: the flag pushed, the strip loaded into ECX, and the callee."""
    at = image.offset(address - image.base)
    code = image.data[at:at + 14]
    load, tree = (2, 7) if strip_first else (4, 2)
    if code[0] != 0x6a or code[load] != 0xb9 or code[tree:tree + 2] != b'\x8b\xd6' or code[9] != 0xe8:
        raise ValueError('No CreateStrip call at 0x%08x' % address)
    return (code[1], struct.unpack_from('<I', code, load + 1)[0],
            (address + 14 + struct.unpack_from('<i', code, 10)[0]) & 0xffffffff)


def strip_identity(reference, retail_path):
    """The secondary address the procedure names is the reverse strip's, by the role it plays in both images."""
    ends_at_strip = {}
    for label, path in [('retail', retail_path), ('secondary', reference)]:
        image = Image(path)
        reverse, forward = STRIPS[label]
        named = collections.defaultdict(list)
        for site in sites(image):
            named[target(image, site)].append(site)
        if {address: named[address] for address in (reverse, forward)} != STRIP_SITES[label]:
            raise ValueError('The %s image names its strips somewhere else' % label)
        first, strip_first, table_site, bound_site = CREATION[label]
        made_forward, made_reverse = creation(image, first, strip_first), creation(image, first + 14, strip_first)
        if made_forward[:2] != (1, forward) or made_reverse[:2] != (0, reverse) or made_forward[2] != made_reverse[2]:
            raise ValueError('The %s image does not create the forward and then the reverse strip' % label)
        table_end = target(image, table_site) + SEGMENT_TABLE_BYTES
        if target(image, bound_site) != table_end:
            raise ValueError('The %s segment-table loop is not where it was' % label)
        ends_at_strip[label] = table_end == reverse
        before = {site: image.data[image.offset(site - image.base) - 1] for site in named[reverse] + named[forward]}
        low, size = CAMERA[label]
        if [('reverse' if site in named[reverse] else 'forward', before[site])
                for site in sorted(before) if low <= site < low + size] != CAMERA_LOADS:
            raise ValueError('The %s image does not load the strips as AdvanceCameraTrack does' % label)
        text, start = image.raw('.text'), image.base + image.sections['.text'].rva
        held = tuple([start + m.start() for m in re.finditer(re.escape(test(strip)), text)]
                     for strip in (reverse, forward))
        if held != TESTS[label]:
            raise ValueError('The %s image holds the strip tests somewhere else: %r' % (label, held))
        # Every other site loads the strip into a register: four for the reverse strip, seven for the forward.
        compared = [[site for site in named[strip] if not 0xb8 <= before[site] <= 0xbf] for strip in (reverse, forward)]
        if compared != [[COMPARED[label]], [held[1][0] + 2]]:
            raise ValueError('The %s image compares a strip somewhere else' % label)
    # Retail's fifth site is the table's bound. The secondary image keeps the table elsewhere, so its
    # fifth site, the procedure's, can only be the strip.
    if ends_at_strip != {'retail': True, 'secondary': False}:
        raise ValueError('The segment table no longer tells the strip and the table end apart')


def secondary_tests(reference):
    """Each test in the pinned image has one fixup and one jump-table entry; only the retail twin's is called."""
    image = Image(reference)
    fixups = sites(image)
    reach, pointed = branches(image), {target(image, s) for s in fixups}
    for address, (entry, callers) in ENTRIES.items():
        if [s for s in fixups if address <= s < address + 10] != [address + 2]:
            raise ValueError('The secondary test at 0x%08x does not have its one fixup' % address)
        # The incremental link gives each procedure one jump-table entry. Nothing stores either address.
        if reach.get(address) != [(entry, 0xe9)] or pointed & {address, entry}:
            raise ValueError('The secondary test at 0x%08x does not have its one jump-table entry' % address)
        if reach.get(entry, []) != [(caller, 0xe8) for caller in callers]:
            raise ValueError('The calls that reach the secondary test at 0x%08x changed' % address)


def strip_storage(line, fresh, base):
    """Who defines the reverse strip in the normal link, who already names it, and what the family adds."""
    defined, named = {}, []
    for path in line.objects:
        if not path.lower().endswith('.obj'):
            continue
        stem = PureWindowsPath(path).name.lower()
        for symbol in Obj(DECOMP / path).symbols:
            if symbol.name not in (REVERSE, FORWARD) or symbol.storage != EXTERNAL:
                continue
            if symbol.section or symbol.value:
                defined.setdefault(symbol.name, []).append((stem, symbol.section, symbol.value))
            elif symbol.name == REVERSE:
                named.append(stem)
    if defined != {name: [(STRIP_OWNER, 0, STRIP_BYTES)] for name in (REVERSE, FORWARD)}:
        raise ValueError('The strips are not the two communal records of %s: %r' % (STRIP_OWNER, defined))
    # The full object names the strip without defining it, and asks for no storage of its own. The strip is
    # already named without the family: by other normal objects, or by the unit's own code ahead of the cut.
    (with_family, storage), (without, base_storage) = externals(fresh), externals(base)
    others = sorted(set(named) - {OBJECT}) + ([OBJECT + ' without the family'] if REVERSE in without else [])
    if OBJECT not in named or not others:
        raise ValueError('The reverse strip is not named by %s and by other normal objects' % OBJECT)
    added = with_family - without
    if added - {REVERSE} or (REVERSE not in with_family) or without - with_family or storage or base_storage:
        raise ValueError('The family adds something other than one reference to the reverse strip')
    return {'defined_by': STRIP_OWNER, 'bytes': STRIP_BYTES, 'kind': 'communal',
            'already_named_by': others, 'external_names_added': sorted(added), 'storage_added': 0}


def paired(exe, reference, log, control=None):
    result = subprocess.run([str(exe), str(reference)], cwd=exe.parent, capture_output=True, text=True,
                            errors='replace', timeout=600, env=dict(os.environ, __COMPAT_LAYER='RunAsInvoker'))
    text = result.stdout + result.stderr
    log.write_text(text, encoding='utf-8')
    if control is None:
        each = {name: int(count) for count, name in re.findall(r'(\d+) (\w+)[,.]', text.partition('each:')[2])}
        if result.returncode or 'PASS: %d paired' % (2 * sum(CASES.values())) not in text or each != CASES:
            raise ValueError('Paired strip-test verification failed: ' + text)
        return text.strip()
    rows = dict(re.findall(r'^Strip-test mismatch (\w+):((?: \w+=\d+)+)$', text, re.M))
    # Only the reconstruction may disagree; the retail twin beside it is paired by the same run.
    if result.returncode != 2 or set(rows) != {'IsReverseStrip'} or 'hypothesis disagree' not in text:
        raise ValueError('Negative control did not fail by a paired mismatch: ' + text)
    counts = {name: int(count) for name, count in re.findall(r'(\w+)=(\d+)', rows['IsReverseStrip'])}
    expected, by_address = control
    if list(counts) != list(CASES) or any(counts[n] != expected.get(n, 0) for n in CASES if n not in by_address):
        raise ValueError('Negative control failed in unexpected cases: ' + text)
    return {name: count for name, count in counts.items() if count}


def link_probe(obj, driver, exe, out, env):
    args = [str(a) for a in [msvc400() / 'bin/link.exe', '-nologo', '-subsystem:console', '-out:' + str(exe), driver, obj,
                             *(DECOMP / 'build' / (n + '.obj') for n in PROBE_LINK), 'kernel32.lib', 'libcmt.lib']]
    result = run_pinned_link(args, {exe.name: (PROBE_UNRESOLVED, ())}, cwd=out, env=env)
    exe.with_suffix('.link.log').write_text((result.stdout or '') + (result.stderr or ''), encoding='utf-8')


def module_counts(rows):
    counts = collections.Counter()
    for row in rows:
        counts[(PureWindowsPath(row['object']).name.lower(),
                PureWindowsPath(row['library']).name.lower() if row['library'] else '')] += row['counted']
    return counts


def publics(path):
    return dict((name, address) for address, name in
                re.findall(r'^ (\d{4}:[0-9a-f]{8})\s+(\S+)', Path(path).read_text(encoding='latin1'), re.M))


def link_proof(line, fresh, base, out, env, retail_path):
    folder = out / 'link-proof'
    folder.mkdir(exist_ok=True)
    env = dict(env, PATH=str(DECOMP / 'build/linkbin') + os.pathsep + env['PATH'])
    tracer = prepare_tracer(folder, env)
    mine = [p for p in line.objects if PureWindowsPath(p).name.lower() == OBJECT]
    if len(mine) != 1:
        raise ValueError('Expected %s exactly once in the normal link' % OBJECT)
    results = {}
    for label, obj in [('without-strip-test', base), ('with-strip-test', fresh)]:
        inputs = [str(obj) if p == mine[0] else p for p in line.objects]
        control = folder / (label + '-ordinary.exe')
        run([DECOMP / 'build/clock/clock.exe', DECOMP / 'build/linkbin/link.exe', *line.flags,
             '-OUT:' + str(control), *line.libs], DECOMP, dict(env, LINK=subprocess.list2cmdline(inputs)),
            folder / (label + '-ordinary.log'))
        exe, info, modules = trace_link(folder, label, inputs, line.flags, line.libs, tracer, env)
        if exe.read_bytes() != control.read_bytes():
            raise ValueError('Tracing changed the ' + label + ' link')
        results[label] = {'path': str(exe), 'sha256': digest(exe), 'info': info, 'modules': modules}
    before, after = Image(results['without-strip-test']['path']), Image(results['with-strip-test']['path'])
    if after.data != (DECOMP / 'build/ROADRASH.EXE').read_bytes():
        raise ValueError('The independently compiled input does not reproduce the normal EXE')
    # The two links have one size and differ only inside .reloc's four-byte virtual-size field, so every
    # raw section, every other section layout, the directories, the imports and all live fixups are identical.
    pe = struct.unpack_from('<I', before.data, 0x3c)[0]
    opt = struct.unpack_from('<H', before.data, pe + 20)[0]
    field = pe + 24 + opt + 40 * list(before.sections).index('.reloc') + 8
    offsets = {i for i, (a, b) in enumerate(zip(before.data, after.data)) if a != b}
    if len(before.data) != len(after.data) or not offsets or not offsets <= set(range(field, field + 4)):
        raise ValueError('The strip test changes the file size or bytes outside the reservation-size field')
    retail_data = Path(retail_path).read_bytes()
    against_retail = [i for i, (x, y) in enumerate(zip(after.data, retail_data)) if x != y]
    if len(after.data) != len(retail_data) or not set(against_retail) <= set(range(field, field + 4)):
        raise ValueError('The normal EXE differs from retail outside the reservation-size field')
    old_map, new_map = publics(folder / 'without-strip-test.map'), publics(folder / 'with-strip-test.map')
    if PROCEDURE in new_map or old_map != new_map:
        raise ValueError('The strip test survives the link, or moves or adds a public symbol')
    section_rvas = [s.rva for s in after.sections.values()]
    for symbol, address in zip((REVERSE, FORWARD), STRIPS['retail']):
        slot = new_map.get(symbol)
        if not slot or after.base + section_rvas[int(slot[:4], 16) - 1] + int(slot[5:], 16) != address:
            raise ValueError('%s is not at retail 0x%08x' % (symbol, address))
    old = module_counts(results['without-strip-test']['modules'])
    new = module_counts(results['with-strip-test']['modules'])
    changed = {'%s(%s)' % (o, l) if l else o: new[(o, l)] - old[(o, l)]
               for o, l in set(old) | set(new) if new[(o, l)] != old[(o, l)]}
    old_info, new_info = results['without-strip-test']['info'], results['with-strip-test']['info']
    added = new_info['inferred_input_count'] - old_info['inferred_input_count']
    if changed != {OBJECT: 1} or added != 1:
        raise ValueError('Contribution changes are not the one fixup alone: %r, %d' % (changed, added))
    reference_info, _ = relocation_info(Image(retail_path))
    return {'additional_contributions': added, 'by_module': changed,
            'module_before': old[(OBJECT, '')], 'module_after': new[(OBJECT, '')],
            'contributions_before': old_info['inferred_input_count'],
            'contributions_after': new_info['inferred_input_count'],
            'remaining_slots': reference_info['inferred_input_count'] - new_info['inferred_input_count'],
            'reserved_before': old_info['reserved_bytes'], 'reserved_after': new_info['reserved_bytes'],
            'reserved_retail': reference_info['reserved_bytes'], 'live_highlow': new_info['highlow_count'],
            'file_size': len(after.data), 'bytes_differing_from_retail': len(against_retail), 'runs': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/striptest-check')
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
    normal = DECOMP / 'build' / (SOURCE.stem + '.obj')
    protected_paths = [DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                       DECOMP / 'build/debug/ROADRASH.pdb',
                       args.reference, retail_path, SOURCE, normal,
                       DECOMP / 'src/TILEFORK.H', DECOMP / 'src/TILECORE.H', DECOMP / 'src/TRACKREC.H',
                       DECOMP / 'src/common/SEGRINGCOMMON.C', msvc400() / 'bin/c2.exe',
                       *(DECOMP / 'build' / (n + '.obj') for n in PROBE_LINK)]
    protected = {p: digest(p) for p in protected_paths}
    if out == (DECOMP / 'build').resolve() or any(p.resolve().parent == out for p in protected_paths):
        raise ValueError('Output directory overlaps protected inputs')
    env = environment()
    unit = unit_source(SOURCE, out)
    line = link_line()
    strip_identity(args.reference, retail_path)
    secondary_tests(args.reference)

    fresh, control = out / (SOURCE.stem + '.obj'), out / (SOURCE.stem + '-control.obj')
    compile_one(unit, fresh, out, env)
    compile_one(unit, control, out, env)
    if items(fresh) != items(control) or items(fresh) != items(normal):
        raise ValueError('Ordinary compiles do not reproduce the normal %s object' % SOURCE.stem)
    full_items, full_plain = items(fresh)
    # The ledger. VC4 gives the procedure and the retail function beside it the secondary copies' six
    # instruction bytes around a zero address field, and one DIR32 fixup on that field naming the strip.
    for symbol, strip in [(PROCEDURE, REVERSE), (TWIN, FORWARD)]:
        if symbol not in full_items or full_items[symbol][3:] != (test(0), ((2, strip, DIR32),)):
            raise ValueError('%s is no longer the ten-byte test with one fixup' % symbol)
    if full_items[PROCEDURE][:3] != full_items[TWIN][:3]:
        raise ValueError('The procedure is no longer IsForwardStrip with the other strip')

    # Without the family's section every retail function and every other section is unchanged.
    text = unit.read_bytes().decode('ascii').replace('\r\n', '\n')
    if text.count(MARKER) != 1 or text.count(ANCHOR) != 1:
        raise ValueError('Section marker or negative-control anchor changed')
    base_source = out / 'base' / SOURCE.name
    base_source.parent.mkdir(exist_ok=True)
    base_source.write_text(text[:text.index(MARKER)].rstrip('\n') + '\n')
    base = base_source.with_suffix('.obj')
    compile_one(base_source, base, out, env)
    others = {k: v for k, v in full_items.items() if k != PROCEDURE}
    if items(base) != (others, full_plain):
        raise ValueError('The retail functions or data of %s depend on the family' % SOURCE.stem)
    storage = strip_storage(line, fresh, base)

    driver = out / 'STRIPTESTPROBE.obj'
    compile_one(HERE / 'STRIPTESTPROBE.C', driver, out, env)
    exe = out / 'STRIPTESTPROBE.exe'
    link_probe(fresh, driver, exe, out, env)
    summary = paired(exe, args.reference, out / 'paired.log')
    print(summary)
    rejected = {}
    for label, new, expected, by_address in CONTROLS:
        source = out / 'controls' / label / SOURCE.name
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(text.replace(ANCHOR, new))
        obj, control_exe = out / (label + '.obj'), out / (label + '.exe')
        compile_one(source, obj, out, env)
        # The control changes the procedure and nothing else in the object.
        control_items, control_plain = items(obj)
        if control_plain != full_plain or {k: v for k, v in control_items.items() if k != PROCEDURE} != others or \
                control_items[PROCEDURE] == full_items[PROCEDURE]:
            raise ValueError('Negative control does not change the procedure alone: ' + label)
        link_probe(obj, driver, control_exe, out, env)
        rejected[label] = paired(control_exe, args.reference, out / (label + '.paired.log'), (expected, by_address))
    result = {'paired': summary, 'rejected_controls': rejected, 'dir32': 1, 'strip_storage': storage,
              'reference_sha256': REFERENCE_HASH, 'compiler_sha256': C2_HASH}
    print('Both ordinary compiles match the normal object; the procedure has 1 DIR32 fixup.')
    print('The reverse strip:', storage)
    print('Negative controls rejected, with the cases that disagreed:', rejected)
    if args.link_proof:
        result['link_proof'] = link_proof(line, fresh, base, out, env, retail_path)
        print('Isolated link:', {k: v for k, v in result['link_proof'].items() if k != 'runs'})
    if any(digest(p) != value for p, value in protected.items()):
        raise ValueError('A protected input or normal output changed')
    result['normal_outputs_unchanged'] = True
    (out / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
    print('PASS. Normal outputs unchanged. Report:', out / 'result.json')


if __name__ == '__main__':
    main()
