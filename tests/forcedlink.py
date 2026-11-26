from functools import lru_cache
from pathlib import Path
import re
import struct
import subprocess
import sys
import textwrap

DECOMP = Path(__file__).resolve().parents[1]
CODE = 0x20
DATA_FLAGS = 0xc0300040
DIR32 = 6
_owners = None


def probe_name(args):
    """The file name in a link line's -out: argument, and that argument's position."""
    position = next(i for i, arg in enumerate(args) if arg.startswith('-out:'))
    return Path(args[position][5:]).name, position


def reported_symbols(before, after, output):
    """The symbols LINK names between two pieces of message text. A C name is printed bare. A C++ name is printed
    as "undecorated text"(?decorated@name), and the decorated name, the one the object file holds, is kept."""
    found = re.findall(before + r'(?:"[^"]*"\s*\((\S+)\)|(\S+))' + after, output)
    return {decorated or plain for decorated, plain in found}


def table_entry(name, unresolved, duplicates):
    """One probe's two lists, laid out as its entry in a driver's FORCED_LINKS table."""
    def rows(symbols):
        return textwrap.wrap(' '.join(repr(symbol) + ',' for symbol in sorted(symbols)), width=118,
                             initial_indent=' ' * 8, subsequent_indent=' ' * 8, break_long_words=False,
                             break_on_hyphens=False)
    lines = ['    %r: ((' % name] + rows(unresolved)
    closing = '    ), (%s)),' % (', '.join(repr(symbol) for symbol in sorted(duplicates))
                                + (',' if len(duplicates) == 1 else ''))
    if len(closing) <= 118:
        return '\n'.join(lines + [closing])
    return '\n'.join(lines + ['    ), ('] + rows(duplicates) + ['    )),'])


def pecoff():
    """tools/filecheck/pecoff.py, which reads the owners' symbol tables and writes the import-slot object."""
    path = str(DECOMP / 'tools/filecheck')
    if path not in sys.path:
        sys.path.insert(0, path)
    import pecoff
    return pecoff


def symbol_sizes(obj):
    """Each external a COFF object defines: whether it sits in code, and its size. A common symbol's size is its
    value. Any other ends where the next symbol of its section starts, or at the section's end."""
    starts = {}
    for symbol in obj.symbols:
        if symbol.section > 0:
            starts.setdefault(symbol.section, set()).add(symbol.value)
    sizes = {}
    for symbol in obj.symbols:
        if symbol.storage != pecoff().EXTERNAL:
            continue
        if symbol.section == 0 and symbol.value:
            sizes[symbol.name] = (False, symbol.value)
        elif symbol.section > 0:
            section = obj.sections[symbol.section - 1]
            end = min([value for value in starts[symbol.section] if value > symbol.value] or [section.size])
            sizes[symbol.name] = (bool(section.flags & CODE), max(end - symbol.value, 1))
    return sizes


def owners():
    """Every external the game's objects in build/ define, with the largest size any of them gives it."""
    global _owners
    if _owners is None:
        _owners = {}
        for path in sorted((DECOMP / 'build').glob('*.obj')):
            for name, (code, size) in symbol_sizes(read_object(str(path))).items():
                was = _owners.get(name, (code, 0))
                _owners[name] = (was[0] or code, max(was[1], size))
    return _owners


@lru_cache(maxsize=None)
def read_object(path):
    return pecoff().Obj(path)


def referenced_as_function(name, inputs):
    """Whether an input object refers to the name with the function type."""
    function = pecoff().FUNCTION_TYPE
    for path in inputs:
        if path.lower().endswith('.obj') and Path(path).exists():
            if any(s.name == name and s.section == 0 and not s.value and s.type & function
                   for s in read_object(path).symbols):
                return True
    return False


def stub_source(name, unresolved, inputs):
    """C for a probe's stubs. A function stub writes its name to stderr and exits 2, the code a probe's Fail uses. A
    data stub is a zero-filled array the size its owner object gives. An __imp__ name gets a fail-fast target here and
    its import slot in the separate object stub_imports writes."""
    lines = ['int __cdecl _write(int, const void *, unsigned int);', 'void __cdecl exit(int);', '',
             'static void StubReached(const char *pszMessage, unsigned int nLength)', '{',
             '    _write(2, pszMessage, nLength);', '    exit(2);', '}', '']
    imports = []
    for symbol in sorted(unresolved):
        if symbol.startswith('?'):
            raise SystemExit('%s: no stub can be generated for the C++ name %s' % (name, symbol))
        if symbol.startswith('__imp__'):
            imports.append(symbol)
            target = 'UnexpectedImport_' + symbol[7:].rsplit('@', 1)[0]
            lines.append(stub_function(name, target, '__stdcall', 0, symbol[7:].rsplit('@', 1)[0]))
            continue
        cdecl = not symbol.startswith('@') and not re.search(r'@\d+$', symbol)
        code, size = owners().get(symbol, (None, 0)) if cdecl else (True, 0)
        if symbol.startswith('@'):
            base, count = symbol[1:].rsplit('@', 1)
            lines.append(stub_function(name, base, '__fastcall', int(count), base))
        elif not cdecl:
            base, count = symbol[1:].rsplit('@', 1)
            lines.append(stub_function(name, base, '__stdcall', int(count), base))
        elif code or (code is None and referenced_as_function(symbol, inputs)):
            lines.append(stub_function(name, symbol[1:], '__cdecl', 0, symbol[1:]))
        elif code is None:
            raise SystemExit('%s: no object in build/ defines the data symbol %s, so its stub has no size'
                             % (name, symbol))
        else:
            lines.append('unsigned char %s[%d];' % (symbol[1:], size))
    return '\n'.join(lines) + '\n', imports


def stub_function(probe, base, convention, count, shown):
    message = 'Unexpected call to %s, a stub forcedlink.py generated for %s\\n' % (shown, probe)
    length = len(message) - 1
    params = ', '.join('int a%d' % i for i in range(count // 4)) or 'void'
    return 'void %s %s(%s) { StubReached("%s", %d); }' % (convention, base, params, message, length)


def stub_imports(path, imports):
    """An object holding one 4-byte import slot per __imp__ name, each pointing at its fail-fast target. Each slot is
    its own no-duplicates COMDAT, so LINK keeps only the slots the probe's image refers to."""
    p = pecoff()
    obj = p.Obj()
    targets = {}
    for k, symbol in enumerate(imports):
        target = '_UnexpectedImport_%s@0' % symbol[7:].rsplit('@', 1)[0]
        targets[target] = 3 * len(imports) + k
        relocation = struct.pack('<IIH', 0, targets[target], DIR32)
        obj.sections.append(p.Section('.data', DATA_FLAGS | p.COMDAT, bytes(4), 4, relocation))
        obj.add(p.Symbol(3 * k, '.data', 0, k + 1, 0, p.STATIC, struct.pack('<IHHIHB3x', 4, 1, 0, 0, 0, 1)))
        obj.add(p.Symbol(3 * k + 2, symbol, 0, k + 1, 0, p.EXTERNAL))
    for target, index in targets.items():
        obj.add(p.Symbol(index, target, 0, 0, p.FUNCTION_TYPE, p.EXTERNAL))
    obj.write(path)


def build_stubs(args, unresolved, **kwargs):
    """Write and compile a probe's stubs into its -out: folder, with the probes' compile flags. Returns the objects
    to link after every other input."""
    name, position = probe_name(args)
    out = Path(args[position][5:]).parent
    stem = Path(name).stem
    source, imports = stub_source(name, unresolved, [a for a in args[1:] if not a.startswith('-')])
    (out / (stem + 'STUBS.C')).write_text(source)
    compile_args = [str(Path(args[0]).with_name('cl.exe')), '-nologo', '-c', '-W3', '-O2', '-G5', '-MT',
                    '-Fo' + str(out / (stem + 'STUBS.obj')), str(out / (stem + 'STUBS.C'))]
    result = subprocess.run(compile_args, capture_output=True, text=True, cwd=kwargs.get('cwd', out),
                            env=kwargs.get('env'))
    if result.returncode:
        print(result.stdout + result.stderr)
        raise SystemExit('Stubs for %s did not compile' % name)
    objects = [str(out / (stem + 'STUBS.obj'))]
    if imports:
        stub_imports(out / (stem + 'IMPORTS.obj'), imports)
        objects.append(str(out / (stem + 'IMPORTS.obj')))
    return objects


def run_forced_link(args, unresolved, duplicates=(), **kwargs):
    """Link a pinned probe. A first link with neither -force nor stubs must report exactly the expected unresolved
    symbols and duplicate definitions; the failure names the probe, says which names are listed but no longer reported
    and which are reported but not listed, and prints the probe's current lists as a FORCED_LINKS entry. The probe
    then links with a generated stub for every unresolved symbol, and with -force:multiple only if it has duplicates.
    That link must report no unresolved symbol, exactly the listed duplicates, and nothing else."""
    kwargs.pop('check', None)
    name, position = probe_name(args)
    result = subprocess.run(args, capture_output=True, text=True, **kwargs)
    output = result.stdout + result.stderr
    found = reported_symbols(r'unresolved external symbol ', '', output)
    doubled = reported_symbols(r'LNK2005: ', r' already defined', output)
    if result.returncode and not found and not doubled:
        print(output)
        raise SystemExit('Pinned link of %s failed: LINK exit %d' % (name, result.returncode))
    if found != set(unresolved) or doubled != set(duplicates):
        print(output)
        lines = ['Pinned link of %s no longer matches its FORCED_LINKS entry.' % name]
        for kind, listed, reported in (('Unresolved', set(unresolved), found),
                                       ('Duplicates', set(duplicates), doubled)):
            lines.append('  %s, listed but no longer reported: %s' % (kind, sorted(listed - reported) or 'none'))
            lines.append('  %s, reported but not listed: %s' % (kind, sorted(reported - listed) or 'none'))
        if found or doubled:
            lines += ['What LINK reports now, as the entry to paste:', table_entry(name, found, doubled)]
        else:
            lines.append('LINK reports neither kind now. Remove the entry and %s links without -force.' % name)
        raise SystemExit('\n'.join(lines))
    stubs = build_stubs(args, unresolved, **kwargs) if unresolved else []
    exe = Path(args[position][5:])
    if exe.exists():
        exe.unlink()
    force = ['-force:multiple'] if duplicates else []
    result = subprocess.run(args[:position] + force + args[position:] + stubs, capture_output=True, text=True,
                            **kwargs)
    output = result.stdout + result.stderr
    messages = set(re.findall(r'LNK\d{4}', output))
    allowed = {'LNK4006', 'LNK4088'} if duplicates else set()
    if (result.returncode or reported_symbols(r'unresolved external symbol ', '', output) or messages - allowed
            or reported_symbols(r'LNK4006: ', r' already defined', output) != set(duplicates)):
        print(output)
        raise SystemExit('Pinned link of %s with its stubs reported more than its listed duplicates: LINK exit %d'
                         % (name, result.returncode))
    return result


def run_pinned_link(args, pinned, **kwargs):
    """Link the probe its -out: argument names. A probe in the driver's table links through run_forced_link; any
    other probe links as it is."""
    name, position = probe_name(args)
    if name not in pinned:
        kwargs.pop('check', None)
        return subprocess.run(args, check=True, **kwargs)
    unresolved, duplicates = pinned[name]
    if not unresolved and not duplicates:
        raise SystemExit('%s is in FORCED_LINKS with both lists empty. A probe with nothing to list links without '
                         '-force: remove its entry.' % name)
    return run_forced_link(args, unresolved, duplicates, **kwargs)
