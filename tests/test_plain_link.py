import collections
import hashlib
import struct
import subprocess
import sys

from test_huffman import DECOMP, EXPECTED_HASH

sys.path[:0] = [str(DECOMP / 'tools/filecheck'), str(DECOMP / 'tools/regmodel')]
from filecheck import SHIPPING, TWIN, database
from pecoff import Image, differences, whole_file_differences
from toolchain import retail as configured_retail
from twin import Mismatch, Twin, sites
from reccmp.types import EntityType

CODE = {EntityType.FUNCTION, EntityType.THUNK, EntityType.IMPORT, EntityType.IMPORT_THUNK, EntityType.LINE, EntityType.VTORDISP}


def number(n):
    return format(n, ',')


def check_pair():
    pair = Twin(SHIPPING, TWIN)
    assert (pair.directory_size, pair.shift) == (84, 88), 'Debug directory %d bytes, .rdata shift %d' % (pair.directory_size, pair.shift)
    assert pair.fixups, 'No fixup points into .rdata'
    print(pair.summary())
    return pair


def check_code(retail, shipping):
    text = retail.sections['.text']
    assert shipping.sections['.text'] == text, 'The shipping exe places .text differently from retail'
    inside = lambda rva: text.rva <= rva < text.rva + text.vsize
    own = {s for s in sites(shipping) if inside(s)}
    assert own == {s for s in sites(retail) if inside(s)}, 'The shipping exe relocates other .text sites than retail'
    covered = {s + k for s in own for k in range(4)}
    differ = [text.rva + k for k, (a, b) in enumerate(zip(retail.raw('.text'), shipping.raw('.text'))) if a != b]
    outside = [rva for rva in differ if rva not in covered]
    assert not outside, 'Code differs from retail outside relocated operands at %s' % ', '.join(
        '0x%08x' % (retail.base + rva) for rva in outside[:8])
    differing = set(differ)
    operands = {s for s in own if any(s + k in differing for k in range(4))}
    print('Code: the shipping exe\'s .text has retail\'s placement and its %s relocation sites. %s bytes differ, all inside %s '
          'operands that its own .reloc relocates, and no other byte differs.' % (number(len(own)), number(len(differ)), number(len(operands))))


def check_data(retail, shipping, pair):
    rows = [r for r in database(configured_retail(), EXPECTED_HASH) if r.entity_type not in CODE]
    total, here, there = collections.Counter(), collections.Counter(), collections.Counter()
    moved = []
    for r in rows:
        section = retail.section_at(r.orig_addr - retail.base).name
        address = pair.shipping_address(r.recomp_addr)
        total[section] += 1
        here[section] += address == r.orig_addr
        there[section] += r.recomp_addr == r.orig_addr
        if r.recomp_addr == r.orig_addr and address != r.orig_addr:
            moved.append(r.orig_addr)
    assert not moved, 'At retail in the twin but not in the shipping exe: %s' % ', '.join('0x%08x' % a for a in moved[:8])
    assert here['.rdata'] == total['.rdata'], '%d of %d .rdata entries at retail in the shipping exe' % (here['.rdata'], total['.rdata'])
    by = lambda counts: ', '.join('%s %s of %s' % (s, number(counts[s]), number(total[s])) for s in sorted(total))
    print('Data: %s of %s entries at their retail addresses in the shipping exe (%s). The debug twin, which reccmp reads, has %s (%s).' % (
        number(sum(here.values())), number(len(rows)), by(here), number(sum(there.values())), by(there)))
    diff = differences(retail, shipping)
    print('Against retail: %s bytes differ section by section (%s), %s in the complete file; %s bytes against retail\'s %s.' % (
        number(sum(len(v) for v in diff.values())), ', '.join('%s %s' % (k, number(len(v))) for k, v in diff.items()),
        number(whole_file_differences(retail, shipping)), number(len(shipping.data)), number(len(retail.data))))


def flip(data, at):
    out = bytearray(data)
    out[at] ^= 0x5a
    return bytes(out)


def check_controls(retail, shipping, twin):
    ship, pair = Image(shipping), Image(twin)
    end = max(s.rawptr + s.rawsize for s in ship.sections.values())
    directory = pair.offset(pair.directories[6][0])
    misc = next(directory + 28 * k for k in range(pair.directories[6][1] // 28)
                if struct.unpack_from('<I', twin, directory + 28 * k + 12)[0] == 4)
    retyped = bytearray(twin)
    struct.pack_into('<I', retyped, misc + 12, 99)
    cases = [('shipping %s' % name, flip(shipping, s.rawptr + s.rawsize // 2), twin) for name, s in ship.sections.items()]
    cases += [
        ('shipping headers', flip(shipping, 0x100), twin),
        ('twin padding after the debug directory', shipping, flip(twin, pair.offset(pair.sections['.rdata'].rva) + 85)),
        ('twin final padding', shipping, flip(twin, len(twin) - 1)),
        ('one zero appended to the twin', shipping, twin + bytes(1)),
        ('a zero sector appended to the twin', shipping, twin + bytes(512)),
        ("the twin's last padding byte trimmed", shipping, twin[:-1]),
        ("the MISC record's kind set to 99", shipping, bytes(retyped)),
        ('retail as the twin', shipping, retail),
        ('the shipping exe as its own twin', shipping, shipping),
    ]
    Twin(Image(shipping), Image(twin))
    for label, a, b in cases:
        try:
            Twin(Image(a), Image(b))
        except Mismatch:
            continue
        raise AssertionError('The twin check accepted a control: ' + label)
    print('Controls: the unmodified pair passes and all %d altered or wrong pairs are rejected.' % len(cases))


def main():
    reference = configured_retail()
    assert hashlib.sha256(reference.read_bytes()).hexdigest() == EXPECTED_HASH
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    retail, shipping = Image(reference), Image(SHIPPING)
    pair = check_pair()
    check_controls(reference.read_bytes(), SHIPPING.read_bytes(), TWIN.read_bytes())
    check_code(retail, shipping)
    check_data(retail, shipping, pair)
    assert shipping.data == retail.data, 'The normal shipping executable is not byte-identical to retail'
    assert hashlib.sha256(shipping.data).hexdigest() == EXPECTED_HASH
    print('PASS: the normal shipping executable matches the complete pinned retail SHA-256')


if __name__ == '__main__':
    main()
