"""Verify the two reconstructed racer-update variants against the pinned secondary binary.

The reference is mapped only inside the native test process. Its entry point is
never run and no file is opened for writing. Every callee is a shared test
substitute; the joined object's broadcast entry is redirected only in that
process. Normal build inputs/outputs and both reference files remain untouched.
The two procedures belong to different modules, so each has its own ledger line,
its own negative controls and its own isolated link.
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
from pecoff import COMDAT, EXTERNAL, Image, Obj, differences
from reloc_audit import prepare_tracer, trace_link, relocation_info, run
from toolchain import environment, msvc400, retail

REFERENCE_HASH = '9e40e25737149ab095061b7154797a35495faea97644fafc5a1e616f1400c968'
RETAIL_HASH = '73d7f9744b5b1a9482b3909950cdf3fe34119fe13d023b031e9c6739a60f18a2'
C2_HASH = '820ed4e4930db97bcba646afb88fdb7d1f329631ca8e5b84096c0d6daa82e9a9'
FLAGS = ['-nologo', '-c', '-W3', '-O2', '-G5', '-MT', '-Zi', '-Gy', '-DWIN32', '-D_WINDOWS']
PROBE = HERE / 'RACERVARIANTPROBE.C'
DIRTY_FIXTURE = HERE / 'DIRTYFIXTURE.C'
# One entry per procedure: its retail source file, the line its section starts with, its
# VC4 size and DIR32 ledger, a retail neighbor, the text it shares
# with that function and its negative controls. A section that more of its unit follows names the
# text that follows it ('end') and 'standins': cl 10 numbers the later retail functions' symbols
# after the section's own, so the unit without the section puts this many placeholder prototypes in
# its place, the smallest number that leaves every retail function of the unit unchanged.
PROCEDURES = [
    {'key': 'vertical', 'stem': 'BIKEPHYSICS', 'routine': '@UpdateRacerVerticalBasic@4', 'address': 0x0044bab0,
     'bytes': 927, 'dir32': 5, 'retail': '@UpdateRacerVerticalMotion@4',
     'marker': '// The vertical step without the roadside, previous-sample and lean terms.',
     # RACERSIM's part of the unit follows the section.
     'end': '// These headers contribute', 'overlay_end': '#include <time.h>\n', 'standins': 57,
     # The ejection block, first and last line: the same text in both functions.
     'shared': ('                int anBikeImpulse[3], anRiderImpulse[3];\n',
                '                    ThrowRiderFromBike(((struct Rider *)pRacer)->pBike, pRiderImpulse, pBikeImpulse, '
                'IMPACT_FALL);\n                }\n'),
     'controls': [
         ('ungated-shift',
          '    if (pRacer->nGroundContact) nRise = pRacer->nVerticalSpeed * nStep - nTerrainShift + pRacer->nRise;\n'
          '    else nRise = pRacer->nVerticalSpeed * nStep - pRacer->nStepRise + pRacer->nRise;\n',
          '    nRise = pRacer->nVerticalSpeed * nStep - nTerrainShift + pRacer->nRise;\n'),
         ('previous-rise-landing', 'bLanding = nThreshold < pRacer->nRise - nHeight * 256;',
          'bLanding = nThreshold < pRacer->nPrevRise;'),
         ('exclusive-ejection', 'if (nStep * 0x4600 <= nClearance) {', 'if (nStep * 0x4600 < nClearance) {'),
         ('reloaded-position',
          '    nHeight = GetSurfaceHeightAtOffset((struct RoadTile *)pRacer->pStepToTile, pRacer->nLane, nPosition);\n',
          '    nHeight = GetSurfaceHeightAtOffset((struct RoadTile *)pRacer->pStepToTile, pRacer->nLane, '
          'pRacer->nStepToZ);\n'),
         ('early-step-rise',
          '    nHeight = GetSurfaceHeightAtOffset((struct RoadTile *)pRacer->pStepToTile, pRacer->nLane, nPosition);\n'
          '    nStep = pRacer->nElapsed;\n    pRacer->nHeight = nHeight;\n    nTerrainShift += pRacer->nStepRise;\n',
          '    nTerrainShift += pRacer->nStepRise;\n'
          '    nHeight = GetSurfaceHeightAtOffset((struct RoadTile *)pRacer->pStepToTile, pRacer->nLane, nPosition);\n'
          '    nStep = pRacer->nElapsed;\n    pRacer->nHeight = nHeight;\n'),
     ]},
    {'key': 'sync', 'stem': 'RACEREPLICATION', 'routine': '@SyncRacerPositionBasic@4', 'address': 0x00452420,
     'bytes': 322, 'dir32': 5, 'retail': '@SyncRacerPosition@4',
     'marker': '// The position publisher without the frame stamp or the handover bit.',
     # FRAMEPUBLISH's part of the unit follows the section.
     'end': '// SetWeaponHandoverPending @ 0x0043c960 -- __fastcall(ECX = racer index, DL = flag).\n', 'standins': 13,
     # The whole function: the retail function's text under the new name, less these two pieces.
     'derived': ('void __fastcall SyncRacerPosition(struct Entity *pEntity)\n',
                 'void __fastcall SyncRacerPositionBasic(struct Entity *pEntity)\n',
                 ['        pPacket->dwFrame = g_dwFrameCounter;\n',
                  '        if (GetWeaponHandoverPending(pBike->bSlot)) {\n'
                  '            pPacket->bHandoverPending = 1;\n'
                  '            SetWeaponHandoverPending(pBike->bSlot, 0);\n'
                  '        } else pPacket->bHandoverPending = 0;\n']),
     'controls': [
         ('frame-stamp', '        pPacket->bTag = *(BYTE *)&nTag;\n',
          '        pPacket->bTag = *(BYTE *)&nTag;\n        pPacket->dwFrame = g_dwFrameCounter;\n'),
         ('late-mount-store',
          '        g_abNetBikeMountState[pBike->bSlot] = (BYTE)pBike->nMountState;\n        pPacket->nPosition = pEntity->nZ;\n',
          '        pPacket->nPosition = pEntity->nZ;\n        g_abNetBikeMountState[pBike->bSlot] = (BYTE)pBike->nMountState;\n'),
         ('inclusive-lean-clamp',
          '        nAngle = pEntity->nLean;\n        pPacket->bLean = nAngle > ANGLE_FULL_TURN - ANGLE_BYTE_STEP',
          '        nAngle = pEntity->nLean;\n        pPacket->bLean = nAngle >= ANGLE_FULL_TURN - ANGLE_BYTE_STEP'),
         ('entity-tile', '        if (pBike->pTile) {\n', '        if (pEntity->pTile) {\n'),
         ('unsigned-mount-slot', 'g_abNetBikeMountState[pBike->bSlot] =', 'g_abNetBikeMountState[(BYTE)pBike->bSlot] ='),
     ]},
]
# The probe links whole owners, so it links to generated fail-fast stubs for what their other procedures name
# (tests/forcedlink.py). Each negative control replaces one owner's object with a copy of the same unit.
FORCED_LINKS = {name: ((
    # What BIKEPHYSICS' simulation, steering and frame-selection procedures name, never called by the probe.
    '@ComputeRacerViewAngles@12', '@ComputeVectorAngle@8', '@GetSinCosForAngle@12', '@LatchForkBranch@4',
    '@ResolveAnimFrameCel@16', '@SendForkChoice@12',
    '_g_abNetPaceCorrections', '_g_abNetworkRacerOwner',
    '_g_bDemoMode', '_g_nRacerAcceleration',
    # RACEREPLICATION's frame publisher, stage queue and actor packers, never called by the probe.
    '@SendMessageToRider@12', '@SetChallengePair@12', '_SendInWorldMaskSnapshot', '_SendRaceChallenge',
    '_SendRacerOwnerSnapshot', '_UpdateNetworkCounters', '_g_NetSendLock', '_g_aNetRacerStateOut',
    '_g_aNetSentOwnerAssign', '_g_aRaceSyncOutList', '_g_aRaceSyncStateOutBuf', '_g_aSendOwnerRequest',
    '_g_abChallengeRecord', '_g_abNetHazardRecords', '_g_abNetLightRecords', '_g_abNetPaceRecords',
    '_g_abNetQueueDirtyHazards', '_g_abNetQueueDirtyTraffic', '_g_abNetQueueHazard', '_g_abNetQueueLight',
    '_g_abNetQueueTrafficSnapshots', '_g_abNetRecvBikePos', '_g_abNetRecvDamagePackets', '_g_abNetRecvEjection',
    '_g_abNetRecvRiderPos', '_g_abNetRelayDirtyCopState', '_g_abNetRelayDirtyDamage', '_g_abNetRelayDirtyEjection',
    '_g_abNetRelayDirtyInput', '_g_abNetRelayDirtyOwnerAssign', '_g_abNetRelayDirtyRacerStatus',
    '_g_abNetRelayDirtyRemountFlags', '_g_abNetRelayDirtyRiderPos', '_g_abNetRelayDirtyUnusedFlags',
    '_g_abNetSendCopStateBuf', '_g_abNetSendDamage', '_g_abNetSendEjection', '_g_abNetSendInputRecords',
    '_g_abNetSendRemount', '_g_abNetSessionInWorldBuf', '_g_abNetSessionOwnerBuffer', '_g_abNetStageDirtyStateUpdate',
    '_g_abNetStageDirtyTransitions', '_g_abNetStageDirtyUnusedTable', '_g_abNetStageFrames', '_g_abNetTrafficRecords',
    '_g_adwNetStageRecordCounts', '_g_dwNetTrafficPending', '_g_nNetworkTransport',
    # What RACEREPLICATION's network-input procedures name, never called by the probe.
    '@ApplyHazardPacket@4', '@ApplyInWorldMaskSnapshot@4', '@ApplyRacerOwnerSnapshot@4', '@ApplyReceivedRemount@4',
    '@ApplyTrafficLightPacket@4', '@BroadcastNetworkMessage@16', '@BroadcastStateChange@4',
    '@HandleCopReleaseRecord@4', '@HandleOwnerAssign@4', '@HandleOwnerRequest@4', '@HandleRacerStatusRecord@4',
    '@ProcessRaceCommand@8', '@ReceiveTrafficPacket@4', '@SetChallengeState@4', '@TransmitRosterUpdate@4',
    '_ClearCopInWorldBits', '_ClearRosterBuffers', '_InitializeRosterGlobals', '_LockNetworkState',
    '_ReleaseCopRacer', '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_aNetIncomingOwnerAssign',
    '_g_aNetIncomingOwnerRequest', '_g_aNetRecvFork', '_g_aNetRecvRaceCommand', '_g_aNetSendFork',
    '_g_aNetSendRaceCommand', '_g_aNetworkReceivedRacerStatus', '_g_aRaceSyncStateInBuffer',
    '_g_aRaceSyncTransitionsInPerClient', '_g_abFloorLog2', '_g_abLocalPlayer', '_g_abNetRecvCopStatePackets',
    '_g_abNetRecvInput', '_g_abNetRecvRemount', '_g_abNetRelayDamage', '_g_abNetRelayEjections',
    '_g_abNetRelayOwnerAssign', '_g_abNetRelayRacerStatusCopies', '_g_abNetRelayRecentBikePos',
    '_g_abNetRelayRemount', '_g_abNetRelayRiderPos', '_g_abPendingNetRelayFrames', '_g_adwNetRelayRecordCounts',
    '_g_anPredictedRacerState', '_g_dwInputMask', '_g_dwLatencyProbeFrame', '_g_dwNetRemoteFrame',
), (
    # BIKEPHYSICS defines the surface sampler the probe replaces; the probe, linked first, keeps its own.
    '@GetSurfaceHeightAtOffset@12',
)) for name in ['RACERVARIANTPROBE.exe'] + [label + '.exe' for p in PROCEDURES for label, _, _ in p['controls']]}
# What the probe counts on the secondary side, in its enum's order. The cases are seeded, so every figure is exact.
TALLIES = {
    'vertical': {'cases': 41480, 'ground': 18132, 'bounce': 1938, 'settle': 16194, 'skid': 4192, 'rising': 7700,
                 'takeoff': 6648, 'capped': 3128, 'audio': 739, 'bike_throw': 755, 'rider_throw': 196, 'impact': 478,
                 'outcome': 149, 'divide_zero': 557, 'divide_overflow': 20, 'equal_clearance': 2120,
                 'equal_landing': 311, 'equal_bounce': 289, 'equal_takeoff': 459, 'equal_limit': 345,
                 'equal_throw': 240, 'zero_contact': 7364, 'floored_contact': 7094, 'clamp_high': 5828,
                 'clamp_low': 3946, 'ungated': 12276, 'disturbed': 9000, 'disturbed_sample': 3000,
                 'disturbed_throw': 2690, 'disturbed_audio': 3076},
    'sync': {'cases': 12280, 'published': 7710, 'skipped': 2158, 'bike': 2275, 'rider': 5435, 'course': 3586,
             'negative_slot': 1357, 'wrapped_slot': 1402, 'clamped_angle': 3286, 'edge_angle': 506, 'fault': 684,
             'guard_mount': 864, 'guard_position': 864},
}


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def items(path, labels=True):
    """Non-debug sections and relocation bindings, including each private label's location.

    Ordinary repeat compiles also require the same label spelling. Removing or
    changing a later variant renumbers VC4's earlier switch labels; those
    comparisons use the owning external function and exact section offset.
    """
    obj = Obj(path)
    owners = {}
    for symbol in obj.symbols:
        if symbol.section > 0 and symbol.storage == EXTERNAL:
            owners.setdefault(symbol.section, []).append(symbol.name)

    def target(index):
        symbol = obj.by_index[index]
        if symbol.name.startswith('$L') and symbol.storage != EXTERNAL and symbol.section > 0:
            names = owners.get(symbol.section, [])
            if len(names) != 1 or not obj.sections[symbol.section - 1].flags & COMDAT:
                raise ValueError('Private label has no unique COMDAT owner: ' + symbol.name)
            return ('label', names[0], symbol.value, symbol.name if labels else None)
        return symbol.name

    result, plain = {}, []
    for index, section in enumerate(obj.sections, 1):
        if section.name.startswith('.debug'):
            continue
        row = (section.name, section.flags, section.size, section.raw,
               tuple((o, target(i), k) for o, i, k in section.relocations()))
        defined = [s.name for s in obj.symbols if s.section == index and not s.name.startswith('.')]
        if section.flags & COMDAT and defined:
            result[defined[0]] = row
        else:
            plain.append(row)
    return result, plain


def externals(path):
    """The object's external names: those it defines, those it leaves undefined, and its common storage."""
    defined, undefined, common = set(), set(), set()
    for s in Obj(path).symbols:
        if s.storage == EXTERNAL:
            (defined if s.section > 0 else common if s.value else undefined).add(s.name)
    return defined, undefined, common


def check_private_label_bindings(path, out):
    """Exercise the comparison with an innocuous rename and three wrong bindings."""
    original = Obj(path)
    targets = {i for section in original.sections if not section.name.startswith('.debug')
               for _, i, _ in section.relocations()}
    private = next(s for s in original.symbols if s.index in targets and s.name.startswith('$L')
                   and s.storage != EXTERNAL and s.section > 0)
    public = next(s for s in original.symbols if s.index in targets and s.storage == EXTERNAL
                  and s.section == 0)
    owner = next(s for s in original.symbols if s.storage == EXTERNAL and s.section > 0
                 and s.section != private.section and original.sections[s.section - 1].flags & COMDAT)
    control_dir = out / 'binding-controls'
    control_dir.mkdir(exist_ok=True)
    normal = items(path, labels=False)
    result = {}
    for label in ('private-spelling', 'private-offset', 'private-owner', 'external-name'):
        obj = Obj(path)
        target = obj.by_index[private.index]
        if label == 'private-spelling':
            target.name = '$Lrenamed_control'
        elif label == 'private-offset':
            target.value += 1
        elif label == 'private-owner':
            target.section = owner.section
        else:
            obj.by_index[public.index].name += '_wrong_binding'
        altered = control_dir / (label + '.obj')
        obj.write(altered)
        accepted = items(altered, labels=False) == normal
        if accepted != (label == 'private-spelling') or items(altered) == items(path):
            raise ValueError('Relocation-binding control was not distinguished: ' + label)
        result[label] = 'same target; strict spelling differs' if accepted else 'rejected'
    return result


def unit_debug(stem):
    """The debug flag the Makefile compiles a unit with: -Zd where its rule substitutes it for -Zi."""
    text = (DECOMP / 'Makefile').read_text(errors='replace')
    rule = r'^\tcl\.exe \$\(CFLAGS:-Zi=-Zd\) .*src\\' + re.escape(stem) + r'\.C\s*$'
    return '-Zd' if re.search(rule, text, re.M | re.I) else '-Zi'


def compile_one(source, obj, out, env, debug='-Zi'):
    run([msvc400() / 'bin/cl.exe', *(debug if f == '-Zi' else f for f in FLAGS), '-I' + str(DECOMP / 'src'),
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


def function_text(text, signature):
    """One function's text, from its signature line through its closing brace."""
    if text.count(signature) != 1:
        raise ValueError('Expected exactly one ' + signature.strip())
    start = text.index(signature)
    return text[start:text.index('\n}\n', start) + 3]


def check_text(p, head, section):
    """The variant's documented textual relation to the retail function above it in the same file."""
    if 'shared' in p:
        first, last = p['shared']
        if any(part.count(line) != 1 for part in (head, section) for line in (first, last)):
            raise ValueError('%s: the shared block\'s first or last line changed' % p['stem'])
        blocks = [part[part.index(first):part.index(last) + len(last)] for part in (head, section)]
        if blocks[0] != blocks[1]:
            raise ValueError('%s: the variant\'s block is no longer the retail function\'s text' % p['stem'])
    if 'derived' in p:
        old, new, removed = p['derived']
        expected = function_text(head, old).replace(old, new)
        for piece in removed:
            if expected.count(piece) != 1:
                raise ValueError('%s: the retail function no longer holds %r' % (p['stem'], piece))
            expected = expected.replace(piece, '')
        if function_text(section, new) != expected:
            raise ValueError('%s: the variant is no longer the retail function\'s text less the documented pieces' % p['stem'])


def split(p, text):
    """Split at the source marker, or before the overlaid include when the section's trailing include moved
    into a record. #line can stand between that include and the source comment, so their concatenation
    is not a stable anchor. The include stays with the tail just as it did before the move."""
    end_marker = p['overlay_end'] if p.get('overlay_end') and p['overlay_end'] in text else p.get('end')
    if text.count(p['marker']) != 1 or (end_marker and text.count(end_marker) != 1):
        raise ValueError('Section marker changed in ' + p['stem'])
    start = text.index(p['marker'])
    end = text.index(end_marker) if end_marker else len(text)
    if end <= start:
        raise ValueError('The text after the section precedes it in ' + p['stem'])
    return text[:start], text[start:end], text[end:]


def without_section(p, text):
    """The unit without the variant's section: the declarations a later retail function counts stay in step."""
    head, _, tail = split(p, text)
    if not tail:
        return head.rstrip('\n') + '\n'
    return head + ''.join('void RacerVariantStandIn_%d(void);\n' % n for n in range(1, p['standins'] + 1)) + tail


def compile_cut(text, folder, stem, out, env):
    """The unit's text up to the end of the variant's section, compiled under the unit's own file name."""
    source = folder / (stem + '.C')
    source.parent.mkdir(parents=True, exist_ok=True)
    source.write_text(text, newline='\n')
    compile_one(source, source.with_suffix('.obj'), out, env, unit_debug(stem))
    return items(source.with_suffix('.obj'), labels=False)[0]


def link_probe(objects, exe, out, env):
    result = run_pinned_link([str(msvc400() / 'bin/link.exe'), '-nologo', '-subsystem:console', '-out:' + str(exe),
                              *(str(o) for o in objects), 'kernel32.lib', 'libcmt.lib'], FORCED_LINKS, cwd=out, env=env)
    exe.with_suffix('.link.log').write_text((result.stdout or '') + (result.stderr or ''), encoding='utf-8')


def tally_names(prefix):
    """The probe's tally names, read from its own enum so the two files cannot drift."""
    text = PROBE.read_text(encoding='ascii')
    m = re.search(r'enum \{ (%s_CASES,[^}]*?)%s_TALLIES \};' % (prefix, prefix), text)
    return [n.strip()[len(prefix) + 1:].lower() for n in m.group(1).split(',') if n.strip()]


def paired(exe, reference, log, reject=None):
    env = dict(os.environ, __COMPAT_LAYER='RunAsInvoker')
    result = subprocess.run([str(exe), str(reference)], cwd=exe.parent, env=env,
                            capture_output=True, text=True, errors='replace', timeout=600)
    text = result.stdout + result.stderr
    log.write_text(text, encoding='utf-8')
    if reject:
        if not result.returncode or 'Racer-variant mismatch procedure=%s ' % reject not in text:
            raise ValueError('Negative control did not fail by a paired mismatch in its own procedure: ' + text)
        return text.strip()
    m = re.search(r'^PASS: (\d+) paired .*\nvertical:((?: \d+)+)\nsync:((?: \d+)+)$', text, re.M)
    if result.returncode or not m:
        raise ValueError('Paired racer-variant verification failed: ' + text)
    tallies = {}
    for prefix, key, group in (('V', 'vertical', 2), ('S', 'sync', 3)):
        names, values = tally_names(prefix), [int(n) for n in m.group(group).split()]
        if len(names) != len(values):
            raise ValueError('The probe prints a different tally list than its enum names')
        tallies[key] = dict(zip(names, values))
        empty = [n for n, v in tallies[key].items() if not v]
        if empty:
            raise ValueError('Paired cases never reached: %s %s' % (key, ', '.join(empty)))
        if tallies[key] != TALLIES[key]:
            raise ValueError('Paired %s tallies are not the documented ones: %r' % (key, tallies[key]))
    if int(m.group(1)) != tallies['vertical']['cases'] + tallies['sync']['cases']:
        raise ValueError('The case total does not match the two procedures')
    return tallies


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
    stems = {p['stem'].lower(): p for p in PROCEDURES}
    for stem in stems:
        if sum(PureWindowsPath(p).stem.lower() == stem for p in line.objects) != 1:
            raise ValueError('Expected %s exactly once in the normal link' % stem.upper())
    variants = [('without-variants', set())] + [('with-' + p['key'], {p['stem'].lower()}) for p in PROCEDURES] + \
               [('with-variants', set(stems))]
    results = {}
    for label, chosen in variants:
        inputs = []
        for path in line.objects:
            stem = PureWindowsPath(path).stem.lower()
            inputs.append(str((fresh if stem in chosen else base)[stem]) if stem in stems else path)
        control = folder / (label + '-ordinary.exe')
        run([DECOMP / 'build/clock/clock.exe', DECOMP / 'build/linkbin/link.exe', *line.flags,
             '-OUT:' + str(control), *line.libs], DECOMP, dict(env, LINK=subprocess.list2cmdline(inputs)),
            folder / (label + '-ordinary.log'))
        exe, info, modules = trace_link(folder, label, inputs, line.flags, line.libs, tracer, env)
        if exe.read_bytes() != control.read_bytes():
            raise ValueError('Tracing changed the ' + label + ' link')
        results[label] = {'path': str(exe), 'sha256': digest(exe), 'info': info, 'modules': modules}
    before = Image(results['without-variants']['path'])
    pe = struct.unpack_from('<I', before.data, 0x3c)[0]
    opt = struct.unpack_from('<H', before.data, pe + 20)[0]
    field = pe + 24 + opt + 40 * list(before.sections).index('.reloc') + 8
    reference_info, _ = relocation_info(Image(retail_path))
    old_info = results['without-variants']['info']
    old = module_counts(results['without-variants']['modules'])
    routines = {p['routine'] for p in PROCEDURES}
    report = {'without': {'contributions': old_info['inferred_input_count'], 'reserved': old_info['reserved_bytes'],
                          'remaining_slots': reference_info['inferred_input_count'] - old_info['inferred_input_count']}}
    for label, chosen in variants[1:]:
        after = Image(results[label]['path'])
        if len(before.data) != len(after.data) or before.directories != after.directories or before.fixups() != after.fixups():
            raise ValueError(label + ' changes file size, directories or live fixups')
        if before.imports() != after.imports():
            raise ValueError(label + ' changes the import table')
        for name in before.sections:
            if before.raw(name) != after.raw(name):
                raise ValueError('%s changes live section %s' % (label, name))
            if name != '.reloc' and before.sections[name] != after.sections[name]:
                raise ValueError('%s changes the layout of live section %s' % (label, name))
        offsets = {i for i, (a, b) in enumerate(zip(before.data, after.data)) if a != b}
        if not offsets or not offsets <= set(range(field, field + 4)):
            raise ValueError(label + ' does not change the reservation-size field alone')
        live = set(re.findall(r'^ \d{4}:[0-9a-f]{8}\s+(\S+)', (folder / (label + '.map')).read_text(encoding='latin1'), re.M))
        if not {p['retail'] for p in PROCEDURES} <= live:
            raise ValueError(label + ' lost a retail function, or the map was not read')
        if live & routines:
            raise ValueError('%s keeps a variant in the image: %s' % (label, ', '.join(sorted(live & routines))))
        new = module_counts(results[label]['modules'])
        changed = {'%s(%s)' % (o, l) if l else o: new[(o, l)] - old[(o, l)]
                   for o, l in set(old) | set(new) if new[(o, l)] != old[(o, l)]}
        expected = {stem + '.obj': stems[stem]['dir32'] for stem in chosen}
        if changed != expected:
            raise ValueError('%s: contribution changes are not the ledger: %r' % (label, changed))
        new_info = results[label]['info']
        if new_info['inferred_input_count'] - old_info['inferred_input_count'] != sum(expected.values()):
            raise ValueError(label + ': the reservation does not grow by the ledger')
        report[label] = {'additional_contributions': new_info['inferred_input_count'] - old_info['inferred_input_count'],
                         'by_module': changed, 'reserved': new_info['reserved_bytes'],
                         'remaining_slots': reference_info['inferred_input_count'] - new_info['inferred_input_count'],
                         'bytes_changed': sorted(offsets),
                         'differences': {name: len(values) for name, values in differences(before, after).items()}}
    full = Path(results['with-variants']['path']).read_bytes()
    if full != (DECOMP / 'build/ROADRASH.EXE').read_bytes():
        raise ValueError('The independently compiled inputs do not reproduce the normal EXE')
    retail_data = Path(retail_path).read_bytes()
    against_retail = [i for i, (x, y) in enumerate(zip(full, retail_data)) if x != y]
    if len(full) != len(retail_data) or not set(against_retail) <= set(range(field, field + 4)):
        raise ValueError('The normal EXE differs from retail outside the reservation-size field')
    report['normal_reproduced'] = True
    report['bytes_differing_from_retail'] = len(against_retail)
    report['runs'] = results
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/racervariants-check')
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
    sources = {p['key']: DECOMP / 'src' / (p['stem'] + '.C') for p in PROCEDURES}
    normals = {p['key']: DECOMP / 'build' / (p['stem'] + '.obj') for p in PROCEDURES}
    protected_paths = [DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                       DECOMP / 'build/debug/ROADRASH.pdb',
                       args.reference, retail_path, msvc400() / 'bin/c2.exe', PROBE, DIRTY_FIXTURE,
                       *sources.values(), *normals.values()]
    protected = {p: digest(p) for p in protected_paths}
    if out == (DECOMP / 'build').resolve() or any(p.resolve().parent == out for p in protected_paths):
        raise ValueError('Output directory overlaps protected inputs')
    env = environment()
    units = {key: unit_source(path, out) for key, path in sources.items()}

    fresh, base, texts, ledger = {}, {}, {}, {}
    for p in PROCEDURES:
        key, stem, routine = p['key'], p['stem'], p['routine']
        fresh[stem.lower()], control = out / (stem + '.obj'), out / (stem + '-control.obj')
        compile_one(units[key], fresh[stem.lower()], out, env, unit_debug(stem))
        compile_one(units[key], control, out, env, unit_debug(stem))
        full = items(fresh[stem.lower()])
        if full != items(control) or full != items(normals[key]):
            raise ValueError('Ordinary compiles do not reproduce the normal %s object' % stem)
        rows = footprint(fresh[stem.lower()])
        if rows.get(routine) != {'bytes': p['bytes'], 'dir32': p['dir32']} or p['retail'] not in rows:
            raise ValueError('The documented footprint of %s changed: %r' % (routine, rows))
        ledger[routine] = dict(rows[routine], address='0x%08x' % p['address'], module=stem + '.C')

        clean = sources[key].read_bytes().decode('ascii').replace('\r\n', '\n')
        text = units[key].read_bytes().decode('ascii').replace('\r\n', '\n')
        check_text(p, *split(p, clean)[:2])
        split(p, text)
        texts[key] = text
        base_source = out / 'base' / (stem + '.C')
        base_source.parent.mkdir(exist_ok=True)
        base_source.write_text(without_section(p, text), newline='\n')
        base[stem.lower()] = base_source.parent / (stem + '.obj')
        compile_one(base_source, base[stem.lower()], out, env, unit_debug(stem))
        (full_items, full_plain), (base_items, base_plain) = \
            items(fresh[stem.lower()], labels=False), items(base[stem.lower()], labels=False)
        if base_plain != full_plain or base_items != {k: v for k, v in full_items.items() if k != routine} \
                or routine not in full_items:
            raise ValueError('%s: the retail function or the unit\'s data depends on the variant\'s section' % stem)
        (defined, undefined, common), (base_defined, base_undefined, base_common) = \
            externals(fresh[stem.lower()]), externals(base[stem.lower()])
        if defined - base_defined != {routine} or base_defined - defined or undefined != base_undefined \
                or common != base_common:
            raise ValueError('%s: the variant brings a name or storage of its own' % stem)
        print('%s @ 0x%08x (%s): %d VC4 bytes, %d DIR32' % (routine, p['address'], stem + '.C',
                                                             rows[routine]['bytes'], rows[routine]['dir32']))

    bindings = check_private_label_bindings(fresh[next(p['stem'] for p in PROCEDURES if p['key'] == 'sync').lower()], out)
    driver = out / 'RACERVARIANTPROBE.obj'
    compile_one(PROBE, driver, out, env)
    dirty_fixture = out / 'DIRTYFIXTURE.obj'
    compile_one(DIRTY_FIXTURE, dirty_fixture, out, env)
    exe = out / 'RACERVARIANTPROBE.exe'
    link_probe([driver, dirty_fixture, *fresh.values()], exe, out, env)
    tallies = paired(exe, args.reference, out / 'paired.log')
    print('PASS: %d paired cases, %d vertical and %d publisher.' % (
        tallies['vertical']['cases'] + tallies['sync']['cases'], tallies['vertical']['cases'], tallies['sync']['cases']))
    rejected = {}
    for p in PROCEDURES:
        key, stem, marker = p['key'], p['stem'], p['marker']
        head, section, tail = split(p, texts[key])
        rejected[key] = []
        normal_items, normal_plain = items(fresh[stem.lower()], labels=False)
        if tail:
            # A control changes how many symbols the section numbers, so the procedures after it may compile
            # differently; the probe never runs them. Each control's other procedures are compared in the unit
            # cut after the section instead, where everything ahead of the section must stay identical.
            normal_items = compile_cut(head + section, out / 'controls' / 'cut', stem, out, env)
        for label, old, new in p['controls']:
            if section.count(old) != 1:
                raise ValueError('Negative-control anchor changed: ' + label)
            source = out / 'controls' / label / (stem + '.C')
            source.parent.mkdir(parents=True, exist_ok=True)
            source.write_text(head + section.replace(old, new) + tail, newline='\n')
            obj, control_exe = out / (label + '.obj'), out / (label + '.exe')
            compile_one(source, obj, out, env, unit_debug(stem))
            control_items, control_plain = items(obj, labels=False)
            if tail:
                control_items = compile_cut(head + section.replace(old, new), source.parent / 'cut', stem, out, env)
            if control_plain != normal_plain or \
                    {k: v for k, v in control_items.items() if k != p['routine']} != \
                    {k: v for k, v in normal_items.items() if k != p['routine']}:
                raise ValueError('Negative control changed another function or data section: ' + label)
            link_probe([driver, dirty_fixture, obj, *(o for s, o in fresh.items() if s != stem.lower())],
                       control_exe, out, env)
            paired(control_exe, args.reference, out / (label + '.paired.log'), reject=key)
            rejected[key].append(label)
    result = {'paired': tallies, 'rejected_controls': rejected, 'footprint': ledger,
               'family_dir32': sum(p['dir32'] for p in PROCEDURES), 'reference_sha256': REFERENCE_HASH,
               'compiler_sha256': C2_HASH, 'ordinary_compiles_match_normal_objects': True,
               'retail_functions_independent_of_variant_sections': True, 'variants_bring_no_name_or_storage': True,
               'negative_controls_preserve_all_other_sections': True,
               'private_labels_compared_by_owner_and_offset': True,
               'relocation_binding_controls': bindings,
               'rebuilt_broadcast_intercepted_in_probe_process': True}
    print('Both ordinary compiles match the normal objects; negative controls rejected:', rejected)
    if args.link_proof:
        result['link_proof'] = link_proof(fresh, base, out, env, retail_path)
        for label, row in result['link_proof'].items():
            if isinstance(row, dict) and label != 'runs':
                print('Isolated link %s: %s' % (label, row))
        print('Remaining gap with both variants: %d contributions.' % result['link_proof']['with-variants']['remaining_slots'])
    if any(digest(p) != value for p, value in protected.items()):
        raise ValueError('A protected input or normal output changed')
    result['normal_outputs_unchanged'] = True
    (out / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
    print('PASS. Normal outputs unchanged. Report:', out / 'result.json')


if __name__ == '__main__':
    main()
