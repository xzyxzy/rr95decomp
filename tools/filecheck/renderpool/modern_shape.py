"""Optional part of verify.py: this family's source under a modern MSVC, against the pinned secondary image.

VC4 preprocesses each unit, so the modern compiler sees the build's own headers. The one edit is the
anniversary build's own: every perspective lookup shifts the depth as a signed value and clamps the index.
Measured with Visual Studio 2022's 14.41.34120 x86 compiler, cl 19.41.34123. The secondary image's C objects
come from compiler build 34810, a 14.43 toolset, and its options are not recorded. So two exact reproductions
calibrate the compiler used, and the road bands' projection is then compared as an instruction pattern, not
as bytes.
"""
import collections
import os
from pathlib import Path
import re
import struct
import subprocess

from pecoff import STATIC, Image, Obj
from reloc_audit import run
from toolchain import msvc400

DECOMP = Path(__file__).resolve().parents[3]
# The stack cookie stays on: EmitRoadSurface's counterpart has one.
FLAGS = ['/nologo', '/c', '/O2', '/Oy-', '/Gy']
MEASURED = '19.41.34123'
INCLUDE = '#include "RENDERVIEW.H"\n'
CLAMP = '#undef PERSPECTIVE_INDEX\n#define PERSPECTIVE_INDEX(d) (((int)(d) >> 1) < 0x1c00 ? ((int)(d) >> 1) : 0x1bff)\n'
# The secondary image's data that the compared procedures refer to, by this build's symbols.
DATA = {'_g_anPerspectiveScale': 0x00597c90, '_g_anRenderCameraSnapshot': 0x00612820, '_g_nViewWidth': 0x00591c0c,
        '_g_nViewHeight': 0x00591c08, '___security_cookie': 0x005a58c0}
# The table, its entries in the secondary image, and that image's fixups into it by offset: the indexed reads
# from its base and one constant entry. None addresses the last entry, as a merged pair of lookups would.
TABLE = '_g_anPerspectiveScale'
TABLE_ENTRIES = 0x1c00
TABLE_FIXUPS = {0: 30, 0x1a4: 1}
# WorldToScreenCoord with the table indexed in each expression, and through a pointer to the entry as
# LEVELRENDER.C has it: its name, retail's address and bytes, and the secondary copy's.
WORLD_TO_SCREEN = ('@WorldToScreenCoord@16', (0x00443940, 71), (0x0045a6a0, 102))
UNIT = (INCLUDE + '#include "CAMERAFRAME.H"\n\nextern int g_anPerspectiveScale[], g_nViewWidth;\n\n'
        'void __fastcall WorldToScreenCoord(int nX, int nY, DWORD dwDepth, int *pPoint)\n{\n%s}\n')
VALUE = ('    pPoint[0] = (nX - g_nRenderCameraX) * g_anPerspectiveScale[PERSPECTIVE_INDEX(dwDepth)] + VIEW_CENTER_X;\n'
         '    pPoint[1] = (g_nRenderCameraY - nY) * g_anPerspectiveScale[PERSPECTIVE_INDEX(dwDepth)] + VIEW_HORIZON_Y;\n')
POINTER = ('    int *pFactor = &g_anPerspectiveScale[PERSPECTIVE_INDEX(dwDepth)];\n\n'
           '    pPoint[0] = (nX - g_nRenderCameraX) * *pFactor + VIEW_CENTER_X;\n'
           '    pPoint[1] = (g_nRenderCameraY - nY) * *pFactor + VIEW_HORIZON_Y;\n')
# EmitRoadSurface's counterpart, and the road bands' copy.
ROAD_SURFACE = ('@EmitRoadSurface@4', (0x0044f370, 461))
ROAD_BANDS = ('@EmitRoadSurfaceBands@4', (0x0044e870, 1119))
# What cl 19.41 makes of the road bands procedure and of the projection inside it (the copy's is 0x0044e9db
# to 0x0044ea40): its bytes, the table reads, how many of them have their own clamp before them, and whether
# the projected X is stored to the frame before the last read. First the copy's own pattern and the source as
# built, then the two shapes of verify.py's PROJECTION_SHAPES that cl 10 counts as 8: the pointer gives one
# read behind one clamp, the helper one test with a lookup on either arm before the row's.
PATTERN = {'table_reads': 2, 'clamped_reads': 2, 'x_stored_before_y_read': True}
BUILT = dict(PATTERN, bytes=1103)
CONTRADICTED = {
    'projection-table-pointer': {'bytes': 1087, 'table_reads': 1, 'clamped_reads': 1, 'x_stored_before_y_read': False},
    'projection-file-local-helper': {'bytes': 1086, 'table_reads': 3, 'clamped_reads': 0, 'x_stored_before_y_read': True}}
HELPER = '@ProjectBandPoint@16'
CLAMP_TEST = re.compile(r'cmp .+, 0x1c00$')
FRAME_STORE = re.compile(r'mov dword ptr \[ebp - ')


def compiled(obj, name):
    """A procedure's bytes and relocation fields: an absolute field as (symbol, addend), a call's as None."""
    symbol = next((s for s in obj.symbols if s.name == name and s.section > 0), None)
    if symbol is None or symbol.value:
        return None
    section = obj.sections[symbol.section - 1]
    return bytes(section.raw), {o: (obj.by_index[i].name, struct.unpack_from('<I', section.raw, o)[0]) if k == 6 else None
                                for o, i, k in section.relocations()}


class Linked:
    """A linked image and its fixup sites, to compare a compiled procedure with or to read one from."""

    def __init__(self, path):
        self.image = Image(path)
        self.sites = [site + self.image.base for site in sorted(self.image.fixups())[::4]]

    def code(self, start, size):
        at = self.image.offset(start - self.image.base)
        return self.image.data[at:at + size]

    def holds(self, procedure, start, data=None):
        """Byte for byte with every relocation field masked, the absolute fields at the same offsets and, when
        the image's data is named, on the same targets. Call displacements are not compared."""
        if not procedure:
            return False
        ours, fields = procedure
        theirs = bytearray(self.code(start, len(ours)))
        absolute = sorted(o for o, field in fields.items() if field)
        if absolute != [site - start for site in self.sites if start <= site < start + len(ours)]:
            return False
        if data is not None and any(data.get(fields[o][0], -1) + fields[o][1] != struct.unpack_from('<I', theirs, o)[0]
                                    for o in absolute):
            return False
        ours = bytearray(ours)
        for o in fields:
            ours[o:o + 4] = theirs[o:o + 4] = bytes(4)
        return ours == theirs

    def procedure(self, start, size, data):
        """A procedure of the image in compiled()'s form, each absolute field named by the data it points into."""
        code, fields = self.code(start, size), {}
        for site in self.sites:
            if start <= site < start + size:
                target = struct.unpack_from('<I', code, site - start)[0]
                symbol = max((s for s in data if data[s] <= target), key=data.get)
                fields[site - start] = (symbol, target - data[symbol])
        return code, fields


def instructions(procedure):
    """One line per instruction, every absolute field shown as its symbol and addend."""
    import capstone
    code, fields = procedure
    code, marks = bytearray(code), {}
    for number, offset in enumerate(o for o in sorted(fields) if fields[o]):
        symbol, addend = fields[offset]
        struct.pack_into('<I', code, offset, 0x70000000 + number * 0x100)
        marks['0x%x' % (0x70000000 + number * 0x100)] = symbol + ('+0x%x' % addend if addend else '')
    lines = []
    for instruction in capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32).disasm(bytes(code), 0):
        line = ('%s %s' % (instruction.mnemonic, instruction.op_str)).strip()
        lines.append(re.sub(r'0x7[0-9a-f]{7}', lambda m: marks.get(m.group(0), m.group(0)), line))
    return lines


def projection(procedure):
    """The projection inside the road bands procedure: from the view width, or the first clamp, after the lane
    step's table read, through the store that follows the masked row."""
    lines = instructions(procedure)
    reads = [k for k, line in enumerate(lines) if TABLE in line]
    end = next(k for k in range(reads[0], len(lines)) if '0xffffc000' in lines[k]) + 1
    start = next(k for k in range(reads[0] + 1, end) if '_g_nViewWidth' in lines[k] or CLAMP_TEST.match(lines[k]))
    return lines[start:end + 1]


def pattern(fragment):
    reads = [k for k, line in enumerate(fragment) if TABLE in line]
    clamped = sum(any(CLAMP_TEST.match(line) for line in before) and any(line.startswith('cmovl ') for line in before)
                  for before in (fragment[a + 1:b] for a, b in zip([-1, *reads], reads)))
    stored = len(reads) > 1 and any(FRAME_STORE.match(line) for line in fragment[reads[-2] + 1:reads[-1]])
    return {'table_reads': len(reads), 'clamped_reads': clamped, 'x_stored_before_y_read': stored}


def anonymous(fragment):
    """The instructions as a multiset, with register names and frame slots left out."""
    return collections.Counter(re.sub(r'\[ebp - \w+\]', '[slot]', re.sub(r'\be([abcd]x|[sd]i)\b', 'reg', line))
                               for line in fragment)


def check(cl, reference, retail_path, out, env, compile_one, built, shapes):
    if not Path(cl).is_file():
        raise ValueError('The modern compiler is not a file: %s' % cl)
    folder = out / 'modern'
    folder.mkdir(exist_ok=True)
    banner = subprocess.run([str(cl)], capture_output=True, text=True, errors='replace', timeout=180)
    version = (banner.stderr + banner.stdout).strip().splitlines()[0]
    measured = 'measured with cl %s, this is "%s"' % (MEASURED, version)
    secondary, retail = Linked(reference), Linked(retail_path)

    def modern(label, text):
        """The text with the anniversary build's clamp, preprocessed by VC4 and compiled by the modern compiler."""
        if text.count(INCLUDE) != 1:
            raise ValueError('The unit no longer includes RENDERVIEW.H once: ' + label)
        (folder / (label + '.C')).write_text(text.replace(INCLUDE, INCLUDE + CLAMP))
        listing = subprocess.run([str(msvc400() / 'bin/cl.exe'), '-nologo', '-E', '-DWIN32', '-D_WINDOWS',
                                  '-I' + str(DECOMP / 'src'), label + '.C'], cwd=folder, env=env, capture_output=True, timeout=180)
        if listing.returncode:
            raise ValueError('VC4 could not preprocess %s: %s' % (label, listing.stderr.decode('latin1')))
        (folder / (label + '.i.c')).write_bytes(listing.stdout)
        run([cl, *FLAGS, '/Fo' + label + '.obj', label + '.i.c'], folder, os.environ.copy(), folder / (label + '.log'))
        return Obj(folder / (label + '.obj'))

    # Calibration. cl 10 gives retail's WorldToScreenCoord from both bodies, so retail does not tell them apart.
    # The modern compiler gives the secondary copy from the indexed body only, and EmitRoadSurface's counterpart
    # from the source as built.
    name, (retail_start, retail_size), (start, size) = WORLD_TO_SCREEN
    for label, body, expected in (('world-to-screen-value', VALUE, True), ('world-to-screen-pointer', POINTER, False)):
        (folder / (label + '-vc4.C')).write_text(UNIT % body)
        compile_one(folder / (label + '-vc4.C'), folder / (label + '-vc4.obj'), folder, env)
        old = compiled(Obj(folder / (label + '-vc4.obj')), name)
        if not old or len(old[0]) != retail_size or not retail.holds(old, retail_start):
            raise ValueError('cl 10 no longer gives retail\'s WorldToScreenCoord from the body: ' + label)
        new = compiled(modern(label, UNIT % body), name)
        if (bool(new) and len(new[0]) == size and secondary.holds(new, start, DATA)) != expected:
            raise ValueError('The modern compile of %s %s the secondary copy; %s' % (
                label, 'is not' if expected else 'is', measured))
    obj = modern('ROADSURFACE', Path(built).read_bytes().decode('ascii').replace('\r\n', '\n'))
    name, (start, size) = ROAD_SURFACE
    surface = compiled(obj, name)
    if not surface or len(surface[0]) != size or not secondary.holds(surface, start, DATA):
        raise ValueError('The modern compile is not the secondary image\'s EmitRoadSurface; ' + measured)

    # The road bands procedure as built: not the copy's bytes, but its projection.
    name, (start, size) = ROAD_BANDS
    theirs = projection(secondary.procedure(start, size, DATA))
    if pattern(theirs) != PATTERN:
        raise ValueError('The secondary copy\'s projection is not the documented one: %r' % pattern(theirs))
    bands = compiled(obj, name)
    ours = projection(bands)
    missing = anonymous(theirs) - anonymous(ours)
    if dict(pattern(ours), bytes=len(bands[0])) != BUILT or BUILT['bytes'] == size or missing:
        raise ValueError('The source as built no longer gives the documented projection: %d bytes, %r, without %r; %s' % (
            len(bands[0]), pattern(ours), dict(missing), measured))

    # The pointer to the entry and the file-local helper do not give it. The helper would also leave its own
    # body in the image: the modern compiler still emits it, as the bytes of WorldToScreenCoord's copy, and
    # the image holds those bytes once.
    other, objects = {}, {}
    for label, expected in CONTRADICTED.items():
        objects[label] = modern(label, Path(shapes[label]).read_text())
        shaped = compiled(objects[label], name)
        other[label] = dict(pattern(projection(shaped)), bytes=len(shaped[0]))
        if other[label] != expected or {k: other[label][k] for k in PATTERN} == PATTERN:
            raise ValueError('The shape %s gives %r; %s' % (label, other[label], measured))
    with_helper = objects['projection-file-local-helper']
    helper = next((s for s in with_helper.symbols if s.name == HELPER and s.section > 0), None)
    _, _, (start, size) = WORLD_TO_SCREEN
    copy, fields = secondary.procedure(start, size, DATA)
    scan = b''.join(b'.{4}' if k in fields else re.escape(copy[k:k + 1])
                    for k in range(size) if not any(o < k < o + 4 for o in fields))
    copies = len(re.findall(scan, secondary.image.raw('.text'), re.S))
    if not helper or helper.storage != STATIC or not secondary.holds(compiled(with_helper, HELPER), start, DATA) or copies != 1:
        raise ValueError('The helper would no longer leave a second copy of WorldToScreenCoord\'s bytes; ' + measured)
    base = DATA[TABLE]
    targets = (struct.unpack_from('<I', secondary.code(site, 4))[0] for site in secondary.sites)
    into_table = collections.Counter(t - base for t in targets if base <= t < base + 4 * TABLE_ENTRIES)
    if dict(into_table) != TABLE_FIXUPS:
        raise ValueError('The secondary image\'s fixups into the table differ: %r' % dict(into_table))
    return {'compiler': version, 'flags': FLAGS, 'clamp': CLAMP.splitlines()[1],
            'world_to_screen': {'retail_bytes_from_either_body': retail_size, 'secondary_bytes_from_the_indexed_body_only': size},
            'road_surface_bytes_reproduced': ROAD_SURFACE[1][1],
            'road_bands': dict(BUILT, secondary_bytes=ROAD_BANDS[1][1], whole_procedure_match=False,
                               secondary_projection_instructions_present='%d of %d' % (
                                   sum((anonymous(theirs) & anonymous(ours)).values()), len(theirs))),
            'contradicted_shapes': other, 'helper_body_emitted_as_the_secondary_copy': True,
            'copies_of_that_body_in_secondary': copies, 'secondary_fixups_into_table': sum(into_table.values())}
