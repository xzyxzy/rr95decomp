"""Verify the reconstructed render pool and quad procedures against the pinned secondary binary.

The reference is mapped only inside the native test process. Its entry point is
never run and no file is opened for writing. Every call the five procedures make
outside themselves is a shared test boundary. Normal build inputs/outputs and
both reference files remain untouched.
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
# Per source file: the comment that opens the family's section, the callees the probe's copy
# points at the shared test substitutes, and each procedure's DIR32 count with the paired kind
# that exercises it.
FAMILY = {
    'DISPCEL': {
        'marker': "// Three 1996 procedures retail's linker read and discarded.",
        'renames': {'BuildSceneRenderList': 'ProbeBuildSceneRenderList'},
        'ledger': {'@MapNodeToQuad@8': 0, '@PushOrderedHorizontalQuadNode@8': 5, '@PushRenderNodeSteps@4': 5}},
    'ROADSURFACE': {
        'marker': "// A 1996 procedure retail's linker read and discarded. EA's anniversary image keeps it beside",
        'renames': {'ReserveRenderPoolSlot': 'ProbeReserveRenderPoolSlot',
                    'GetRenderNodeSource': 'ProbeGetRenderNodeSource',
                    'MapNodeToHorizontalQuad': 'ProbeMapNodeToHorizontalQuad'},
        'ledger': {'@EmitRoadSurfaceBands@4': 7}},
    'ROADEDGE': {
        'marker': "// A 1996 procedure retail's linker read and discarded. EA's anniversary image keeps it among",
        'renames': {'GetRenderNodeSource': 'ProbeGetRenderNodeSource'},
        'ledger': {'@StepRenderNodeCel@4': 0}},
}
# Where the secondary image keeps each one, and the jump-table entry that is its only reference.
SECONDARY = {'@PushOrderedHorizontalQuadNode@8': (0x0046cc90, 0x0040388c),
             '@PushRenderNodeSteps@4': (0x0046d1d0, 0x00401316), '@MapNodeToQuad@8': (0x0046c390, 0x004055fb),
             '@EmitRoadSurfaceBands@4': (0x0044e870, 0x004045de), '@StepRenderNodeCel@4': (0x0041e150, 0x004042eb)}
# The procedure the family leaves out as plausible only. It is as unreferenced as the five.
NOT_RECONSTRUCTED = (0x0046d350, 0x00404e53)
# The incremental link's jump table in the secondary image: where it lies, how many entries it holds and
# how many procedures they reach.
JUMP_TABLE = (0x00401005, 0x00405fd8, 4087, 4072)
# SelectRoadLaneShape's counterpart has no entry. EmitRoadSurfaceBands' calls it directly, at these two sites.
LOCAL_CALLEE = (0x0044eeb0, (0x0044eb19, 0x0044ec1b))
# A call inside one source file that goes through the table all the same, as the call site, the entry and
# the callee: ReserveRenderPoolSlot from EmitFlatColorQuad's counterpart, both DISPCEL's.
SAME_FILE_CALL = (0x0046d463, 0x0040102d, 0x0046c800)
# Calls the secondary image still makes from one source file into another, each as the call site, the
# jump-table entry it goes through and the callee: WorldToScreenCoord from ClipSplitQuadToNearDepth's
# counterpart, FlushRenderPool from RenderGameScreen's and GetRenderNodeSource from EmitRoadSurfaceBands'.
CROSS_FILE_CALLS = [(0x0044ee59, 0x00405326, 0x0045a6a0), (0x0045ad7c, 0x0040436d, 0x0046c7c0),
                    (0x0044eb5b, 0x00405902, 0x0046d380)]
# The image's Rich header: the product id and build of the compiler that built the game's C objects, how
# many of them it counts, and the ids that would mark objects compiled for whole-program optimization.
C_OBJECTS = ((0x0104, 34810), 113)
WHOLE_PROGRAM_IDS = range(0x0106, 0x010f)
# The probe's paired kinds, in the order it runs them.
KINDS = ['@PushOrderedHorizontalQuadNode@8', '@PushRenderNodeSteps@4', '@MapNodeToQuad@8',
         '@EmitRoadSurfaceBands@4', '@StepRenderNodeCel@4']
# The probe enters SelectRoadLaneShape, which shares EmitRoadSurfaceBands' module, through its substitute.
BOUNDARIES = {'@SelectRoadLaneShape@20'}
# Compiled negative controls: (label, source, procedure it must fail in, edits). An edit is the
# original text, its replacement and, when not once, how often the original text occurs.
CONTROLS = [
    ('ordered-quad-flags-only', 'DISPCEL', '@PushOrderedHorizontalQuadNode@8', [
        ('    if (pNode->aCorners[5] < pNode->aCorners[3]) {\n        pNode->bFlipY = 1;\n'
         '        nTemp = pNode->aCorners[2]; pNode->aCorners[2] = pNode->aCorners[4]; pNode->aCorners[4] = nTemp;\n'
         '        nTemp = pNode->aCorners[3]; pNode->aCorners[3] = pNode->aCorners[5]; pNode->aCorners[5] = nTemp;\n'
         '    }\n',
         '    if (pNode->aCorners[5] < pNode->aCorners[3]) pNode->bFlipY = 1;\n')]),
    ('ordered-quad-level-exchange', 'DISPCEL', '@PushOrderedHorizontalQuadNode@8', [
        ('    if (pNode->aCorners[7] < pNode->aCorners[1]) {\n        pNode->bFlipY = 1;\n        nTemp = pNode->aCorners[0];',
         '    if (pNode->aCorners[7] <= pNode->aCorners[1]) {\n        pNode->bFlipY = 1;\n        nTemp = pNode->aCorners[0];')]),
    ('node-steps-short-copy', 'DISPCEL', '@PushRenderNodeSteps@4', [
        ('#define POOL_NODE_STEP_BYTES 36', '#define POOL_NODE_STEP_BYTES 32')]),
    ('node-steps-early-cursor', 'DISPCEL', '@PushRenderNodeSteps@4', [
        ('    memcpy(&pNode->nHdx, &pSource->nHdx, POOL_NODE_STEP_BYTES);\n    g_pRenderPoolFirstEmptySlot = pNode + 1;\n',
         '    memcpy(&pNode->nHdx, &pSource->nHdx, POOL_NODE_STEP_BYTES);\n    g_pRenderPoolFirstEmptySlot = pNode;\n')]),
    ('quad-mapper-width-shift-only', 'DISPCEL', '@MapNodeToQuad@8', [
        ('    nDeltaY += pCorner[2].y - pCorner[3].y;\n    nShiftX += nShiftY;\n    if (nShiftX >= 4) {\n        nShiftX -= 4;',
         '    nDeltaY += pCorner[2].y - pCorner[3].y;\n    if (nShiftX >= 4) {\n        nShiftX -= 4;')]),
    ('road-bands-current-cel-rows', 'ROADSURFACE', '@EmitRoadSurfaceBands@4', [
        ('                pFrame->nBottom = pFrame->nTop + nRows - 1;\n',
         '                pFrame->nBottom = pFrame->nTop + (nSize >> nShift) - 1;\n', 2)]),
    ('road-bands-unshifted-first-rows', 'ROADSURFACE', '@EmitRoadSurfaceBands@4', [
        ('    nSize = nDepthStep;\n', '    nSize = nDepthStep << nShift;\n')]),
    ('road-bands-unmasked-near-row', 'ROADSURFACE', '@EmitRoadSurfaceBands@4', [
        (' + VIEW_HORIZON_Y) & VIEW_GRID_MASK;\n', ' + VIEW_HORIZON_Y);\n')]),
    ('road-bands-forward-rows', 'ROADSURFACE', '@EmitRoadSurfaceBands@4', [
        ('            nRow = nBand ^ nFlip;\n', '            nRow = nBand;\n')]),
    ('road-bands-inclusive-clip', 'ROADSURFACE', '@EmitRoadSurfaceBands@4', [
        ('        if (nDepth < NEAR_CLIP_DEPTH) break;\n', '        if (nDepth <= NEAR_CLIP_DEPTH) break;\n')]),
    ('road-bands-next-view-on-entry', 'ROADSURFACE', '@EmitRoadSurfaceBands@4', [
        ('    int nFlip = 0;\n', '    int nFlip = 0;\n    struct TileView *pNext = pView->apNext[0];\n'),
        ('(pView->apNext[0]->nWorldX - pView->nWorldX)', '(pNext->nWorldX - pView->nWorldX)'),
        ('(pView->apNext[0]->nWorldY - pView->nWorldY)', '(pNext->nWorldY - pView->nWorldY)')]),
    ('cel-step-decode-first', 'ROADEDGE', '@StepRenderNodeCel@4', [
        ('    int nSize = --pNode->nHeight;\n', '    int nSize = pNode->nHeight--;\n')]),
]
# The lane visibility test, the line before it at each of its two sites, and its four comparisons. One
# control per comparison per site lets the corner lie exactly on its limit.
VISIBLE = ('            if ((aCorners[0].x < VIEW_RIGHT_X && aCorners[1].x > 0) ||\n'
           '                (aCorners[3].x < VIEW_RIGHT_X && aCorners[2].x > 0)) {\n')
SITES = [('lane', '        for (nColumn = 0; nColumn < nColumns; ++nColumn) {\n'),
         ('last-lane', '            aCorners[2].x += ROAD_EDGE_OVERDRAW;\n')]
LIMITS = [('corner0-at-right-edge', 'aCorners[0].x < VIEW_RIGHT_X', 'aCorners[0].x <= VIEW_RIGHT_X'),
          ('corner1-at-zero', 'aCorners[1].x > 0', 'aCorners[1].x >= 0'),
          ('corner3-at-right-edge', 'aCorners[3].x < VIEW_RIGHT_X', 'aCorners[3].x <= VIEW_RIGHT_X'),
          ('corner2-at-zero', 'aCorners[2].x > 0', 'aCorners[2].x >= 0')]
CONTROLS += [('road-bands-%s-%s' % (site, limit), 'ROADSURFACE', '@EmitRoadSurfaceBands@4',
              [(lead + VISIBLE, lead + VISIBLE.replace(old, new))])
             for site, lead in SITES for limit, old, new in LIMITS]
# Other ways to write the road bands' projection. The secondary image holds the projection in place, which
# every shape but the call would give it. Each must pass the same paired cases; cl 10 counts them
# differently. They are measured for the README's limits, not built. With a modern compiler, modern_shape.py
# compares what two of them give with the secondary image's own code. An entry is the label, the edits to
# ROADSURFACE.C, the DIR32 count of each procedure the shape changes or adds, and any further callee the
# probe's copy points at its substitute.
SCALE = 'g_anPerspectiveScale[PERSPECTIVE_INDEX(nDepth)]'
LANE_STEP = '        nBottomStep = %s * LANE_UNITS;\n' % SCALE
LOCALS = '    int nWorldX, nWorldY, nBottomX, nBottomY, nBottomRightX;\n'
RIGHT_X = '        nBottomRightX = nBottomX + nBottomStep;\n'
PROJECTION = ('        nBottomX = (nWorldX - g_nRenderCameraX) * %s + VIEW_CENTER_X;\n' + RIGHT_X +
              '        nBottomY = ((g_nRenderCameraY - nWorldY) * %s + VIEW_HORIZON_Y) & VIEW_GRID_MASK;\n')
HEADER = '// EmitRoadSurfaceBands @ 0x0044e870 (anniversary) -- __fastcall(ECX = view).\n'
HELPER = ('static void __fastcall ProjectBandPoint(int nX, int nY, int nDepth, int *pPoint)\n{\n'
          '    pPoint[0] = (nX - g_nRenderCameraX) * %s + VIEW_CENTER_X;\n'
          '    pPoint[1] = (g_nRenderCameraY - nY) * %s + VIEW_HORIZON_Y;\n}\n\n' % (SCALE, SCALE))
THROUGH_POINT = ('        %s(nWorldX, nWorldY, nDepth, (int *)&ptBottom);\n        nBottomX = ptBottom.x;\n' + RIGHT_X +
                 '        nBottomY = ptBottom.y & VIEW_GRID_MASK;\n')
PROJECTION_SHAPES = [
    ('projection-one-lookup',
     [(LOCALS, LOCALS + '    int nScale;\n'),
      (LANE_STEP, '        nScale = %s;\n        nBottomStep = nScale * LANE_UNITS;\n' % SCALE),
      (PROJECTION % (SCALE, SCALE), PROJECTION % ('nScale', 'nScale'))],
     {'@EmitRoadSurfaceBands@4': 7}, {}),
    ('projection-table-pointer',
     [(LOCALS, LOCALS + '    int *pFactor;\n'),
      (PROJECTION % (SCALE, SCALE), '        pFactor = &%s;\n' % SCALE + PROJECTION % ('*pFactor', '*pFactor'))],
     {'@EmitRoadSurfaceBands@4': 8}, {}),
    ('projection-file-local-helper',
     [(HEADER, HELPER + HEADER), (LOCALS, LOCALS + '    POINT ptBottom;\n'),
      (PROJECTION % (SCALE, SCALE), THROUGH_POINT % 'ProjectBandPoint')],
     {'@EmitRoadSurfaceBands@4': 4, '@ProjectBandPoint@16': 4}, {}),
    ('projection-call',
     [(LOCALS, LOCALS + '    POINT ptBottom;\n'),
      (PROJECTION % (SCALE, SCALE), THROUGH_POINT % 'WorldToScreenCoord')],
     {'@EmitRoadSurfaceBands@4': 4}, {'WorldToScreenCoord': 'ProbeWorldToScreenCoord'}),
]


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def source(key):
    return DECOMP / 'src' / (key + '.C')


def secondary_evidence(reference):
    """What the README says of the pinned image that a scan of it can show.

    Every byte offset of the code is read as a possible call or jump, and every dword of the file as a
    possible stored address, so a count of zero does not depend on finding instruction starts.
    """
    image = Image(reference)
    text = image.sections['.text']
    code, start = image.raw('.text'), image.base + text.rva

    def branch(address, opcode):
        at = address - start
        if code[at] != opcode:
            return None
        return (address + 5 + struct.unpack_from('<i', code, at + 1)[0]) & 0xffffffff

    low, high, count, procedures = JUMP_TABLE
    table = {entry: branch(entry, 0xe9) for entry in range(low, high, 5)}
    reached = set(table.values())
    if None in reached or len(table) != count or len(reached) != procedures:
        raise ValueError('The secondary jump table differs')
    # Nothing reaches one of the procedures but its own jump-table entry, and nothing reaches that. No call
    # goes straight to any procedure that has an entry: its own file reaches it through the table too.
    bodies = dict([*SECONDARY.values(), NOT_RECONSTRUCTED])
    entries = set(bodies.values())
    for at in range(len(code) - 4):
        if code[at] in (0xe8, 0xe9):
            target = (start + at + 5 + struct.unpack_from('<i', code, at + 1)[0]) & 0xffffffff
            if target in entries or (target in bodies and start + at != bodies[target]):
                raise ValueError('The secondary image branches to 0x%08x from 0x%08x' % (target, start + at))
            if code[at] == 0xe8 and target in reached:
                raise ValueError('The secondary image calls 0x%08x past its jump-table entry' % target)
    for address, entry in bodies.items():
        if [e for e, target in table.items() if target == address] != [entry]:
            raise ValueError('The jump-table entry of 0x%08x differs' % address)
        for value in (address, entry):
            if struct.pack('<I', value) in image.data:
                raise ValueError('The secondary image stores the address 0x%08x' % value)
    # So a direct call marks a callee local to its file, and EmitRoadSurfaceBands' counterpart makes two.
    callee, sites = LOCAL_CALLEE
    if callee in reached or any(branch(site, 0xe8) != callee for site in sites):
        raise ValueError('The secondary image no longer calls 0x%08x directly' % callee)
    # A call inside one source file goes through the table. So do the calls the image makes from one file
    # into another, and none of its objects was compiled for whole-program optimization, which is what
    # could have expanded such a call in place.
    for site, entry, callee in [SAME_FILE_CALL, *CROSS_FILE_CALLS]:
        if branch(site, 0xe8) != entry or table.get(entry) != callee:
            raise ValueError('The secondary image no longer calls 0x%08x at 0x%08x' % (callee, site))
    # The Rich header before the PE header: after its opening four words, a product and build, then a
    # count, for each tool that supplied objects, every word masked by the key that follows 'Rich'.
    stub = image.data[:struct.unpack_from('<I', image.data, 0x3c)[0]]
    end = stub.find(b'Rich')
    key = struct.unpack_from('<I', stub, end + 4)[0] if end > 0 else 0
    first = stub.find(struct.pack('<I', 0x536e6144 ^ key))
    if end <= 0 or first < 0 or (end - first) % 8:
        raise ValueError('The secondary image has no readable Rich header')
    words = [word ^ key for word, in struct.iter_unpack('<I', stub[first:end])]
    tools = {(tool >> 16, tool & 0xffff): count for tool, count in zip(words[4::2], words[5::2])}
    if tools.get(C_OBJECTS[0]) != C_OBJECTS[1] or any(product in WHOLE_PROGRAM_IDS for product, _ in tools):
        raise ValueError('The secondary image was not built from %d ordinary C objects: %r' % (C_OBJECTS[1], tools))


def items(path, names=None):
    """Non-debug sections keyed by the symbol they define. Relocation targets are named, except the
    compiler's own labels and statics, which are placed by the section that holds them: cl numbers
    them across the whole unit, so a procedure added at the end renames an earlier jump table."""
    obj = Obj(path)
    names = names or {}
    keys, rows, plain = {}, {}, 0
    for index, section in enumerate(obj.sections, 1):
        defined = [s.name for s in obj.symbols if s.section == index and s.storage == EXTERNAL]
        if section.flags & COMDAT and defined:
            keys[index] = names.get(defined[0], defined[0])
        else:
            keys[index] = ('plain', plain)
            plain += not section.name.startswith('.debug')

    def target(number):
        symbol = obj.by_index[number]
        if symbol.section > 0 and symbol.storage != EXTERNAL:
            return ('local', keys[symbol.section], symbol.value)
        return names.get(symbol.name, symbol.name)

    result, loose = {}, []
    for index, section in enumerate(obj.sections, 1):
        if section.name.startswith('.debug'):
            continue
        row = (section.name, section.flags, section.size, section.raw,
               tuple((o, target(i), k) for o, i, k in section.relocations()))
        if isinstance(keys[index], str):
            result[keys[index]] = row
        else:
            loose.append(row)
    return result, loose


def compile_one(path, obj, out, env, defines=()):
    run([msvc400() / 'bin/cl.exe', *FLAGS, *defines, '-I' + str(DECOMP / 'src'),
         '-Fo' + str(obj), '-Fd' + str(out / 'probe.pdb'), path],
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


def probe_defines(key, more=()):
    return ['-D%s=%s' % pair for pair in [*FAMILY[key]['renames'].items(), *more]]


def renamed_back(path, key):
    """The probe object's substitute names, mapped to the callees they stand for."""
    inverse = {new: old for old, new in FAMILY[key]['renames'].items()}
    back = {}
    for symbol in Obj(path).symbols:
        m = re.match(r'^([_@])(\w+?)(@\d+)?$', symbol.name)
        if m and m.group(2) in inverse:
            back[symbol.name] = m.group(1) + inverse[m.group(2)] + (m.group(3) or '')
    return back


def reachable(paths, roots):
    """Every named symbol the family's procedures refer to, following calls into the probe objects'
    own procedures, file-local ones included, but not through the boundaries the probe redirects."""
    objects = [Obj(p) for p in paths]
    homes = {s.name: (obj, s.section) for obj in objects for s in obj.symbols
             if s.section > 0 and s.storage == EXTERNAL and obj.sections[s.section - 1].flags & COMDAT}
    seen, pending, targets = set(), [homes[name] for name in roots], set()
    while pending:
        obj, index = pending.pop()
        if (id(obj), index) in seen:
            continue
        seen.add((id(obj), index))
        for _, number, _ in obj.sections[index - 1].relocations():
            symbol = obj.by_index[number]
            if symbol.section > 0 and symbol.storage != EXTERNAL:
                if symbol.type == 0x20:
                    pending.append((obj, symbol.section))
                continue
            targets.add(symbol.name)
            if symbol.name in homes and symbol.name not in BOUNDARIES:
                pending.append(homes[symbol.name])
    return targets


def link_probe(objects, driver, exe, out, env):
    """The probe objects are whole units, so most of what they refer to is absent. The link is
    forced; nothing the five procedures can reach may be among what it leaves unresolved."""
    result = subprocess.run([str(msvc400() / 'bin/link.exe'), '-nologo', '-subsystem:console', '-force',
                             '-out:' + str(exe), str(driver), *(str(p) for p in objects),
                             'kernel32.lib', 'libcmt.lib'],
                            cwd=out, env=env, capture_output=True, text=True, errors='replace', timeout=180)
    text = result.stdout + result.stderr
    exe.with_suffix('.link.log').write_text(text, encoding='utf-8')
    unresolved = set(re.findall(r'unresolved external symbol (\S+)', text))
    absent = set()
    for path in objects:
        obj = Obj(path)
        absent |= {s.name for s in obj.symbols if s.section == 0 and s.storage == EXTERNAL and not s.value}
    if result.returncode or not exe.is_file() or not unresolved <= absent or 'already defined' in text:
        raise ValueError('Forced probe link failed or the driver itself has unresolved symbols: ' + text)
    reached = reachable(objects, KINDS)
    if reached & unresolved:
        raise ValueError('A family procedure reaches an unresolved symbol: ' + ', '.join(sorted(reached & unresolved)))
    return unresolved, reached


def paired(exe, reference, log, env, reject=None):
    result = subprocess.run([str(exe), str(reference)], cwd=exe.parent, env=env,
                            capture_output=True, text=True, errors='replace', timeout=900)
    text = result.stdout + result.stderr
    log.write_text(text, encoding='utf-8')
    if reject is not None:
        m = re.search(r'Render pool mismatch kind=(\d+)', text)
        if not result.returncode or not m or int(m.group(1)) != reject:
            raise ValueError('Negative control did not fail by a paired mismatch in its own procedure: ' + text)
    elif result.returncode or not re.search(r'PASS: \d+ paired', text):
        raise ValueError('Paired render pool verification failed: ' + text)
    return text.strip()


def module_counts(rows):
    counts = collections.Counter()
    for row in rows:
        counts[(PureWindowsPath(row['object']).name.lower(),
                PureWindowsPath(row['library']).name.lower() if row['library'] else '')] += row['counted']
    return counts


def publics(path):
    return dict((name, address) for address, name in
                re.findall(r'^ (\d{4}:[0-9a-f]{8})\s+(\S+)', Path(path).read_text(encoding='latin1'), re.M))


def link_proof(fresh, base, out, env, retail_path):
    folder = out / 'link-proof'
    folder.mkdir(exist_ok=True)
    env = dict(env, PATH=str(DECOMP / 'build/linkbin') + os.pathsep + env['PATH'])
    tracer = prepare_tracer(folder, env)
    line = link_line()
    stems = {key.lower(): key for key in FAMILY}
    for stem in stems:
        if sum(PureWindowsPath(p).stem.lower() == stem for p in line.objects) != 1:
            raise ValueError('Expected %s exactly once in the normal link' % stems[stem])
    results = {}
    for label, table in [('without-family', base), ('with-family', fresh)]:
        inputs = [str(table[stems[PureWindowsPath(p).stem.lower()]])
                  if PureWindowsPath(p).stem.lower() in stems else p for p in line.objects]
        control = folder / (label + '-ordinary.exe')
        run([DECOMP / 'build/clock/clock.exe', DECOMP / 'build/linkbin/link.exe', *line.flags,
             '-OUT:' + str(control), *line.libs], DECOMP, dict(env, LINK=subprocess.list2cmdline(inputs)),
            folder / (label + '-ordinary.log'))
        exe, info, modules = trace_link(folder, label, inputs, line.flags, line.libs, tracer, env)
        if exe.read_bytes() != control.read_bytes():
            raise ValueError('Tracing changed the ' + label + ' link')
        results[label] = {'path': str(exe), 'sha256': digest(exe), 'info': info, 'modules': modules}
    before, after = Image(results['without-family']['path']), Image(results['with-family']['path'])
    if after.data != (DECOMP / 'build/ROADRASH.EXE').read_bytes():
        raise ValueError('The independently compiled family inputs do not reproduce the normal EXE')
    if before.directories != after.directories or before.fixups() != after.fixups():
        raise ValueError('The family changes directories or live fixups')
    if before.imports() != after.imports():
        raise ValueError('The family changes the import table')
    grown = len(after.data) - len(before.data)
    if grown not in (0, 512) or any(after.data[len(before.data):]):
        raise ValueError('The family changes the file by more than one zero-filled reservation sector')
    for name in before.sections:
        if name != '.reloc' and (before.raw(name) != after.raw(name) or before.sections[name] != after.sections[name]):
            raise ValueError('Changed live section: ' + name)
    old_reloc, new_reloc = before.raw('.reloc'), after.raw('.reloc')
    if new_reloc[:len(old_reloc)] != old_reloc or any(new_reloc[len(old_reloc):]) or len(new_reloc) - len(old_reloc) != grown:
        raise ValueError('The relocation section changed beyond its zero-filled tail')
    pe = struct.unpack_from('<I', before.data, 0x3c)[0]
    opt = struct.unpack_from('<H', before.data, pe + 20)[0]
    field = pe + 24 + opt + 40 * list(before.sections).index('.reloc') + 8
    allowed = set(range(field, field + 4))
    if grown:
        # A crossed sector also moves .reloc's raw size and the header's initialized-data total.
        allowed |= set(range(field + 8, field + 12)) | set(range(pe + 24 + 8, pe + 24 + 12))
    offsets = {i for i, (x, y) in enumerate(zip(before.data, after.data)) if x != y}
    if not offsets <= allowed:
        raise ValueError('The family changes bytes outside the reservation-size fields')
    retail_data = Path(retail_path).read_bytes()
    against_retail = [i for i, (x, y) in enumerate(zip(after.data, retail_data)) if x != y]
    if len(after.data) != len(retail_data) or not set(against_retail) <= set(range(field, field + 4)):
        raise ValueError('The normal EXE differs from retail outside the reservation-size field')
    old_map, new_map = publics(folder / 'without-family.map'), publics(folder / 'with-family.map')
    survivors = sorted(set(new_map) & set(SECONDARY))
    if survivors:
        raise ValueError('Family procedures survived the link: ' + ', '.join(survivors))
    if old_map != new_map:
        raise ValueError('The family moved or changed a public symbol')
    old = module_counts(results['without-family']['modules'])
    new = module_counts(results['with-family']['modules'])
    changed = {'%s(%s)' % (o, l) if l else o: new[(o, l)] - old[(o, l)]
               for o, l in set(old) | set(new) if new[(o, l)] != old[(o, l)]}
    expected = {key.lower() + '.obj': sum(FAMILY[key]['ledger'].values()) for key in FAMILY
                if sum(FAMILY[key]['ledger'].values())}
    if changed != expected:
        raise ValueError('Contribution changes are not the family ledger: ' + repr(changed))
    old_info, new_info = results['without-family']['info'], results['with-family']['info']
    reference_info, _ = relocation_info(Image(retail_path))
    return {'additional_contributions': new_info['inferred_input_count'] - old_info['inferred_input_count'],
            'by_module': changed,
            'contributions_before': old_info['inferred_input_count'],
            'contributions_after': new_info['inferred_input_count'],
            'remaining_slots': reference_info['inferred_input_count'] - new_info['inferred_input_count'],
            'reserved_before': old_info['reserved_bytes'], 'reserved_after': new_info['reserved_bytes'],
            'file_growth': grown, 'bytes_differing_from_retail': len(against_retail),
            'differences': {name: len(values) for name, values in differences(before, after).items()},
            'normal_reproduced': True, 'runs': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/renderpool-check')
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
    secondary_evidence(args.reference)
    normal = {key: DECOMP / 'build' / (key + '.obj') for key in FAMILY}
    protected_paths = [DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                       DECOMP / 'build/debug/ROADRASH.pdb',
                       args.reference, retail_path, msvc400() / 'bin/c2.exe',
                       *(source(key) for key in FAMILY), *normal.values()]
    protected = {p: digest(p) for p in protected_paths}
    if out == (DECOMP / 'build').resolve() or any(p.resolve().parent == out for p in protected_paths):
        raise ValueError('Output directory overlaps protected inputs')
    env = dict(environment(), __COMPAT_LAYER='RunAsInvoker')
    units = {key: unit_source(source(key), out) for key in FAMILY}

    fresh, base, probes, texts, rows = {}, {}, {}, {}, {}
    for key, family in FAMILY.items():
        fresh[key], control = out / (key + '.obj'), out / (key + '-control.obj')
        compile_one(units[key], fresh[key], out, env)
        compile_one(units[key], control, out, env)
        if items(fresh[key]) != items(control) or items(fresh[key]) != items(normal[key]):
            raise ValueError('Ordinary compiles do not reproduce the normal %s object' % key)
        found = footprint(fresh[key])
        if {n: found[n]['dir32'] for n in family['ledger'] if n in found} != family['ledger']:
            raise ValueError('The documented %s footprint changed: %r' % (key, found))
        rows.update({n: found[n] for n in family['ledger']})

        # The same unit without the family's section: every retail procedure and all its data are unchanged.
        texts[key] = units[key].read_bytes().decode('ascii').replace('\r\n', '\n')
        if texts[key].count(family['marker']) != 1:
            raise ValueError('Family section marker changed in ' + key)
        base_source = out / 'base' / (key + '.C')
        base_source.parent.mkdir(exist_ok=True)
        base_source.write_text(texts[key][:texts[key].index(family['marker'])].rstrip('\n') + '\n')
        base[key] = base_source.parent / (key + '.obj')
        compile_one(base_source, base[key], out, env)
        full_items, full_plain = items(fresh[key])
        base_items, base_plain = items(base[key])
        removed = set(family['ledger'])
        if base_plain != full_plain or not removed <= set(full_items) or \
                base_items != {k: v for k, v in full_items.items() if k not in removed}:
            raise ValueError('Retail procedures or data in %s depend on the family section' % key)

        probes[key] = out / (key + '-probe.obj')
        compile_one(units[key], probes[key], out, env, probe_defines(key))
        if items(probes[key], renamed_back(probes[key], key)) != items(fresh[key]):
            raise ValueError('The %s probe object differs from the normal one beyond its callee names' % key)
    if set(rows) != set(SECONDARY) or set(KINDS) != set(SECONDARY):
        raise ValueError('The ledger does not name the five procedures')

    driver = out / 'RENDERPOOLPROBE.obj'
    compile_one(HERE / 'RENDERPOOLPROBE.C', driver, out, env)
    exe = out / 'RENDERPOOLPROBE.exe'
    unresolved, reached = link_probe(list(probes.values()), driver, exe, out, env)
    summary = paired(exe, args.reference, out / 'paired.log', env)
    print(summary)
    rejected = []
    for label, key, procedure, edits in CONTROLS:
        changed = texts[key]
        for old, new, *count in edits:
            if changed.count(old) != (count[0] if count else 1):
                raise ValueError('Negative-control anchor changed: ' + label)
            changed = changed.replace(old, new)
        control_source = out / 'controls' / label / (key + '.C')
        control_source.parent.mkdir(parents=True, exist_ok=True)
        control_source.write_text(changed)
        obj, control_exe = out / (label + '.obj'), out / (label + '.exe')
        compile_one(control_source, obj, out, env, probe_defines(key))
        link_probe([obj if k == key else probes[k] for k in FAMILY], driver, control_exe, out, env)
        paired(control_exe, args.reference, out / (label + '.paired.log'), env, reject=KINDS.index(procedure))
        rejected.append(label)
    if {control[2] for control in CONTROLS} != set(SECONDARY):
        raise ValueError('A procedure has no negative control')
    shapes, plain = {}, {n: row['dir32'] for n, row in footprint(probes['ROADSURFACE']).items()}
    for label, edits, counts, renames in PROJECTION_SHAPES:
        shaped = texts['ROADSURFACE']
        for old, new in edits:
            if shaped.count(old) != 1:
                raise ValueError('Projection-shape anchor changed: ' + label)
            shaped = shaped.replace(old, new)
        shape_source = out / 'shapes' / label / 'ROADSURFACE.C'
        shape_source.parent.mkdir(parents=True, exist_ok=True)
        shape_source.write_text(shaped)
        obj, shape_exe = out / (label + '.obj'), out / (label + '.exe')
        compile_one(shape_source, obj, out, env, probe_defines('ROADSURFACE', renames.items()))
        if {n: row['dir32'] for n, row in footprint(obj).items()} != dict(plain, **counts):
            raise ValueError('The documented count of a projection shape changed: ' + label)
        link_probe([obj if k == 'ROADSURFACE' else probes[k] for k in FAMILY], driver, shape_exe, out, env)
        if paired(shape_exe, args.reference, out / (label + '.paired.log'), env) != summary:
            raise ValueError('A projection shape did not pass the same paired cases: ' + label)
        shapes[label] = counts
    footprints = {n: dict(rows[n], secondary='0x%08x' % SECONDARY[n][0]) for n in KINDS}
    result = {'paired': summary, 'rejected_controls': rejected, 'projection_shapes': shapes, 'footprint': footprints,
              'family_dir32': sum(r['dir32'] for r in rows.values()),
              'probe_reached': sorted(reached), 'probe_unresolved_unreachable': len(unresolved),
              'reference_sha256': REFERENCE_HASH, 'compiler_sha256': C2_HASH,
              'ordinary_compiles_match_normal_objects': True,
              'retail_procedures_independent_of_family_sections': True,
              'unreferenced_in_secondary_image': True, 'secondary_calls_across_files': True}
    for name in KINDS:
        print('%-36s secondary 0x%08x  %4d bytes  %d DIR32' % (name, SECONDARY[name][0], rows[name]['bytes'], rows[name]['dir32']))
    print('Both ordinary compiles match the normal objects; negative controls rejected:', rejected)
    print('Projection shapes pass the same cases; their DIR32 counts:', shapes)
    if args.modern_cl:
        import modern_shape
        result['modern_compiler'] = modern_shape.check(
            args.modern_cl, args.reference, retail_path, out, env, compile_one, units['ROADSURFACE'],
            {label: out / 'shapes' / label / 'ROADSURFACE.C' for label in modern_shape.CONTRADICTED})
        print('Modern compiler:', result['modern_compiler'])
    else:
        result['modern_compiler'] = None
        print('Skipped the optional modern-compiler comparison: no --modern-cl and no RR95_MODERN_CL.')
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
