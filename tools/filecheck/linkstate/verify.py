"""Verify the reconstructed link-state and transfer-progress accessors against the pinned secondary binary.

The reference is mapped only inside the native test process. Its entry point is
never run and no file is opened for writing. The six procedures call nothing in
the secondary image, so there is no boundary to substitute. Normal build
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
sys.path[:0] = [str(FILECHECK), str(DECOMP / 'tools/regmodel')]
from filecheck import link_line
from overlaid import unit_source
from pecoff import COMDAT, EXTERNAL, HIGHLOW, Image, Obj, differences
from reloc_audit import prepare_tracer, trace_link, relocation_info, run
from toolchain import environment, msvc400, retail

REFERENCE_HASH = '9e40e25737149ab095061b7154797a35495faea97644fafc5a1e616f1400c968'
RETAIL_HASH = '73d7f9744b5b1a9482b3909950cdf3fe34119fe13d023b031e9c6739a60f18a2'
C2_HASH = '820ed4e4930db97bcba646afb88fdb7d1f329631ca8e5b84096c0d6daa82e9a9'
FLAGS = ['-nologo', '-c', '-W3', '-O2', '-G5', '-MT', '-Zi', '-Gy', '-DWIN32', '-D_WINDOWS']
DIR32, REL32 = 6, 20

# Per module: the comment that opens the family's section, then each procedure with its secondary
# address and extent, the globals its DIR32 fixups name (with the addend stored at the site) and
# the functions it calls. A module the Makefile compiles with -Zd names that flag.
MODULES = {
    'NETHANDSHAKE': {
        'marker': '// The link-state accessors.',
        'ledger': {
            '_GetLastPeerHelloId': (0x00478c40, 6, [('_g_dwLastPeerHelloId', 0)], []),
            '@SetHelloFrameId@4': (0x00478cb0, 18, [('_g_abHelloFrame', 4), ('_g_adwLinkState', 0)], []),
            '@SetNetworkFlag@4': (0x00478cd0, 12, [('_g_adwLinkState', 0)], []),
            '_IsLinkStateTwo': (0x00478ce0, 13, [('_g_adwLinkState', 0)], []),
        },
    },
    'NETACK': {
        'debug': '-Zd',
        'marker': '// The transfer-progress accessors.',
        'ledger': {
            '@GetReceivedDataSize@4': (0x00475970, 19, [('_g_adwRecvWindowBase', 0)], ['@GetPacketDataOffset@4']),
            '@GetUnconfirmedDataSize@4': (0x00475f10, 57, [('_g_adwSendMsgActive', 0), ('_g_adwSendQueueRings', 12),
                                                           ('_g_adwSendQueueTail', 0), ('_g_adwSendWindowBase', 0)],
                                          ['@GetPacketDataOffset@4']),
        },
    },
}
COUNTS = {name: sum(len(row[2]) for row in module['ledger'].values()) for name, module in MODULES.items()}
# Each global the family uses: its secondary address and where retail holds it.
GLOBALS = {
    '_g_dwLastPeerHelloId': (0x005d51fc, 0x004978f0),
    '_g_abHelloFrame': (0x005d51b0, 0x00497880),
    '_g_adwLinkState': (0x005d5190, 0x004978d0),
    '_g_adwRecvWindowBase': (0x005cefb8, 0x0047e508),
    '_g_adwSendMsgActive': (0x005ce8d8, 0x0047e528),
    '_g_adwSendWindowBase': (0x005cef78, 0x0047a340),
    '_g_adwSendQueueTail': (0x005cfe98, 0x0047e988),
    '_g_adwSendQueueRings': (0x005cf478, 0x00479920),
}
# The retail helpers the family calls: the object that defines each and where retail holds it. The
# secondary build expands a helper in place, so its procedure also carries the helper's fixup sites.
HELPERS = {
    '@ClearNetworkFlag@4': ('NETHANDSHAKE', 0x0043c3e0),
    '@GetPacketDataOffset@4': ('NETACK', 0x00401160),
}
# ClearNetworkFlag's secondary twin, and the one call that reaches it, from ResetClientConnection's twin.
CLEAR_TWIN, CLEAR_CALLER = 0x00478c10, 0x00477355
# Retail objects the accessors and their neighbors need to link; NETHANDSHAKE itself holds ClearNetworkFlag. The
# probe supplies SendNetworkPacket.
PROBE_LINK = ['NETLAYERBSS', 'NETLAYERBSS2', 'NETLAYERBSS3', 'NETLAYERBSS4',
              'NETLAYERBSS5', 'NETLAYERBSS6', 'NETBOOTBSS', 'NETPOLLBSS', 'NETHANDSHAKEBSS']
# Each control: its label, the module it edits, the procedure the paired mismatch must name, and the edit.
CONTROLS = [
    ('own-id-returned', 'NETHANDSHAKE', 'GetLastPeerHelloId', '    return g_dwLastPeerHelloId;\n',
     '    return ((struct HelloFrame *)g_abHelloFrame)->dwId;\n'),
    ('id-pointer-stored', 'NETHANDSHAKE', 'SetHelloFrameId',
     '    ((struct HelloFrame *)g_abHelloFrame)->dwId = *pId;\n',
     '    ((struct HelloFrame *)g_abHelloFrame)->dwId = (DWORD)pId;\n'),
    ('second-client-cleared', 'NETHANDSHAKE', 'SetHelloFrameId', '    g_adwLinkState[0] = 0;\n',
     '    g_adwLinkState[1] = 0;\n'),
    ('state-one-stored', 'NETHANDSHAKE', 'SetHelloFrameId', '    g_adwLinkState[0] = 0;\n',
     '    g_adwLinkState[0] = 1;\n'),
    ('first-client-flagged', 'NETHANDSHAKE', 'SetNetworkFlag',
     'void __fastcall SetNetworkFlag(int nClient)\n{\n    g_adwLinkState[nClient] = 1;\n',
     'void __fastcall SetNetworkFlag(int nClient)\n{\n    g_adwLinkState[0] = 1;\n'),
    ('state-one-tested', 'NETHANDSHAKE', 'IsLinkStateTwo', '    return g_adwLinkState[0] == 2;\n',
     '    return g_adwLinkState[0] == 1;\n'),
    ('send-window-read', 'NETACK', 'GetReceivedDataSize',
     '    return GetPacketDataOffset(g_adwRecvWindowBase[nClient]);\n',
     '    return GetPacketDataOffset(g_adwSendWindowBase[nClient]);\n'),
    ('any-active-value', 'NETACK', 'GetUnconfirmedDataSize',
     '    if (g_adwSendMsgActive[nClient] == 1) {\n        return g_adwSendQueueRings',
     '    if (g_adwSendMsgActive[nClient]) {\n        return g_adwSendQueueRings'),
    ('whole-size-returned', 'NETACK', 'GetUnconfirmedDataSize',
     '].dwSize -\n               GetPacketDataOffset(g_adwSendWindowBase[nClient]);\n', '].dwSize;\n'),
]


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def items(path):
    """Non-debug sections keyed by the symbol they define; relocation targets by name."""
    obj = Obj(path)
    result, plain = {}, []
    for index, section in enumerate(obj.sections, 1):
        if section.name.startswith('.debug'):
            continue
        row = (section.name, section.flags, section.size, section.raw,
               tuple((o, obj.by_index[i].name, k) for o, i, k in section.relocations()))
        defined = [s.name for s in obj.symbols if s.section == index and not s.name.startswith('.')]
        if section.flags & COMDAT and defined:
            result[defined[0]] = row
        else:
            plain.append(row)
    return result, plain


def undefined(path):
    return sorted(s.name for s in Obj(path).symbols if s.storage == EXTERNAL and not s.section and not s.value)


def compile_one(source, obj, out, env, debug='-Zi'):
    run([msvc400() / 'bin/cl.exe', *(debug if f == '-Zi' else f for f in FLAGS), '-I' + str(DECOMP / 'src'),
         '-Fo' + str(obj), '-Fd' + str(out / 'probe.pdb'), source],
        out, env, obj.with_suffix('.log'))


def footprint(row):
    """A procedure's DIR32 targets with their stored addends, and its REL32 targets."""
    _, _, _, raw, relocations = row
    return (sorted((name, struct.unpack_from('<I', raw, o)[0]) for o, name, k in relocations if k == DIR32),
            sorted(name for o, name, k in relocations if k == REL32),
            len(relocations))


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


def secondary_shape(reference):
    """What the pinned image holds at each procedure: its fixup targets as retail symbols, and no way in or out."""
    from capstone import CS_ARCH_X86, CS_MODE_32, Cs
    from capstone.x86 import X86_OP_IMM
    image = Image(reference)
    fixups = sites(image)
    reach, pointed = branches(image), {target(image, s) for s in fixups}
    names = {}
    for symbol, (address, _) in GLOBALS.items():
        names[address] = (symbol, 0)
    names[GLOBALS['_g_abHelloFrame'][0] + 4] = ('_g_abHelloFrame', 4)
    names[GLOBALS['_g_adwSendQueueRings'][0] + 12] = ('_g_adwSendQueueRings', 12)
    # The scan has to see a reference where there is one. ClearNetworkFlag's twin is the one store of zero
    # to the state table; it has one jump-table entry, and that entry has one caller.
    start = image.offset(CLEAR_TWIN - image.base)
    if image.data[start:start + 12] != b'\xc7\x04\x8d' + struct.pack('<II', GLOBALS['_g_adwLinkState'][0], 0) + b'\xc3':
        raise ValueError("ClearNetworkFlag's secondary twin is not the one store of zero")
    entries = reach.get(CLEAR_TWIN, [])
    if len(entries) != 1 or entries[0][1] != 0xe9 or reach.get(entries[0][0]) != [(CLEAR_CALLER, 0xe8)]:
        raise ValueError("The reference scan does not find the caller of ClearNetworkFlag's twin")
    decoder = Cs(CS_ARCH_X86, CS_MODE_32)
    decoder.detail = True
    shape = {}
    for module in MODULES.values():
        for symbol, (address, size, _, _) in module['ledger'].items():
            start = image.offset(address - image.base)
            code = image.data[start:start + size]
            decoded = list(decoder.disasm(code, address))
            if sum(i.size for i in decoded) != size or decoded[-1].mnemonic != 'ret':
                raise ValueError('Secondary procedure at 0x%08x does not decode to its extent' % address)
            for i in decoded:
                if i.mnemonic == 'call' or (i.mnemonic == 'ret' and i.operands):
                    raise ValueError('Secondary procedure at 0x%08x calls out or pops arguments' % address)
                if i.mnemonic.startswith('j'):
                    where = [o.imm for o in i.operands if o.type == X86_OP_IMM]
                    if len(where) != 1 or not address <= where[0] < address + size:
                        raise ValueError('Secondary procedure at 0x%08x jumps out' % address)
            inside = [s for s in fixups if address <= s < address + size]
            if any(target(image, s) not in names for s in inside):
                raise ValueError('Secondary procedure at 0x%08x refers to an unlisted address' % address)
            shape[symbol] = sorted(names[target(image, s)] for s in inside)
            # The incremental link gives the procedure one jump-table entry. Nothing calls, jumps to or
            # stores the address of either.
            entries = reach.get(address, [])
            if len(entries) != 1 or entries[0][1] != 0xe9:
                raise ValueError('Secondary procedure at 0x%08x does not have one jump-table entry' % address)
            if reach.get(entries[0][0]) or pointed & {address, entries[0][0]}:
                raise ValueError('Something in the secondary image refers to the procedure at 0x%08x' % address)
    return shape


def paired(exe, reference, log, reject=None):
    """Run the probe. With reject, it must fail by a paired mismatch in the procedure of that name."""
    result = subprocess.run([str(exe), str(reference)], cwd=exe.parent, capture_output=True, text=True,
                            errors='replace', timeout=600, env=dict(os.environ, __COMPAT_LAYER='RunAsInvoker'))
    text = result.stdout + result.stderr
    log.write_text(text, encoding='utf-8')
    if reject:
        if not result.returncode or 'Link-state mismatch %s ' % reject not in text:
            raise ValueError('Negative control did not fail by a paired mismatch in %s: %s' % (reject, text))
    elif result.returncode or not re.search(r'PASS: \d+ paired', text):
        raise ValueError('Paired link-state verification failed: ' + text)
    return text.strip()


def link_probe(objects, driver, exe, out, env):
    run([msvc400() / 'bin/link.exe', '-nologo', '-subsystem:console', '-out:' + str(exe), driver,
         *(objects[name] for name in MODULES), *(DECOMP / 'build' / (n + '.obj') for n in PROBE_LINK),
         'kernel32.lib', 'libcmt.lib'], out, env, exe.with_suffix('.link.log'))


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
    stems = {name.lower(): name for name in MODULES}
    for stem in stems:
        if sum(PureWindowsPath(p).stem.lower() == stem for p in line.objects) != 1:
            raise ValueError('Expected %s exactly once in the normal link' % stems[stem])
    results = {}
    for label, objects in [('without-accessors', base), ('with-accessors', fresh)]:
        inputs = [str(objects[stems[PureWindowsPath(p).stem.lower()]]) if PureWindowsPath(p).stem.lower() in stems else p
                  for p in line.objects]
        control = folder / (label + '-ordinary.exe')
        run([DECOMP / 'build/clock/clock.exe', DECOMP / 'build/linkbin/link.exe', *line.flags,
             '-OUT:' + str(control), *line.libs], DECOMP, dict(env, LINK=subprocess.list2cmdline(inputs)),
            folder / (label + '-ordinary.log'))
        exe, info, modules = trace_link(folder, label, inputs, line.flags, line.libs, tracer, env)
        if exe.read_bytes() != control.read_bytes():
            raise ValueError('Tracing changed the ' + label + ' link')
        results[label] = {'path': str(exe), 'sha256': digest(exe), 'info': info, 'modules': modules}
    before, after = Image(results['without-accessors']['path']), Image(results['with-accessors']['path'])
    if after.data != (DECOMP / 'build/ROADRASH.EXE').read_bytes():
        raise ValueError('The independently compiled inputs do not reproduce the normal EXE')
    if len(before.data) != len(after.data) or before.directories != after.directories or before.fixups() != after.fixups():
        raise ValueError('The accessors change file size, directories or live fixups')
    if before.imports() != after.imports():
        raise ValueError('The accessors change the import table')
    for name in before.sections:
        if before.raw(name) != after.raw(name):
            raise ValueError('Changed live section: ' + name)
        if name != '.reloc' and before.sections[name] != after.sections[name]:
            raise ValueError('Changed live section layout: ' + name)
    pe = struct.unpack_from('<I', before.data, 0x3c)[0]
    opt = struct.unpack_from('<H', before.data, pe + 20)[0]
    field = pe + 24 + opt + 40 * list(before.sections).index('.reloc') + 8
    offsets = {i for i, (a, b) in enumerate(zip(before.data, after.data)) if a != b}
    if not offsets or not offsets <= set(range(field, field + 4)):
        raise ValueError('The accessors change bytes outside the reservation-size field')
    retail_data = Path(retail_path).read_bytes()
    against_retail = [i for i, (x, y) in enumerate(zip(after.data, retail_data)) if x != y]
    if len(after.data) != len(retail_data) or not set(against_retail) <= set(range(field, field + 4)):
        raise ValueError('The normal EXE differs from retail outside the reservation-size field')
    old_map, new_map = publics(folder / 'without-accessors.map'), publics(folder / 'with-accessors.map')
    procedures = {symbol for module in MODULES.values() for symbol in module['ledger']}
    survivors = sorted(set(new_map) & procedures)
    if survivors:
        raise ValueError('Accessors survived the link: ' + ', '.join(survivors))
    if old_map != new_map:
        raise ValueError('The accessors move or add a public symbol')
    section_rvas = [s.rva for s in after.sections.values()]
    for symbol, (_, address) in [*GLOBALS.items(), *HELPERS.items()]:
        slot = new_map.get(symbol)
        if not slot or after.base + section_rvas[int(slot[:4], 16) - 1] + int(slot[5:], 16) != address:
            raise ValueError('%s is not at retail 0x%08x' % (symbol, address))
    old = module_counts(results['without-accessors']['modules'])
    new = module_counts(results['with-accessors']['modules'])
    changed = {'%s(%s)' % (o, l) if l else o: new[(o, l)] - old[(o, l)]
               for o, l in set(old) | set(new) if new[(o, l)] != old[(o, l)]}
    expected = {name.lower() + '.obj': count for name, count in COUNTS.items()}
    if changed != expected:
        raise ValueError('Contribution changes are not the two ledgers alone: ' + repr(changed))
    old_info, new_info = results['without-accessors']['info'], results['with-accessors']['info']
    reference_info, _ = relocation_info(Image(retail_path))
    added = new_info['inferred_input_count'] - old_info['inferred_input_count']
    if added != sum(COUNTS.values()):
        raise ValueError('The reservation counter did not grow by the ledger total')
    return {'additional_contributions': added, 'by_module': changed,
            'contributions_before': old_info['inferred_input_count'],
            'contributions_after': new_info['inferred_input_count'],
            'remaining_slots': reference_info['inferred_input_count'] - new_info['inferred_input_count'],
            'reserved_before': old_info['reserved_bytes'], 'reserved_after': new_info['reserved_bytes'],
            'file_growth': len(after.data) - len(before.data),
            'bytes_differing_from_retail': len(against_retail),
            'differences': {name: len(values) for name, values in differences(before, after).items()},
            'globals_at_retail_addresses': len(GLOBALS), 'helpers_at_retail_addresses': len(HELPERS),
            'normal_reproduced': True, 'runs': results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/linkstate-check')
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
    sources = {name: DECOMP / 'src' / (name + '.C') for name in MODULES}
    normal = {name: DECOMP / 'build' / (name + '.obj') for name in MODULES}
    protected_paths = [DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                       DECOMP / 'build/debug/ROADRASH.pdb',
                       args.reference, retail_path, *sources.values(), *normal.values(),
                       DECOMP / 'src/NETXMIT.H', DECOMP / 'src/HELLOFRAME.H', msvc400() / 'bin/c2.exe',
                       *(DECOMP / 'build' / (n + '.obj') for n in PROBE_LINK)]
    protected = {p: digest(p) for p in protected_paths}
    if out == (DECOMP / 'build').resolve() or any(p.resolve().parent == out for p in protected_paths):
        raise ValueError('Output directory overlaps protected inputs')
    env = environment()
    units = {name: unit_source(path, out) for name, path in sources.items()}

    # Retail must still refer to every address the family's fixups name.
    retail_image = Image(retail_path)
    retail_targets = {target(retail_image, site) for site in sites(retail_image)}
    shape = secondary_shape(args.reference)
    # What each retail helper holds in the normal build: fixups of its own and no call.
    helpers = {}
    for symbol, (owner, _) in HELPERS.items():
        helpers[symbol], relative, _ = footprint(items(DECOMP / 'build' / (owner + '.obj'))[0][symbol])
        if relative:
            raise ValueError('The retail helper %s calls something' % symbol)
    fresh, base, texts, rows, externals = {}, {}, {}, {}, {}
    for name, module in MODULES.items():
        fresh[name], control = out / (name + '.obj'), out / (name + '-control.obj')
        debug = module.get('debug', '-Zi')
        compile_one(units[name], fresh[name], out, env, debug)
        compile_one(units[name], control, out, env, debug)
        if items(fresh[name]) != items(control) or items(fresh[name]) != items(normal[name]):
            raise ValueError('Ordinary compiles do not reproduce the normal %s object' % name)
        full_items, full_plain = items(fresh[name])
        for symbol, (address, _, globals_, calls) in module['ledger'].items():
            if symbol not in full_items:
                raise ValueError('%s is missing from %s' % (symbol, name))
            direct, relative, total = footprint(full_items[symbol])
            if direct != sorted(globals_) or relative != sorted(calls) or total != len(direct) + len(relative):
                raise ValueError('The documented footprint of %s changed: %r %r' % (symbol, direct, relative))
            # The secondary procedure holds these sites and those of each helper expanded in it.
            expanded = sorted(direct + [site for call in relative for site in helpers[call]])
            if shape[symbol] != expanded:
                raise ValueError('%s and the secondary procedure at 0x%08x name different data: %r / %r'
                                 % (symbol, address, expanded, shape[symbol]))
            for global_, addend in expanded:
                if GLOBALS[global_][1] + addend not in retail_targets:
                    raise ValueError('Retail no longer refers to %s+%d' % (global_, addend))
            rows[symbol] = {'module': name, 'secondary': '0x%08x' % address, 'bytes': full_items[symbol][2],
                            'dir32': len(direct), 'globals': ['%s+%d' % g if g[1] else g[0] for g in direct],
                            'calls': relative, 'secondary_sites': len(expanded)}

        texts[name] = units[name].read_bytes().decode('ascii').replace('\r\n', '\n')
        if texts[name].count(module['marker']) != 1:
            raise ValueError('Section marker changed in ' + name)
        base_source = out / 'base' / (name + '.C')
        base_source.parent.mkdir(exist_ok=True)
        base_source.write_text(texts[name][:texts[name].index(module['marker'])].rstrip('\n') + '\n')
        base[name] = base_source.parent / (name + '.obj')
        compile_one(base_source, base[name], out, env, debug)
        base_items, base_plain = items(base[name])
        removed = set(module['ledger'])
        if base_plain != full_plain or base_items != {k: v for k, v in full_items.items() if k not in removed}:
            raise ValueError('The retail functions or data of %s depend on the family' % name)
        # The one kind of external name the family may add: a retail helper another object defines.
        externals[name] = sorted({call for row in module['ledger'].values() for call in row[3]} - set(full_items))
        if undefined(fresh[name]) != sorted(set(undefined(base[name])) | set(externals[name])):
            raise ValueError('The family adds an external name to %s beyond its retail helpers' % name)

    driver = out / 'LINKSTATEPROBE.obj'
    compile_one(HERE / 'LINKSTATEPROBE.C', driver, out, env)
    exe = out / 'LINKSTATEPROBE.exe'
    link_probe(fresh, driver, exe, out, env)
    summary = paired(exe, args.reference, out / 'paired.log')
    print(summary)
    rejected = []
    for label, name, procedure, old, new in CONTROLS:
        if texts[name].count(old) != 1:
            raise ValueError('Negative-control anchor changed: ' + label)
        source = out / 'controls' / label / (name + '.C')
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(texts[name].replace(old, new))
        obj, control_exe = out / (label + '.obj'), out / (label + '.exe')
        compile_one(source, obj, out, env, MODULES[name].get('debug', '-Zi'))
        link_probe(dict(fresh, **{name: obj}), driver, control_exe, out, env)
        paired(control_exe, args.reference, out / (label + '.paired.log'), reject=procedure)
        rejected.append('%s (%s)' % (label, procedure))
    result = {'paired': summary, 'rejected_controls': rejected, 'footprint': rows, 'dir32_by_module': COUNTS,
              'dir32_total': sum(COUNTS.values()), 'external_helpers_by_module': externals,
              'reference_sha256': REFERENCE_HASH, 'compiler_sha256': C2_HASH,
              'ordinary_compiles_match_normal_objects': True, 'retail_functions_independent_of_the_family': True,
              'secondary_fixups_name_the_same_data': True, 'reference_scan_finds_a_real_caller': True}
    print('Both ordinary compiles match the normal objects; DIR32 by module:', COUNTS)
    print('Negative controls rejected:', rejected)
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
