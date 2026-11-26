import hashlib
from pathlib import Path
import re
import struct
import subprocess
import sys

from test_huffman import DECOMP, EXPECTED_HASH

sys.path[:0] = [str(DECOMP / 'tools/filecheck'), str(DECOMP / 'tools/regmodel')]
from floor import Item, discarded_input_data, discarded_users, placeholder_objects
from pecoff import COMDAT, EXTERNAL, STATIC, Obj, Section, Symbol


def test_placeholder_objects():
    def fixture(name, code_size):
        obj = Obj()
        obj.path = Path(name)
        obj.sections = [Section('.text$mn', 0x60001020, b'\xc3' * code_size, code_size),
                        Section('.data', 0xc0400040, bytes(4), 4)]
        item = Item(obj, 2, None, 0, 4, '_layout', None, False)
        return obj, item

    data, data_item = fixture('data-only.obj', 0)
    mixed, mixed_item = fixture('code-and-holder.obj', 1)
    native, native_item = fixture('native-data.obj', 0)
    objects = [data, mixed, native]
    assert placeholder_objects(objects, [data_item, mixed_item, native_item], [native_item]) == {data.path}, \
        'The floor must not remove code when all data in the same object are holders'


def test_discarded_input_data():
    def fixture(name, common=False, comdat=True, storage=EXTERNAL, orig=None):
        obj = Obj()
        obj.path = Path(name + '.obj')
        obj.sections = [Section('.data', 0xc0300040 | (COMDAT if comdat else 0), b'text\0', 5)]
        symbol = Symbol(0, name, 4 if common else 0, 0 if common else 1, 0, storage)
        obj.add(symbol)
        return Item(obj, symbol.section, symbol, 0, 4 if common else 5, name, orig, False)

    dead = fixture('_dead')
    common = fixture('_common', common=True)
    live = fixture('_live')
    ordinary = fixture('_ordinary', comdat=False)
    static = fixture('_static', storage=STATIC)
    known = fixture('_known', orig=0x00466000)
    holder = fixture('_holder')
    shared = fixture('_shared')
    alias_symbol = Symbol(1, '_live_alias', 0, 1, 0, EXTERNAL)
    shared.obj.add(alias_symbol)
    alias = Item(shared.obj, 1, alias_symbol, 0, 5, '_live_alias', None, False)
    items = [dead, common, live, ordinary, static, known, holder, shared, alias]
    referenced = {i.name for i in items if i is not holder}
    symbols = {'_live', '_live_alias'}
    assert discarded_input_data(items, referenced, symbols) == [dead, common], \
        'Only wholly discarded, unmapped external COMDAT/common data may bypass placement'
    assert not discarded_input_data(items, referenced, referenced), \
        'A live or explicitly retained definition must still require a retail address'
    assert dead.symbol.section == 1 and common.symbol.value == 4 and dead.raw() == b'text\0', \
        'Discarded inputs must remain unchanged for LINK to prune'


def test_discarded_users():
    def fixture(storage=STATIC, target=1, addend=0, comdat=True, refer=True):
        obj = Obj()
        obj.path = Path('user.obj')
        relocs = struct.pack('<IIH', 1, target, 6) if refer else b''
        obj.sections = [Section('.text', 0x60500020 | (COMDAT if comdat else 0), bytes([0xb8]) + struct.pack('<I', addend), 5, relocs),
                        Section('.bss', 0xc0400080, b'', 8)]
        symbols = [Symbol(0, '.bss', 0, 2, 0, STATIC), Symbol(1, '_buffer', 0, 2, 0, storage), Symbol(2, '_user', 0, 1, 0x20, EXTERNAL)]
        for symbol in symbols:
            obj.add(symbol)
        return obj, Item(obj, 2, symbols[1], 0, 8, '_buffer', None, False)

    obj, item = fixture(refer=False)
    assert discarded_users(item, [obj], {'_live'}) == [], 'Storage nothing refers to has no users'
    obj, item = fixture()
    assert discarded_users(item, [obj], {'_live'}) == ['_user'], 'A discarded procedure that refers to its static must be named'
    assert discarded_users(item, [obj], {'_live', '_user'}) is None, 'Storage a kept procedure refers to cannot be left out'
    obj, item = fixture(target=0, addend=4)
    assert discarded_users(item, [obj], {'_live'}) == ['_user'], 'A reference through the section symbol and an offset must count'
    obj, item = fixture(target=0, addend=8)
    assert discarded_users(item, [obj], {'_live'}) == [], 'A reference past the item is not a reference to it'
    obj, item = fixture(comdat=False)
    assert discarded_users(item, [obj], {'_live'}) is None, 'A section LINK cannot discard keeps what it refers to'
    other = Obj()
    other.path = Path('other.obj')
    other.sections = [Section('.text', 0x60500020 | COMDAT, bytes([0xb8, 0, 0, 0, 0]), 5, struct.pack('<IIH', 1, 0, 6))]
    other.add(Symbol(0, '_buffer', 0, 0, 0, EXTERNAL))
    other.add(Symbol(1, '_elsewhere', 0, 1, 0x20, EXTERNAL))
    obj, item = fixture(refer=False)
    assert discarded_users(item, [obj, other], {'_live'}) == [], 'A static is visible to its own object only'
    obj, item = fixture(storage=EXTERNAL, refer=False)
    assert discarded_users(item, [obj, other], {'_live'}) == ['_elsewhere'], 'A public item is visible to every object'
    assert discarded_users(item, [obj, other], {'_elsewhere'}) is None, 'A kept procedure in another object keeps a public item'


def main():
    test_placeholder_objects()
    test_discarded_input_data()
    test_discarded_users()
    config = (DECOMP / 'reccmp-user.yml').read_text()
    retail = Path(re.search(r'^\s+path:\s*(.+)$', config, re.M).group(1).strip().strip('"\''))
    if not retail.is_absolute():
        retail = DECOMP / retail
    assert hashlib.sha256(retail.read_bytes()).hexdigest() == EXPECTED_HASH
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    result = subprocess.run([sys.executable, str(DECOMP / 'tools/filecheck/filecheck.py'), '--floor'], cwd=DECOMP,
                            capture_output=True, text=True)
    report = result.stdout + result.stderr
    assert result.returncode == 0, report
    assert 'Complete file after both: identical to retail (SHA-256 %s).' % EXPECTED_HASH in report, report
    print('File check: the floor link reproduces retail, SHA-256 %s.' % EXPECTED_HASH)


if __name__ == '__main__':
    main()
