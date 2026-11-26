"""Audit period-tool timestamps using scratch resource conversions and links."""
import collections
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'regmodel'))
from filecheck import link_line
from pecoff import Image, Obj
from toolchain import DECOMP, environment, msvc400, retail


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def resource_times(data):
    # CVTRES emits the same IMAGE_RESOURCE_DIRECTORY tree as the final PE,
    # rooted at offset zero in .rsrc$01, before LINK assigns section RVAs.
    pending, times = [0], []
    while pending:
        offset = pending.pop(0)
        times.append(struct.unpack_from('<I', data, offset + 4)[0])
        named, numbered = struct.unpack_from('<HH', data, offset + 12)
        for index in range(named + numbered):
            target = struct.unpack_from('<I', data, offset + 20 + index * 8)[0]
            if target & 0x80000000:
                pending.append(target & 0x7fffffff)
    return collections.Counter('0x%08x' % value for value in times)


def image_times(path):
    image = Image(path)
    fields = image.time_fields()
    values = [struct.unpack_from('<I', image.data, offset)[0] for offset in fields]
    debug_rva, debug_size = image.directories[6]
    debug = []
    if debug_size:
        start = image.offset(debug_rva)
        for index in range(debug_size // 28):
            record = struct.unpack_from('<IIHHIIII', image.data, start + index * 28)
            debug.append({'type': record[4], 'time': '0x%08x' % record[1]})
    return {'link': '0x%08x' % values[0],
            'resources': collections.Counter('0x%08x' % value for value in values[1:]),
            'debug': debug, 'size': len(image.data)}


def main():
    reference = retail()
    pinned = re.search(r'sha256:\s*(\w+)', (DECOMP / 'reccmp-project.yml').read_text()).group(1)
    if digest(reference) != pinned:
        raise SystemExit('The retail executable does not match the configured SHA-256')
    protected = [DECOMP / 'Makefile', DECOMP / 'build/ROADRASH.EXE', DECOMP / 'build/debug/ROADRASH.EXE',
                 DECOMP / 'build/debug/ROADRASH.pdb', DECOMP / 'build/DIALOGS.res']
    before = {str(path): digest(path) for path in protected}
    folder = Path(tempfile.mkdtemp(prefix='timestamps-', dir=DECOMP / 'build'))
    tools = msvc400() / 'bin'
    env = environment()
    env.pop('LINK', None)
    env.pop('SOURCE_DATE_EPOCH', None)
    results = {'retail': image_times(reference), 'normal': image_times(protected[1]), 'debug twin': image_times(protected[2]),
               'tools': {}, 'conversions': {}, 'links': {}, 'option_probes': {}}
    for tool in (DECOMP / 'build/linkbin/link.exe', tools / 'cvtres.exe', tools / 'rc.exe'):
        results['tools'][tool.name] = digest(tool)

    def run(label, args, overrides=None, must_succeed=True):
        process = subprocess.run([str(arg) for arg in args], cwd=DECOMP,
                                 env=dict(env, **(overrides or {})), capture_output=True,
                                 text=True, errors='replace', timeout=120)
        output = process.stdout + process.stderr
        (folder / (label + '.log')).write_text(output, encoding='utf-8')
        if must_succeed and process.returncode:
            raise RuntimeError('%s failed (%d):\n%s' % (label, process.returncode, output))
        return {'exit': process.returncode, 'output': output}

    # Recompiling RC at different times separates RC output from CVTRES clocks.
    first, second = folder / 'first.res', folder / 'second.res'
    for index, path in enumerate((first, second)):
        if index:
            time.sleep(2.1)
        run('rc-%d' % index, [tools / 'rc.exe', '-r', '-fo', path, 'src/DIALOGS.RC'])
    results['rc_identical_across_clock_change'] = first.read_bytes() == second.read_bytes()
    os.utime(first, (0x321dcbe4, 0x321dcbe4))
    results['resource_input_mtime'] = int(first.stat().st_mtime)

    converted = {}
    for label, flags, overrides in (
            ('normal', [], {}),
            ('source-date', [], {'SOURCE_DATE_EPOCH': str(0x321dcbe4)}),
            ('brepro', ['-Brepro'], {})):
        output = folder / (label + '.obj')
        run('cvtres-' + label, [tools / 'cvtres.exe', '-nologo', '-machine:ix86', '-readonly',
                               '-out:' + str(output), *flags, first], overrides)
        obj = Obj(output)
        data = next(section.raw for section in obj.sections if section.name == '.rsrc$01')
        results['conversions'][label] = {
            'coff_time': '0x%08x' % struct.unpack_from('<I', output.read_bytes(), 4)[0],
            'resource_times': resource_times(data)}
        converted[label] = output

    line = link_line()
    resources = [name for name in line.objects if name.lower().endswith('.res')]
    if len(resources) != 1:
        raise RuntimeError('Expected exactly one resource input, got %r' % resources)
    linker = DECOMP / 'build/linkbin/link.exe'
    for label, resource, flags, overrides in (
            ('clock-res', first, [], {}),
            ('source-date-res', first, [], {'SOURCE_DATE_EPOCH': str(0x321dcbe7)}),
            ('brepro-res', first, ['-Brepro'], {}),
            ('clock-fixed-object', converted['brepro'], [], {}),
            ('brepro-clock-object', converted['normal'], ['-Brepro'], {}),
            ('brepro-fixed-object', converted['brepro'], ['-Brepro'], {}),
            ('debug-brepro-res', first, ['-DEBUG', '-Brepro'], {})):
        output = folder / (label + '.exe')
        objects = [str(resource) if name == resources[0] else name for name in line.objects]
        settings = dict(overrides, LINK=' '.join('"%s"' % name if ' ' in name else name for name in objects))
        run('link-' + label, [linker, *line.flags, *flags, '-OUT:' + str(output),
                             '-PDB:' + str(output.with_suffix('.pdb')), *line.libs], settings)
        results['links'][label] = image_times(output)

    clock = DECOMP / 'build/clock/clock.exe'
    if clock.exists():
        for label, flags in (('fixed-clock-res', []), ('debug-fixed-clock-res', ['-DEBUG'])):
            output = folder / (label + '.exe')
            objects = [str(first) if name == resources[0] else name for name in line.objects]
            settings = {'LINK': ' '.join('"%s"' % name if ' ' in name else name for name in objects)}
            run('link-' + label, [clock, linker, *line.flags, *flags, '-OUT:' + str(output),
                                 '-PDB:' + str(output.with_suffix('.pdb')), *line.libs], settings)
            result = results['links'][label] = image_times(output)
            if result['link'] != results['retail']['link'] or result['resources'] != results['retail']['resources']:
                raise RuntimeError('Fixed-clock timestamps differ from retail: ' + label)

    for flag in ('-Brepro:0x321dcbe7', '-timestamp:0x321dcbe7'):
        label = flag.replace(':', '-').lstrip('-')
        output = folder / (label + '.exe')
        settings = {'LINK': ' '.join(str(first) if name == resources[0] else name for name in line.objects)}
        results['option_probes']['link-' + flag] = run('option-link-' + label,
            [linker, *line.flags, flag, '-OUT:' + str(output), *line.libs], settings, False)
        results['option_probes']['cvtres-' + flag] = run('option-cvtres-' + label,
            [tools / 'cvtres.exe', '-nologo', '-machine:ix86', flag,
             '-out:' + str(output.with_suffix('.obj')), first], must_succeed=False)

    plain = Image(folder / 'clock-res.exe')
    repro = Image(folder / 'brepro-fixed-object.exe')
    timestamp_bytes = {offset + byte for offset in plain.time_fields() for byte in range(4)}
    outside = [offset for offset, (a, b) in enumerate(zip(plain.data, repro.data))
               if a != b and offset not in timestamp_bytes]
    results['only_timestamp_fields_changed'] = len(plain.data) == len(repro.data) and not outside
    if clock.exists():
        historical = Image(folder / 'fixed-clock-res.exe')
        outside = [offset for offset, (a, b) in enumerate(zip(plain.data, historical.data))
                   if a != b and offset not in timestamp_bytes]
        results['fixed_clock_only_timestamp_fields_changed'] = len(plain.data) == len(historical.data) and not outside
        if not results['fixed_clock_only_timestamp_fields_changed']:
            raise RuntimeError('Fixed-clock link changed bytes outside the 26 timestamp fields')
    payloads = [next(section.raw for section in Obj(converted[label]).sections if section.name == '.rsrc$02')
                for label in ('normal', 'brepro')]
    results['resource_payloads_unchanged'] = payloads[0] == payloads[1]
    results['normal_build_unchanged'] = all(digest(Path(path)) == value for path, value in before.items())
    (folder / 'results.json').write_text(json.dumps(results, indent=2), encoding='utf-8')
    print(json.dumps(results, indent=2))
    print('Evidence: ' + str(folder))
    for check in ('rc_identical_across_clock_change', 'only_timestamp_fields_changed',
                  'resource_payloads_unchanged', 'normal_build_unchanged'):
        if not results[check]:
            raise RuntimeError('Timestamp probe failed: ' + check)
    fixed = results['links']['brepro-fixed-object']
    if fixed['link'] != '0xffffffff' or fixed['resources'] != {'0xffffffff': 25}:
        raise RuntimeError('The combined /Brepro case did not fix all 26 timestamps')


if __name__ == '__main__':
    main()
