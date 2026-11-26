"""Verify the DCL encoder reconstruction without masking address operands.

Requires the period VC2 toolchain and the user's two reference executables.
The normal build is never changed. --link-proof additionally substitutes the
candidate object in isolated links of the existing normal game inputs.
"""
import argparse
import copy
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
FILECHECK = HERE.parent
DECOMP = FILECHECK.parents[1]
SOURCE = DECOMP / 'src/IMPLODE.C'
sys.path[:0] = [str(FILECHECK), str(DECOMP / 'tools/regmodel')]
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86_const import X86_INS_CALL, X86_OP_IMM
from overlaid import unit_source
from pecoff import Image, Obj, differences
from twin import sites
from toolchain import environment, retail as configured_retail

RETAIL_HASH = '73d7f9744b5b1a9482b3909950cdf3fe34119fe13d023b031e9c6739a60f18a2'
REFERENCE_HASH = '9e40e25737149ab095061b7154797a35495faea97644fafc5a1e616f1400c968'
C2_HASH = 'f28504956bc659c81853a67cbfaa34dfe6bfcd56a7218c8f3d648f266e0fd8f7'
DIR32, REL32 = 6, 0x14
FUNCTIONS = [
    ('implode', '@implode@24', 0x0040afb0, 400),
    ('WriteCmpData', '@WriteCmpData@4', 0x0040b1b0, 828),
    ('FindRep', '@FindRep@8', 0x0040b5c0, 759),
    ('OutputBits', '@OutputBits@12', 0x0040b980, 126),
    ('CopyImplodeMemory', '@CopyImplodeMemory@12', 0x0040ba20, 49),
    ('FillImplodeMemory', '@FillImplodeMemory@12', 0x0040ba60, 110),
    ('FlushBuf', '@FlushBuf@4', 0x0040baf0, 116),
    ('SortBuffer', '@SortBuffer@12', 0x0040bb90, 196),
]
DATA = [
    ('g_abImplodeDistCodeLengths', 0x005a4828, 64),
    ('g_abImplodeDistCodes', 0x005a4868, 64),
    ('g_abImplodeLengthExtraBits', 0x005a48a8, 16),
    ('g_abImplodeLengthCodeLengths', 0x005a48b8, 16),
    ('g_abImplodeLengthCodes', 0x005a48c8, 16),
    ('g_abImplodeLiteralCodeLengths', 0x005a48d8, 256),
    ('g_awImplodeLiteralCodes', 0x005a49d8, 512),
    ('g_szDclImplodeCopyright', 0x005a4bd8, 193),
]
ADDRESSES = {symbol: address for _, symbol, address, _ in FUNCTIONS}
ADDRESSES.update({'_' + name: address for name, address, _ in DATA})


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def defined(obj, name):
    matches = [symbol for symbol in obj.symbols if symbol.name == name and symbol.section > 0]
    if len(matches) != 1:
        raise ValueError('Expected one defined symbol: ' + name)
    return matches[0]


def image_bytes(image, address, size):
    start = image.offset(address - image.base)
    return image.data[start:start + size]


def byte_differences(a, b):
    return sum(x != y for x, y in zip(a, b)) + abs(len(a) - len(b))


class Comparison:
    def __init__(self, reference, retail):
        if digest(reference) != REFERENCE_HASH or digest(retail) != RETAIL_HASH:
            raise ValueError('A reference executable does not match its pinned SHA-256')
        self.reference = Image(reference)
        self.retail = Image(retail)
        self.absolute_sites = {self.reference.base + site for site in sites(self.reference)}
        self.disasm = Cs(CS_ARCH_X86, CS_MODE_32)
        self.disasm.detail = True

    def function(self, obj, name, symbol, address, size):
        sym = defined(obj, symbol)
        if sym.value != 0:
            raise ValueError('Expected a separate COMDAT section for ' + name)
        section = obj.sections[sym.section - 1]
        expected = image_bytes(self.reference, address, size)
        resolved = bytearray(section.raw)
        expected_sites = {
            DIR32: sorted(site - address for site in self.absolute_sites if address <= site < address + size),
            REL32: sorted(ins.address - address + ins.imm_offset for ins in self.disasm.disasm(expected, address)
                          if ins.id == X86_INS_CALL and ins.operands[0].type == X86_OP_IMM and ins.imm_size == 4),
        }
        actual_sites = {DIR32: [], REL32: []}
        bindings = []
        for offset, index, kind in section.relocations():
            if kind not in actual_sites or offset < 0 or offset + 4 > len(resolved):
                raise ValueError('%s: unsupported or out-of-range relocation' % name)
            target = obj.by_index[index].name
            if target not in ADDRESSES:
                raise ValueError('%s: unbound relocation target %s' % (name, target))
            actual_sites[kind].append(offset)
            addend = struct.unpack_from('<i', section.raw, offset)[0]
            value = (ADDRESSES[target] + addend - (address + offset + 4 if kind == REL32 else 0)) & 0xffffffff
            struct.pack_into('<I', resolved, offset, value)
            comparable = offset in expected_sites[kind]
            wanted = struct.unpack_from('<I', expected, offset)[0] if comparable else None
            bindings.append({'offset': hex(offset), 'kind': 'DIR32' if kind == DIR32 else 'REL32',
                             'symbol': target, 'resolved_operand': hex(value),
                             'expected_operand': hex(wanted) if wanted is not None else None,
                             'matches': value == wanted if comparable else None})
        site_errors = [hex(kind) for kind in actual_sites if sorted(actual_sites[kind]) != expected_sites[kind]]
        count = byte_differences(resolved, expected)
        return {'name': name, 'address': hex(address), 'actual_size': len(resolved), 'expected_size': size,
                'different_bytes': count, 'site_errors': site_errors, 'bindings': bindings,
                'exact': not count and not site_errors and all(binding['matches'] for binding in bindings)}

    def check(self, obj):
        functions = [self.function(obj, *spec) for spec in FUNCTIONS]
        code_sections = {defined(obj, symbol).section for _, symbol, _, _ in FUNCTIONS}
        unexpected = [s.name for index, s in enumerate(obj.sections, 1)
                      if s.size and s.flags & 0xe0 and index not in code_sections
                      and s.name != '.data' and not s.name.startswith('.debug') and s.name != '.drectve']
        if unexpected:
            raise ValueError('Unexpected loaded sections: ' + ', '.join(unexpected))
        data = []
        for name, address, size in DATA:
            sym = defined(obj, '_' + name)
            raw = obj.sections[sym.section - 1].raw[sym.value:sym.value + size]
            data.append({'name': name, 'address': hex(address), 'size': size,
                         'different_bytes': byte_differences(raw, image_bytes(self.reference, address, size))})
        retained = b''.join(s.raw for s in obj.sections if s.name == '.data')
        retained_diff = byte_differences(retained, image_bytes(self.retail, 0x00476d10, 2361))
        return {'functions': functions, 'exact_functions': sum(row['exact'] for row in functions),
                'bindings': sum(len(row['bindings']) for row in functions),
                'bad_bindings': sum(binding['matches'] is False for row in functions for binding in row['bindings']),
                'secondary_data': data, 'secondary_data_bytes': sum(row['size'] for row in data),
                'secondary_data_differences': sum(row['different_bytes'] for row in data),
                'retained_data_bytes': len(retained), 'retained_data_differences': retained_diff,
                'exact': all(row['exact'] for row in functions) and not retained_diff
                         and not any(row['different_bytes'] for row in data)}

    def controls(self, obj):
        if not self.check(obj)['exact']:
            raise ValueError('Negative controls require an exact baseline')
        rejected = []

        def reject(label, altered):
            if self.check(altered)['exact']:
                raise AssertionError('Accepted negative control: ' + label)
            rejected.append(label)

        altered = copy.deepcopy(obj)
        section = altered.sections[defined(altered, '@FindRep@8').section - 1]
        section.raw = bytes([section.raw[0] ^ 1]) + section.raw[1:]
        reject('instruction byte', altered)

        for label, function, replacement, record in [
                ('call target', '@OutputBits@12', '@FlushBuf@4', 0),
                ('table target', '@implode@24', '_g_abImplodeDistCodes', 0)]:
            altered = copy.deepcopy(obj)
            section = altered.sections[defined(altered, function).section - 1]
            relocations = section.relocations()
            offset, _, kind = relocations[record]
            relocations[record] = (offset, defined(altered, replacement).index, kind)
            section.relocs = b''.join(struct.pack('<IIH', *entry) for entry in relocations)
            reject(label + ' with unchanged instruction bytes', altered)

        for label, function in [('missing absolute relocation', '@implode@24'), ('missing call relocation', '@OutputBits@12')]:
            altered = copy.deepcopy(obj)
            section = altered.sections[defined(altered, function).section - 1]
            section.relocs = section.relocs[10:]
            reject(label, altered)

        for name in ('_g_abImplodeDistCodeLengths', '_g_adwCrc32Table'):
            altered = copy.deepcopy(obj)
            sym = defined(altered, name)
            section = altered.sections[sym.section - 1]
            raw = bytearray(section.raw)
            raw[sym.value] ^= 1
            section.raw = bytes(raw)
            reject('data byte in ' + name, altered)
        return rejected


def compiler_root():
    configured = os.environ.get('MSVC200')
    if not configured:
        local = DECOMP / 'toolchain.local.bat'
        match = re.search(r'^\s*set\s+"?MSVC200=([^"\r\n]+)', local.read_text(), re.I | re.M) if local.exists() else None
        configured = match.group(1).strip() if match else None
    if not configured:
        raise ValueError('Set MSVC200 or use toolchain.local.bat, as for build.bat')
    root = Path(configured)
    if digest(root / 'bin/c2.exe') != C2_HASH:
        raise ValueError('VC2 c2.exe does not match the verified compiler')
    return root


def object_payload(path):
    obj = Obj(path)
    return [(s.name, s.flags, s.size, s.raw, [(o, obj.by_index[i].name, k) for o, i, k in s.relocations()])
            for s in obj.sections if not s.name.startswith('.debug')]


def compile_source(out):
    root = compiler_root()
    env = dict(os.environ, INCLUDE='', LIB='', PATH=str(root / 'bin') + os.pathsep + os.environ['PATH'])
    source = unit_source(SOURCE, out)
    if re.search(r'\bg_pad\d+\b', source.read_text()):
        raise ValueError('Diagnostic declaration padding is present in the source')
    objects = []
    # VC2 passes unquoted names to its children. Keep their paths relative to the probe, not the installation.
    with tempfile.TemporaryDirectory(prefix='vc2-', dir=out) as tmp:
        passes = Path(tmp).relative_to(out)
        for name in ('c1.exe', 'c2.exe', 'c1.err', 'c23.err', 'dbi.dll'):
            shutil.copyfile(root / 'bin' / name, out / passes / name)
        for name in ('IMPLODE.obj', 'control.obj'):
            obj = out / name
            args = [str(root / 'bin/cl.exe'), '-B1' + str(passes / 'c1.exe'), '-B2' + str(passes / 'c2.exe'),
                    '-nologo', '-c', '-W3', '-O2', '-G3', '-MT', '-Z7', '-Gy', '-DWIN32', '-D_WINDOWS',
                    '-X', '-I' + str(root / 'include'), '-Fo' + str(obj), str(source)]
            result = subprocess.run(args, cwd=out, env=env, capture_output=True, text=True, errors='replace', timeout=120)
            (out / (name + '.log')).write_text(result.stdout + result.stderr, encoding='utf-8')
            if result.returncode:
                raise ValueError('Compiler failed: ' + result.stdout + result.stderr)
            objects.append(obj)
    if object_payload(objects[0]) != object_payload(objects[1]):
        raise ValueError('Repeated ordinary compilations changed non-debug output')
    if digest(root / 'bin/c2.exe') != C2_HASH:
        raise ValueError('The compiler changed during verification')
    return objects[0]


def link_proof(obj, out, retail):
    from filecheck import link_line
    from reloc_audit import prepare_tracer, trace_link, run, relocation_info
    folder = out / 'link-proof'
    folder.mkdir(exist_ok=True)
    env = environment()
    env['PATH'] = str(DECOMP / 'build/linkbin') + os.pathsep + env['PATH']
    tracer = prepare_tracer(folder, env)
    line = link_line()
    indices = [i for i, path in enumerate(line.objects) if PureWindowsPath(path).name.lower() == 'implode.obj']
    if len(indices) != 1:
        raise ValueError('Expected one native IMPLODE.obj input')
    candidate_inputs = list(line.objects)
    candidate_inputs[indices[0]] = str(obj)
    runs = {}
    for label, inputs in [('baseline', line.objects), ('encoder', candidate_inputs)]:
        control = folder / (label + '-ordinary.exe')
        run([DECOMP / 'build/clock/clock.exe', DECOMP / 'build/linkbin/link.exe', *line.flags,
             '-OUT:' + str(control), *line.libs], DECOMP, dict(env, LINK=subprocess.list2cmdline(inputs)), folder / (label + '-ordinary.log'))
        exe, info, modules = trace_link(folder, label, inputs, line.flags, line.libs, tracer, env)
        if exe.read_bytes() != control.read_bytes():
            raise ValueError('Tracing changed the ' + label + ' link')
        runs[label] = {'info': info, 'modules': modules, 'sha256': digest(exe), 'path': str(exe)}
    before, after = Image(runs['baseline']['path']), Image(runs['encoder']['path'])
    if before.data != (DECOMP / 'build/ROADRASH.EXE').read_bytes():
        raise ValueError('The control does not reproduce the current normal shipping executable')
    for name in before.sections:
        if before.raw(name) != after.raw(name):
            raise ValueError('Changed live section bytes: ' + name)
        if name != '.reloc' and before.sections[name] != after.sections[name]:
            raise ValueError('Changed live section layout: ' + name)
    if before.fixups() != after.fixups() or before.directories != after.directories or len(before.data) != len(after.data):
        raise ValueError('Changed live fixups, directories or raw file size')
    # Only the relocation section's virtual-size field may change in this A/B.
    pe = struct.unpack_from('<I', before.data, 0x3c)[0]
    optional = struct.unpack_from('<H', before.data, pe + 20)[0]
    size_field = pe + 24 + optional + 40 * list(before.sections).index('.reloc') + 8
    actual_differences = {i for i, (a, b) in enumerate(zip(before.data, after.data)) if a != b}
    if not actual_differences <= set(range(size_field, size_field + 4)):
        raise ValueError('Changed bytes outside the relocation virtual-size field')
    reference_info, _ = relocation_info(Image(retail))
    old, new = runs['baseline']['info'], runs['encoder']['info']
    return {'baseline_count': old['inferred_input_count'], 'encoder_count': new['inferred_input_count'],
            'additional_contributions': new['inferred_input_count'] - old['inferred_input_count'],
            'remaining_slots': reference_info['inferred_input_count'] - new['inferred_input_count'],
            'baseline_reserved_bytes': old['reserved_bytes'], 'encoder_reserved_bytes': new['reserved_bytes'],
            'live_highlow': new['highlow_count'], 'file_size': len(after.data),
            'differences': {name: len(offsets) for name, offsets in differences(before, after).items()},
            'trace_matches_ordinary': True, 'runs': runs}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--retail', type=Path)
    parser.add_argument('--object', type=Path, help='verify an existing object instead of compiling the supplied source twice')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/encoder-check')
    parser.add_argument('--link-proof', action='store_true', help='A/B link existing normal inputs; requires a completed normal build')
    args = parser.parse_args()
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    retail = args.retail or configured_retail()
    comparison = Comparison(args.reference, retail)
    protected_paths = [DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                       DECOMP / 'build/debug/ROADRASH.pdb', DECOMP / 'build/IMPLODE.obj',
                       DECOMP / 'build/DCL.lib']
    protected = {path: digest(path) for path in protected_paths if path.exists()}
    outputs = {(args.out / name).resolve() for name in ('IMPLODE.obj', 'control.obj')}
    if any(path.resolve() in outputs for path in protected_paths):
        raise ValueError('The output directory would overwrite a normal build input')
    obj_path = args.object.resolve() if args.object else compile_source(args.out)
    object_hash = digest(obj_path)
    obj = Obj(obj_path)
    result = comparison.check(obj)
    result.update(reference_sha256=REFERENCE_HASH, retail_sha256=RETAIL_HASH,
                  source_sha256=digest(SOURCE) if not args.object else None,
                  object_sha256=object_hash, compiler_sha256=C2_HASH if not args.object else None,
                  repeated_ordinary_compile=not bool(args.object))
    for row in result['functions']:
        print('%-20s %3d bytes: %s' % (row['name'], row['actual_size'], 'exact' if row['exact'] else '%d differences' % row['different_bytes']))
    if not result['exact']:
        (args.out / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
        raise ValueError('Encoder code or retained data differs from its reference')
    result['rejected_controls'] = comparison.controls(obj)
    print('All %d relocation fields match; %d encoder-data bytes and %d retained-data bytes match.' % (
        result['bindings'], result['secondary_data_bytes'], result['retained_data_bytes']))
    print('%d negative controls rejected; the verifier does not patch objects.' % len(result['rejected_controls']))
    print('Two ordinary VC2 compiles produced identical non-debug output.' if not args.object
          else 'Existing object checked; its build provenance is not asserted.')
    if args.link_proof:
        result['link_proof'] = link_proof(obj_path, args.out, retail)
        print('Isolated native link:', {key: value for key, value in result['link_proof'].items() if key != 'runs'})
    if digest(obj_path) != object_hash or any(digest(path) != expected for path, expected in protected.items()):
        raise ValueError('An input object or protected normal output changed')
    result['normal_outputs_unchanged'] = True
    (args.out / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
    print('PASS. Normal outputs unchanged. Report:', args.out / 'result.json')
    return 0


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except (ValueError, OSError) as error:
        raise SystemExit(str(error))
