"""Verify the reconstructed MAF, tile and animation lookups against the pinned secondary binary.

The reference is mapped only inside the native test process. Its entry point is
never run, no file is opened for writing and no procedure on either side is
replaced. Normal build inputs/outputs and both reference files remain untouched.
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
DIR32, REL32 = 6, 20
SOURCES = {'MAF': DECOMP / 'src/MAF.C', 'OBJQUERY': DECOMP / 'src/OBJQUERY.C', 'ANIMLOOK': DECOMP / 'src/ANIMLOOK.C'}
# Each file's section starts at its group comment and runs to the end of the file.
MARKERS = {'MAF': "// Two procedures EA's anniversary image keeps among MAF.C's and retail does not:",
           'OBJQUERY': "// One procedure EA's anniversary image keeps among OBJQUERY.C's and retail does not.",
           'ANIMLOOK': "// Two procedures EA's anniversary image keeps among ANIMLOOK.C's and retail does not."}
LOOKUP = '@GetMafGroupLeafItem@20'
# Every DIR32 fixup of every procedure, by the global it names. Each global is one the file's
# retail procedures already use.
LEDGER = {'MAF': {LOOKUP: ['_g_nMafStreamCount', '_g_adwMafBankLock', '_g_pMafStreamBank'],
                  '@GetMafBankSize@4': ['_g_adwMafBankSize']},
          'OBJQUERY': {'@GetTileEventSpan@8': []},
          'ANIMLOOK': {'@BindTdprFrame@12': ['_g_adwReciprocalTable', '_g_adwReciprocalTable'],
                       '@GetAnimHeadRecord@8': []}}
PROCEDURES = sorted(name for names in LEDGER.values() for name in names)
# Where the secondary image keeps each one, and the jump-table entry that is its only reference.
SECONDARY = {LOOKUP: (0x004659c0, 0x00403eae), '@GetMafBankSize@4': (0x00466090, 0x00402653),
             '@GetTileEventSpan@8': (0x00461ec0, 0x00405a24), '@BindTdprFrame@12': (0x0041c5f0, 0x004035c6),
             '@GetAnimHeadRecord@8': (0x0041c6d0, 0x00403332)}
TOTAL = sum(len(t) for names in LEDGER.values() for t in names.values())
# The evidence for the five-level lookup's calls. Retail's two-, three- and four-level lookups call both
# lock procedures and have the three DIR32 fixups the reconstruction has. Their secondary counterparts,
# given here by address and size, have the lock expanded in place with six relocation sites each, as the
# secondary five-level lookup has in its 170 bytes.
LOCK_CALLS = {'@TryAcquireMafLock@8', '@ReleaseMafLock@4'}
RETAIL_LOOKUPS = {'@GetMafEntry@8': (0x004657c0, 109), '@GetMafLeaf@12': (0x00465850, 136),
                  '@GetMafGroupLeaf@16': (0x00465900, 153)}
SECONDARY_LOOKUP_SITES = dict(RETAIL_LOOKUPS, **{LOOKUP: (SECONDARY[LOOKUP][0], 170)})
# The game's real global owners. COURSETREE now owns
# the config slot; its other functions remain outside the five tested procedures.
PROBE_OWNERS = ['FIXMATH', 'MAFBSS', 'MAFBSS2', 'MAFBSS3', 'MAFCOMMON', 'REJOINEDGECOMMON',
                'COURSETREE', 'COURSETREEBSS', 'GAMEFREE', 'TILEBUILDCOMMON2', 'TILEBUILDCOMMON3']
# Each control names the procedure its paired mismatch must be reported in.
CONTROLS = [
    ('inclusive-item-bound', 'MAF', LOOKUP, 'dwItem < pEntries[-1]', 'dwItem <= pEntries[-1]'),
    ('unreleased-lock', 'MAF', LOOKUP, 'dwResult = pEntries[dwItem];\n                            ReleaseMafLock(pLock);\n',
     'dwResult = pEntries[dwItem];\n'),
    ('unsigned-table-index', 'MAF', LOOKUP, '(int)dwTable >= 0 && ', ''),
    ('unsigned-group-index', 'MAF', LOOKUP, '(int)dwGroup >= 0 && ', ''),
    ('unsigned-leaf-index', 'MAF', LOOKUP, '(int)dwLeaf >= 0 && ', ''),
    ('unsigned-item-index', 'MAF', LOOKUP, '(int)dwItem >= 0 && ', ''),
    ('lock-table-for-sizes', 'MAF', '@GetMafBankSize@4', 'return g_adwMafBankSize[nBank];',
     'return g_adwMafBankLock[nBank];'),
    ('longer-walk', 'OBJQUERY', '@GetTileEventSpan@8', '#define TILE_EVENT_WALK_LIMIT 127',
     '#define TILE_EVENT_WALK_LIMIT 128'),
    ('other-packed-tag', 'ANIMLOOK', '@BindTdprFrame@12', '#define CHUNK_TDPR 0x52504454', '#define CHUNK_TDPR 0x50444154'),
    ('unsigned-record-index', 'ANIMLOOK', '@GetAnimHeadRecord@8', 'if (nIndex < pChunk->nVersion)',
     'if ((DWORD)nIndex < (DWORD)pChunk->nVersion)'),
]
# Other source shapes of the five-level lookup that pass every paired case, with what cl 10 makes of each:
# whether it is the built shape's bytes, its size, and the globals its DIR32 fixups name. Each edit gives
# the number of places it applies to. They are measured for the README's limits, not built.
TRY_LOCK = 'if (TryAcquireMafLock(pLock, MAF_LOCK_HELD) != 1) return 0;'
RELEASE = 'ReleaseMafLock(pLock);'
POINTER = [('    DWORD *pLock;\n', '', 1), ('        pLock = &g_adwMafBankLock[nBank];\n', '', 1)]
COUNT, LOCK, BANK = LEDGER['MAF'][LOOKUP]
ALTERNATIVES = [
    # The lock array named at each call instead of through the pointer local.
    ('lock-named-at-each-call',
     [(TRY_LOCK, 'if (TryAcquireMafLock(&g_adwMafBankLock[nBank], MAF_LOCK_HELD) != 1) return 0;', 1),
      (RELEASE, 'ReleaseMafLock(&g_adwMafBankLock[nBank]);', 6), *POINTER], True, 290, [COUNT, LOCK, BANK]),
    # Without the two tests that cannot fail, a two-bit bank and a six-bit entry never being negative.
    # The secondary's compiler leaves both out.
    ('no-bank-or-entry-sign-test', [('nBank >= 0 && ', '', 1), ('nEntry >= 0 && ', '', 1)],
     False, 272, [COUNT, LOCK, BANK]),
    # The lock taken and released in place, as the secondary body has it, through the pointer local.
    ('lock-in-place-through-pointer',
     [(TRY_LOCK, 'if (*pLock == MAF_LOCK_HELD) return 0;\n        *pLock = MAF_LOCK_HELD;', 1), (RELEASE, '*pLock = 0;', 6)],
     False, 266, [COUNT, LOCK, LOCK, BANK]),
    # The same with the lock array named at each use.
    ('lock-in-place-array-named',
     [(TRY_LOCK, 'if (g_adwMafBankLock[nBank] == MAF_LOCK_HELD) return 0;\n'
                 '        g_adwMafBankLock[nBank] = MAF_LOCK_HELD;', 1),
      (RELEASE, 'g_adwMafBankLock[nBank] = 0;', 6), *POINTER], False, 289, [COUNT, LOCK, BANK] + [LOCK] * 7),
]
# GAMEFREE holds the application state the probe reads, beside teardown, entry and display-setup functions no case calls.
# Every probe link pins their references; the driver's own ReleaseGameResources spy and its unreached
# ComputeVectorAngle are linked ahead of GAMEFREE's and FIXMATH's.
FORCED_LINKS = {
    name: ((
        '@FreeLocalizedStrings@8', '@InitializePixelFormatTable@4', '@LoadChatMessages@4', '@LoadControlSettings@4',
        '@LoadLocalizedString@4', '@LoadLocalizedStrings@12', '@LoadMixerSettings@4', '@PlayVideoClip@12',
        '@ReadAssetHeader@8', '@RestoreBackBuffer@8', '@SetControlFont@4', '@SetNetworkTimeout@4',
        '@StartRaceFromCourseSelect@4', '@StopMusicThread@4', '@SwitchScreen@4', '_DetectKeyboardLayout',
        '_DirectDrawCreate@12', '_FindGameCdRoot', '_HandleRaceTransition', '_InitializePoolArena',
        '_InitializeScreenScratchBuffers', '_LoadLocaleFonts', '_LoadLocaleLibrary', '_LoadUserSaveData',
        '_MainDialogProc@16', '_RashInfoWndProc@16', '_RashRootWndProc@16', '_RegisterMusicThreadMessages',
        '_ReleaseLocaleFonts', '_ReleasePoolArena', '_RunGameLoop', '_SetupRaceEnvironment', '_ShowErrorMessage',
        '_ShutdownRaceState', '_ShutdownSubsystems', '_StartTimerEvent', '_StopTimerEvent', '__imp__CreateFontA@56',
        '__imp__CreateWindowExA@48', '__imp__DestroyWindow@4', '__imp__DialogBoxParamA@20',
        '__imp__DispatchMessageA@4', '__imp__DrawTextA@20', '__imp__EndDialog@8', '__imp__GetDlgItem@8',
        '__imp__GetMessageA@16', '__imp__GetStockObject@4', '__imp__InitCommonControls@0',
        '__imp__IsDlgButtonChecked@8', '__imp__LoadCursorA@8', '__imp__LoadIconA@8', '__imp__MoveWindow@24',
        '__imp__PeekMessageA@20', '__imp__RegCloseKey@4', '__imp__RegEnumKeyExA@32', '__imp__RegEnumValueA@32',
        '__imp__RegOpenKeyExA@20', '__imp__RegQueryValueExA@24', '__imp__RegSetValueExA@24',
        '__imp__RegisterClassA@4', '__imp__SelectObject@8', '__imp__SetBkMode@8', '__imp__SetCursor@4',
        '__imp__SetTextColor@8', '__imp__SetWindowTextA@8', '__imp__ShowCursor@4', '__imp__ShowWindow@8',
        '__imp__SystemParametersInfoA@16', '__imp__TranslateMessage@4', '__imp__UpdateWindow@4', '_g_NetSendLock',
        '_g_RaceStateCritSec', '_g_RaceSyncLock', '_g_aInitialBlankPalette', '_g_abFullBrightPalette',
        '_g_abHalfBrightPalette', '_g_abLocalPlayer', '_g_bChatState', '_g_bMiniDash', '_g_bScreenSaverWasActive',
        '_g_hAudioSyncSemaphore', '_g_nHorizonHeight', '_g_pDirectDraw', '_g_pszLocaleBuffer', '_g_szGamePath',
        '_g_szSaveFilePath',
    ), ('@ComputeVectorAngle@8', '@ReleaseGameResources@4'))
    for name in ['LOOKUPPROBE.exe'] + [row[0] + '.exe' for row in CONTROLS + ALTERNATIVES]
}


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def items(path):
    """Non-debug sections keyed by the symbol they define; relocation targets by name.

    VC4 numbers a switch table's private label from a count that source later in the file
    moves. A private label is named here by the procedure that holds it and its offset there.
    """
    obj = Obj(path)
    owners = {}
    for s in obj.symbols:
        if s.section > 0 and s.storage == EXTERNAL:
            owners.setdefault(s.section, s.name)
    names = {s.index: '$L@%s+%x' % (owners.get(s.section), s.value)
             if s.storage != EXTERNAL and s.name.startswith('$L') else s.name for s in obj.symbols}
    result, plain = {}, []
    for index, section in enumerate(obj.sections, 1):
        if section.name.startswith('.debug'):
            continue
        row = (section.name, section.flags, section.size, section.raw,
               tuple((o, names[i], k) for o, i, k in section.relocations()))
        if section.flags & COMDAT and index in owners:
            result[owners[index]] = row
        else:
            plain.append(row)
    return result, plain


def targets(row, kind):
    return [target for _, target, k in row[4] if k == kind]


def externals(path):
    """The external names an object defines, leaves to the linker as common storage, and leaves undefined."""
    defined, common, undefined = set(), set(), set()
    for s in Obj(path).symbols:
        if s.storage == EXTERNAL:
            (defined if s.section > 0 else common if s.value else undefined).add(s.name)
    return defined, common, undefined


def unreferenced(reference):
    """Nothing in the secondary image reaches a procedure but its own jump-table entry, and nothing reaches that.

    Every byte offset of the code is read as a possible call or jump, and every dword of the file as a
    possible stored address, so a count of zero does not depend on finding instruction starts.
    """
    image = Image(reference)
    text = image.sections['.text']
    code, start = image.raw('.text'), image.base + text.rva
    bodies = {address: entry for address, entry in SECONDARY.values()}
    entries = set(bodies.values())
    for at in range(len(code) - 4):
        if code[at] in (0xe8, 0xe9):
            target = start + at + 5 + struct.unpack_from('<i', code, at + 1)[0]
            if target in entries or (target in bodies and start + at != bodies[target]):
                raise ValueError('The secondary image branches to 0x%08x from 0x%08x' % (target, start + at))
    for address, entry in bodies.items():
        at = image.offset(entry - image.base)
        if image.data[at] != 0xe9 or entry + 5 + struct.unpack_from('<i', image.data, at + 1)[0] != address:
            raise ValueError('The jump-table entry of 0x%08x differs' % address)
        for value in (address, entry):
            if struct.pack('<I', value) in image.data:
                raise ValueError('The secondary image stores the address 0x%08x' % value)


def secondary_sites(reference):
    """The relocation sites inside each secondary lookup."""
    image = Image(reference)
    fixups = image.fixups()
    return {name: len(fixups & set(range(address - image.base, address - image.base + size))) // 4
            for name, (address, size) in SECONDARY_LOOKUP_SITES.items()}


def compile_one(source, obj, out, env):
    run([msvc400() / 'bin/cl.exe', *FLAGS, '-I' + str(DECOMP / 'src'),
         '-Fo' + str(obj), '-Fd' + str(out / 'probe.pdb'), source],
        out, env, obj.with_suffix('.log'))


def link_probe(objects, driver, exe, out, env):
    result = run_pinned_link([str(a) for a in [
        msvc400() / 'bin/link.exe', '-nologo', '-subsystem:console', '-out:' + str(exe),
        driver, *(objects[stem] for stem in SOURCES),
        *(DECOMP / 'build' / (n + '.obj') for n in PROBE_OWNERS),
        'kernel32.lib', 'libcmt.lib']], FORCED_LINKS, cwd=out, env=env)
    exe.with_suffix('.link.log').write_text((result.stdout or '') + (result.stderr or ''), encoding='utf-8')


def paired(exe, reference, log, reject=None):
    """Run the probe. With reject, it must stop at a paired mismatch reported in that procedure."""
    result = subprocess.run([str(exe), str(reference)], cwd=exe.parent,
                            env=dict(os.environ, __COMPAT_LAYER='RunAsInvoker'),
                            capture_output=True, text=True, errors='replace', timeout=600)
    text = result.stdout + result.stderr
    log.write_text(text, encoding='utf-8')
    if reject:
        if result.returncode != 2 or 'Lookup mismatch in %s ' % reject.split('@')[1] not in text:
            raise ValueError('Negative control did not fail by a paired mismatch in %s: %s' % (reject, text))
    elif result.returncode or not re.search(r'PASS: \d+ paired', text):
        raise ValueError('Paired lookup verification failed: ' + text)
    return text.strip()


def module_counts(rows):
    counts = collections.Counter()
    for row in rows:
        counts[(PureWindowsPath(row['object']).name.lower(),
                PureWindowsPath(row['library']).name.lower() if row['library'] else '')] += row['counted']
    return counts


def publics(path):
    """Every public symbol of a link map with its address. The order symbols at one address are listed in is not kept."""
    return dict((name, address) for address, name in
                re.findall(r'^ (\d{4}:[0-9a-f]{8})\s+(\S+)', Path(path).read_text(encoding='latin1'), re.M))


def link_proof(fresh, base, out, env, retail_path):
    folder = out / 'link-proof'
    folder.mkdir(exist_ok=True)
    env = dict(env, PATH=str(DECOMP / 'build/linkbin') + os.pathsep + env['PATH'])
    tracer = prepare_tracer(folder, env)
    line = link_line()
    stems = {stem.lower(): stem for stem in SOURCES}
    for stem in stems:
        if sum(PureWindowsPath(p).stem.lower() == stem for p in line.objects) != 1:
            raise ValueError('Expected %s exactly once in the normal link' % stem.upper())
    results = {}
    for label, objects in [('without-lookups', base), ('with-lookups', fresh)]:
        inputs = [str(objects[stems[PureWindowsPath(p).stem.lower()]])
                  if PureWindowsPath(p).stem.lower() in stems else p for p in line.objects]
        control = folder / (label + '-ordinary.exe')
        run([DECOMP / 'build/clock/clock.exe', DECOMP / 'build/linkbin/link.exe', *line.flags,
             '-OUT:' + str(control), *line.libs], DECOMP, dict(env, LINK=subprocess.list2cmdline(inputs)),
            folder / (label + '-ordinary.log'))
        exe, info, modules = trace_link(folder, label, inputs, line.flags, line.libs, tracer, env)
        if exe.read_bytes() != control.read_bytes():
            raise ValueError('Tracing changed the ' + label + ' link')
        results[label] = {'path': str(exe), 'sha256': digest(exe), 'info': info, 'modules': modules}
    before, after = Image(results['without-lookups']['path']), Image(results['with-lookups']['path'])
    if after.data != (DECOMP / 'build/ROADRASH.EXE').read_bytes():
        raise ValueError('The independently compiled inputs do not reproduce the normal EXE')
    if len(before.data) != len(after.data) or before.directories != after.directories or before.fixups() != after.fixups():
        raise ValueError('The lookups change file size, directories or live fixups')
    if before.imports() != after.imports():
        raise ValueError('The lookups change the import table')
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
        raise ValueError('The lookups change bytes outside the reservation-size field')
    retail_data = Path(retail_path).read_bytes()
    against_retail = [i for i, (x, y) in enumerate(zip(after.data, retail_data)) if x != y]
    if len(after.data) != len(retail_data) or not set(against_retail) <= set(range(field, field + 4)):
        raise ValueError('The normal EXE differs from retail outside the reservation-size field')
    old_map, new_map = publics(folder / 'without-lookups.map'), publics(folder / 'with-lookups.map')
    survivors = sorted(set(new_map) & set(PROCEDURES))
    if survivors:
        raise ValueError('Lookup code survived the link: ' + ', '.join(survivors))
    if old_map != new_map:
        raise ValueError('The lookups moved, added or removed a public symbol')
    old = module_counts(results['without-lookups']['modules'])
    new = module_counts(results['with-lookups']['modules'])
    changed = {'%s(%s)' % (o, l) if l else o: new[(o, l)] - old[(o, l)]
               for o, l in set(old) | set(new) if new[(o, l)] != old[(o, l)]}
    expected = {stem.lower() + '.obj': sum(len(t) for t in names.values())
                for stem, names in LEDGER.items() if any(names.values())}
    if changed != expected:
        raise ValueError('Contribution changes are not the lookup ledger: ' + repr(changed))
    old_info, new_info = results['without-lookups']['info'], results['with-lookups']['info']
    reference_info, _ = relocation_info(Image(retail_path))
    added = new_info['inferred_input_count'] - old_info['inferred_input_count']
    if added != TOTAL:
        raise ValueError('Additional contributions are not the ledger total: %d' % added)
    return {'additional_contributions': added, 'by_module': changed,
            'contributions_before': old_info['inferred_input_count'],
            'contributions_after': new_info['inferred_input_count'],
            'remaining_slots': reference_info['inferred_input_count'] - new_info['inferred_input_count'],
            'reserved_before': old_info['reserved_bytes'], 'reserved_after': new_info['reserved_bytes'],
            'live_fixups': new_info['highlow_count'], 'bytes_differing_from_retail': len(against_retail),
            'differences': {name: len(values) for name, values in differences(before, after).items()},
            'normal_reproduced': True, 'runs': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/maflookups-check')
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
    normal = {stem: DECOMP / 'build' / (stem + '.obj') for stem in SOURCES}
    protected_paths = [DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                       DECOMP / 'build/debug/ROADRASH.pdb',
                       args.reference, retail_path, *SOURCES.values(), *normal.values(),
                       msvc400() / 'bin/c2.exe', *(DECOMP / 'build' / (n + '.obj') for n in PROBE_OWNERS)]
    protected = {p: digest(p) for p in protected_paths}
    if out == (DECOMP / 'build').resolve() or any(p.resolve().parent == out for p in protected_paths):
        raise ValueError('Output directory overlaps protected inputs')
    env = environment()
    if set(SECONDARY) != set(PROCEDURES):
        raise ValueError('Every procedure needs its secondary address')
    unreferenced(args.reference)
    sites = secondary_sites(args.reference)
    if set(sites.values()) != {6}:
        raise ValueError('The secondary lookups do not each have six relocation sites: %r' % sites)

    fresh, base, texts, footprint = {}, {}, {}, {}
    for stem, source in SOURCES.items():
        unit = unit_source(source, out)
        fresh[stem], control = out / (stem + '.obj'), out / (stem + '-control.obj')
        compile_one(unit, fresh[stem], out, env)
        compile_one(unit, control, out, env)
        if items(fresh[stem]) != items(control) or items(fresh[stem]) != items(normal[stem]):
            raise ValueError('Ordinary compiles do not reproduce the normal %s object' % stem)
        full_items, full_plain = items(fresh[stem])
        for name, expected in LEDGER[stem].items():
            if name not in full_items:
                raise ValueError('Missing procedure: ' + name)
            section = full_items[name]
            found = targets(section, DIR32)
            if found != expected:
                raise ValueError('The documented footprint of %s changed: %r' % (name, found))
            footprint[name] = {'object': stem + '.obj', 'secondary': '0x%08x' % SECONDARY[name][0],
                               'bytes': section[2], 'dir32': len(found), 'targets': found}
        if stem == 'MAF':
            for name in [*RETAIL_LOOKUPS, LOOKUP]:
                section = full_items[name]
                if targets(section, DIR32) != LEDGER[stem][LOOKUP] or set(targets(section, REL32)) != LOCK_CALLS:
                    raise ValueError('%s does not call both lock procedures over the same three globals' % name)

        text = unit.read_bytes().decode('ascii').replace('\r\n', '\n')
        if text.count(MARKERS[stem]) != 1:
            raise ValueError('Lookup section marker changed in ' + source.name)
        texts[stem] = text
        base_source = out / 'base' / source.name
        base_source.parent.mkdir(exist_ok=True)
        base_source.write_text(text[:text.index(MARKERS[stem])].rstrip('\n') + '\n')
        base[stem] = base_source.parent / (stem + '.obj')
        compile_one(base_source, base[stem], out, env)
        base_items, base_plain = items(base[stem])
        removed = set(LEDGER[stem])
        if base_plain != full_plain or base_items != {k: v for k, v in full_items.items() if k not in removed}:
            raise ValueError("%s's retail procedures or data depend on the lookup section" % stem)
        full_names, base_names = externals(fresh[stem]), externals(base[stem])
        if full_names[0] - base_names[0] != removed or base_names[0] - full_names[0] or full_names[1:] != base_names[1:]:
            raise ValueError('The lookup section of %s defines storage or names a symbol the rest of the file does not' % stem)

    driver = out / 'LOOKUPPROBE.obj'
    compile_one(HERE / 'LOOKUPPROBE.C', driver, out, env)
    exe = out / 'LOOKUPPROBE.exe'
    link_probe(fresh, driver, exe, out, env)
    summary = paired(exe, args.reference, out / 'paired.log')
    print(summary)
    rejected = []
    for label, stem, procedure, old, new in CONTROLS:
        text = texts[stem]
        start = text.index(MARKERS[stem])
        if text.count(old, start) != 1:
            raise ValueError('Negative-control anchor changed: ' + label)
        source = out / 'controls' / label / SOURCES[stem].name
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(text[:start] + text[start:].replace(old, new))
        obj, control_exe = out / (label + '.obj'), out / (label + '.exe')
        compile_one(source, obj, out, env)
        link_probe(dict(fresh, **{stem: obj}), driver, control_exe, out, env)
        paired(control_exe, args.reference, out / (label + '.paired.log'), reject=procedure)
        rejected.append(label)
    alternatives = {}
    built_items = items(fresh['MAF'])[0]
    for label, edits, same_bytes, size, expected in ALTERNATIVES:
        text = texts['MAF']
        start = text.index(MARKERS['MAF'])
        section = text[start:]
        for old, new, places in edits:
            if section.count(old) != places:
                raise ValueError('Alternative-shape anchor changed: ' + label)
            section = section.replace(old, new)
        source = out / 'alternatives' / label / 'MAF.C'
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(text[:start] + section)
        obj, shape_exe = out / (label + '.obj'), out / (label + '.exe')
        compile_one(source, obj, out, env)
        shaped = items(obj)[0]
        row = shaped[LOOKUP]
        if (row[2], targets(row, DIR32)) != (size, expected) or (row == built_items[LOOKUP]) != same_bytes:
            raise ValueError('The documented measure of an alternative shape changed: ' + label)
        if {k: v for k, v in shaped.items() if k != LOOKUP} != {k: v for k, v in built_items.items() if k != LOOKUP}:
            raise ValueError('An alternative shape changes a procedure other than the lookup: ' + label)
        link_probe(dict(fresh, MAF=obj), driver, shape_exe, out, env)
        if paired(shape_exe, args.reference, out / (label + '.paired.log')) != summary:
            raise ValueError('An alternative shape did not pass the same paired cases: ' + label)
        alternatives[label] = {'bytes': size, 'dir32': len(expected), 'same_bytes_as_built': same_bytes,
                               'family_total': TOTAL - len(LEDGER['MAF'][LOOKUP]) + len(expected)}
    result = {'paired': summary, 'rejected_controls': rejected, 'alternative_shapes': alternatives,
              'footprint': footprint, 'total_dir32': TOTAL, 'secondary_lookup_sites': sites,
              'reference_sha256': REFERENCE_HASH, 'compiler_sha256': C2_HASH,
              'ordinary_compiles_match_normal_objects': True,
              'retail_procedures_independent_of_lookup_sections': True,
              'no_new_storage_or_external_names': True, 'unreferenced_in_secondary_image': True}
    print('Both ordinary compiles match the normal objects; ledger:',
          {name: row['dir32'] for name, row in footprint.items()}, 'total', TOTAL)
    print('Negative controls rejected:', rejected)
    print('Alternative shapes pass the same cases; their bytes, DIR32 fixups and family totals:',
          {label: (row['bytes'], row['dir32'], row['family_total']) for label, row in alternatives.items()})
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
