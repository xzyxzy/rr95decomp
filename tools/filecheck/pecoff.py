import collections, struct
from pathlib import Path

EXTERNAL, STATIC = 2, 3
FUNCTION_TYPE = 0x20
COMDAT = 0x1000
REMOVED = 0xa00
HIGHLOW = 3

ImageSection = collections.namedtuple("ImageSection", "name vsize rva rawsize rawptr")
Import = collections.namedtuple("Import", "key slot name_rva hint")


class Image:
    def __init__(self, source):
        self.data = data = source if isinstance(source, bytes) else Path(source).read_bytes()
        pe = struct.unpack_from("<I", data, 0x3c)[0]
        count = struct.unpack_from("<H", data, pe + 6)[0]
        optional = struct.unpack_from("<H", data, pe + 20)[0]
        self.base = struct.unpack_from("<I", data, pe + 24 + 28)[0]
        self.directories = [struct.unpack_from("<II", data, pe + 24 + 96 + k * 8) for k in range(16)]
        self.sections = {}
        for i in range(count):
            o = pe + 24 + optional + i * 40
            name = data[o:o + 8].rstrip(b"\0").decode("latin1")
            self.sections[name] = ImageSection(name, *struct.unpack_from("<IIII", data, o + 8))

    def section_at(self, rva):
        return next(s for s in self.sections.values() if s.rva <= rva < s.rva + max(s.vsize, s.rawsize))

    def offset(self, rva):
        s = self.section_at(rva)
        return s.rawptr + rva - s.rva

    def string(self, rva):
        start = self.offset(rva)
        return self.data[start:self.data.index(0, start)].decode("latin1")

    def raw(self, name):
        s = self.sections[name]
        return self.data[s.rawptr:s.rawptr + s.rawsize]

    def imports(self):
        out = []
        rva = self.directories[1][0]
        while True:
            names, _, _, dll, slots = struct.unpack_from("<IIIII", self.data, self.offset(rva))
            if not dll:
                return out
            items, k = [], 0
            while True:
                v = struct.unpack_from("<I", self.data, self.offset((names or slots) + k * 4))[0]
                if not v:
                    break
                if v & 0x80000000:
                    items.append(Import("Ordinal_%d" % (v & 0xffff), slots + k * 4, None, 0))
                else:
                    items.append(Import(self.string(v + 2), slots + k * 4, v, struct.unpack_from("<H", self.data, self.offset(v))[0]))
                k += 1
            out.append((self.string(dll), dll, items))
            rva += 20

    def fixups(self):
        rva, size = self.directories[5]
        o = self.offset(rva)
        end, out = o + size, set()
        while o < end:
            page, block = struct.unpack_from("<II", self.data, o)
            if not block:
                break
            for w in struct.unpack_from("<%dH" % ((block - 8) // 2), self.data, o + 8):
                if w >> 12 == HIGHLOW:
                    out.update(range(page + (w & 0xfff), page + (w & 0xfff) + 4))
            o += block
        return out

    def time_fields(self):
        fields = [struct.unpack_from("<I", self.data, 0x3c)[0] + 8]
        root, pending = self.offset(self.directories[2][0]), [0]
        while pending:
            at = root + pending.pop(0)
            fields.append(at + 4)
            named, numbered = struct.unpack_from("<HH", self.data, at + 12)
            for k in range(named + numbered):
                target = struct.unpack_from("<I", self.data, at + 20 + k * 8)[0]
                if target & 0x80000000:
                    pending.append(target & 0x7fffffff)
        return fields


def whole_file_differences(retail, other):
    a, b = retail.data, other.data
    return sum(x != y for x, y in zip(a, b)) + abs(len(a) - len(b))


def differences(retail, other):
    first = min(s.rawptr for s in retail.sections.values())
    out = {}
    for s in retail.sections.values():
        t = other.sections[s.name]
        n = min(s.rawsize, t.rawsize)
        pairs = zip(retail.data[s.rawptr:s.rawptr + n], other.data[t.rawptr:t.rawptr + n])
        out[s.name] = [s.rva + i for i, (x, y) in enumerate(pairs) if x != y]
    out["headers"] = [i for i, (x, y) in enumerate(zip(retail.data[:first], other.data[:first])) if x != y]
    return out


class Symbol:
    def __init__(self, index, name, value, section, type_, storage, aux=b""):
        self.index, self.name, self.value, self.section = index, name, value, section
        self.type, self.storage, self.aux = type_, storage, aux

    def undefine(self, name):
        self.name, self.value, self.section, self.type, self.storage = name, 0, 0, 0, EXTERNAL


class Section:
    def __init__(self, name, flags, raw=b"", size=0, relocs=b"", lines=b""):
        self.name, self.flags, self.raw, self.size, self.relocs, self.lines = name, flags, raw, size, relocs, lines

    def relocations(self):
        return [struct.unpack_from("<IIH", self.relocs, k) for k in range(0, len(self.relocs), 10)]


class Obj:
    def __init__(self, path=None):
        self.path, self.sections, self.symbols, self.by_index = path, [], [], {}
        if path:
            self.read(Path(path).read_bytes())

    def read(self, b):
        nsec, symptr, nsym = struct.unpack_from("<H", b, 2)[0], *struct.unpack_from("<II", b, 8)
        for i in range(nsec):
            o = 20 + i * 40
            size, rawptr, relptr, lineptr, nrel, nline, flags = struct.unpack_from("<IIIIHHI", b, o + 16)
            self.sections.append(Section(b[o:o + 8].rstrip(b"\0").decode("latin1"), flags, b[rawptr:rawptr + size] if rawptr else b"", size,
                                         b[relptr:relptr + nrel * 10], b[lineptr:lineptr + nline * 6]))
        strings = symptr + nsym * 18
        i = 0
        while i < nsym:
            o = symptr + i * 18
            start = strings + struct.unpack_from("<I", b, o + 4)[0] if b[o:o + 4] == bytes(4) else None
            name = b[start:b.index(0, start)] if start else b[o:o + 8].rstrip(b"\0")
            value, section, type_, storage, naux = struct.unpack_from("<IhHBB", b, o + 8)
            self.add(Symbol(i, name.decode("latin1"), value, section, type_, storage, b[o + 18:o + 18 + naux * 18]))
            i += 1 + naux

    def add(self, symbol):
        self.symbols.append(symbol)
        self.by_index[symbol.index] = symbol

    def drop_section(self, index):
        s = self.sections[index - 1]
        s.name, s.flags, s.raw, s.size, s.relocs, s.lines = ".drop", REMOVED, b"", 0, b"", b""
        for y in self.symbols:
            if y.section == index:
                y.aux = bytes(len(y.aux))

    def write(self, path):
        pos = 20 + len(self.sections) * 40
        headers, body = bytearray(), bytearray()
        for s in self.sections:
            pointers = []
            for part in (s.raw, s.relocs, s.lines):
                pointers.append(pos + len(body) if part else 0)
                body += part
            headers += s.name.encode("latin1").ljust(8, b"\0") + struct.pack(
                "<IIIIIIHHI", 0, 0, s.size, *pointers, len(s.relocs) // 10, len(s.lines) // 6, s.flags)
        table, strings = bytearray(), bytearray(4)
        for y in self.symbols:
            name = y.name.encode("latin1")
            if len(name) > 8:
                table += bytes(4) + struct.pack("<I", len(strings))
                strings += name + b"\0"
            else:
                table += name.ljust(8, b"\0")
            table += struct.pack("<IhHBB", y.value, y.section, y.type, y.storage, len(y.aux) // 18) + y.aux
        struct.pack_into("<I", strings, 0, len(strings))
        head = struct.pack("<HHIIIHH", 0x14c, len(self.sections), 0, pos + len(body), len(table) // 18, 0, 0)
        Path(path).write_bytes(head + headers + body + table + strings)


def make_object(path, section, relocs, defined):
    obj = Obj()
    obj.sections.append(section)
    selection = 2 if section.flags & COMDAT else 0
    obj.add(Symbol(0, section.name, 0, 1, 0, STATIC, struct.pack("<IHHIHB3x", section.size, len(relocs), 0, 0, 0, selection)))
    numbers = {}
    for name, offset in defined.items():
        numbers[name] = 2 + len(numbers)
        obj.add(Symbol(numbers[name], name, offset, 1, 0, EXTERNAL))
    table = bytearray()
    for offset, (name, kind) in sorted(relocs.items()):
        if name not in numbers:
            numbers[name] = 2 + len(numbers)
            obj.add(Symbol(numbers[name], name, 0, 0, 0, EXTERNAL))
        table += struct.pack("<IIH", offset, numbers[name], kind)
    section.relocs = bytes(table)
    obj.write(path)
