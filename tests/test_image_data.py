"""Compare recovered image data in the normal linked executable with retail."""
import hashlib
import struct
import subprocess
import sys

from test_huffman import DECOMP, EXPECTED_HASH

sys.path.insert(0, str(DECOMP / 'tools/filecheck'))
from filecheck import configured_retail, database
from pecoff import Image

# Sizes are physical image extents, not the number of entries used by a reader.
# The reciprocal table holds widths 1..640; zero is skipped and 640 uses IDIV.
# Its preceding zero DWORD is checked as alignment in test_data_layout.
# The ramp builder reads 32 ints.
REGIONS = [
    (0x004626b8, 'DAT_004626b8', 8),
    (0x004626c0, 'DAT_004626c0', 4),
    (0x004642d0, 'DAT_004642d0', 4),
    (0x004643e0, 'g_BikeCollisionShape', 24),
    (0x004643f8, 'g_ThrownBikeCollisionShape', 24),
    (0x004659a8, 'DAT_004659a8', 4),
    (0x004660e8, 'DAT_004660e8', 4),
    (0x004661f0, 'DAT_004661f0', 4),
    (0x004662f8, 'DAT_004662f8', 4),
    (0x00466400, 'DAT_00466400', 4),
    (0x00466508, 'DAT_00466508', 4),
    (0x00466610, 'DAT_00466610', 4),
    (0x00467538, 'DAT_00467538', 4),
    (0x00467ec0, 'g_anReciprocalTable', 640 * 4),
    (0x0046d570, 'DAT_0046d570', 13),
    (0x0046d580, 'DAT_0046d580', 4),
    (0x0046d990, 'DAT_0046d990', 4),
    (0x0046dcc0, 'DAT_0046dcc0', 4),
    (0x0046dcd4, 'DAT_0046dcd4', 4),
    (0x0046dcdc, 'DAT_0046dcdc', 4),
    (0x0046dda8, 'DAT_0046dda8', 4),
    (0x004734a0, 'g_anDepthRampBase', 34 * 4),
    (0x00474848, 'DAT_00474848', 16),
    (0x00474858, 'DAT_00474858', 16),
    (0x00474d90, 'DAT_00474d90', 8),
    (0x00474d98, 'DAT_00474d98', 4),
    (0x00475338, 'DAT_00475338', 4),
    (0x00475340, 'DAT_00475340', 32),
    (0x00475360, 'g_BranchStartNode', 8),
    (0x00475368, 'g_BranchEndNode', 8),
    (0x00475690, 'DAT_00475690', 4),
    (0x00475760, 'DAT_00475760', 4),
    (0x00476cb0, 'DAT_00476cb0', 4),
]


def main():
    reference_path = configured_retail()
    assert hashlib.sha256(reference_path.read_bytes()).hexdigest() == EXPECTED_HASH, 'Retail binary identity changed'
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    reference = Image(reference_path)
    rebuilt = Image(DECOMP / 'build/debug/ROADRASH.EXE')
    matches = {r.orig_addr: r for r in database(reference_path, EXPECTED_HASH)}
    fixups = reference.fixups()
    rebuilt_fixups = rebuilt.fixups()
    total = 0
    for address, name, size in REGIONS:
        match = matches.get(address)
        assert match is not None and match.name == name, 'Missing image data: %s @ 0x%08x' % (name, address)
        assert match.get('recomp_size') == size, '%s: expected %d bytes, got %s' % (name, size, match.get('recomp_size'))
        start = reference.offset(address - reference.base)
        expected = bytearray(reference.data[start:start + size])
        start = rebuilt.offset(match.recomp_addr - rebuilt.base)
        actual = rebuilt.data[start:start + size]
        offset = 0
        while offset < size:
            if address - reference.base + offset in fixups:
                assert offset + 4 <= size, '%s: truncated relocation' % name
                target = struct.unpack_from('<I', expected, offset)[0]
                assert target in matches, '%s: unmapped pointer 0x%08x' % (name, target)
                assert match.recomp_addr - rebuilt.base + offset in rebuilt_fixups, '%s: missing pointer relocation' % name
                struct.pack_into('<I', expected, offset, matches[target].recomp_addr)
                offset += 4
            else:
                offset += 1
        assert actual == expected, '%s differs from the retail image' % name
        total += size
    print('Image data: %d regions / %d bytes match retail, including both relocated collision callbacks.' % (len(REGIONS), total))


if __name__ == '__main__':
    main()
