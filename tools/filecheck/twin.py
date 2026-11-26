import collections, struct

from pecoff import HIGHLOW, Image

LINE_NUMBERS_STRIPPED = 0x0004
DEBUG_TYPES = {1: "COFF", 2: "CodeView", 3: "FPO", 4: "MISC"}
CODEVIEW, FPO, MISC = 2, 3, 4
DEBUG_TYPES_LINKED = (CODEVIEW, FPO, MISC)
Record = collections.namedtuple("Record", "kind size address pointer")


class Mismatch(Exception):
    pass


def require(condition, message):
    if not condition:
        raise Mismatch(message)


def relocation_blocks(image):
    rva, size = image.directories[5]
    at, end, blocks = image.offset(rva), image.offset(rva) + size, []
    while at < end:
        page, length = struct.unpack_from("<II", image.data, at)
        if not length:
            break
        blocks.append((page, list(struct.unpack_from("<%dH" % ((length - 8) // 2), image.data, at + 8))))
        at += length
    return blocks


def sites(image):
    return [page + (w & 0xfff) for page, words in relocation_blocks(image) for w in words if w >> 12 == HIGHLOW]


class Twin:
    def __init__(self, shipping, twin):
        self.shipping = shipping if isinstance(shipping, Image) else Image(shipping)
        self.twin = twin if isinstance(twin, Image) else Image(twin)
        ship, twin = self.shipping, self.twin
        require(ship.directories[6] == (0, 0), "the shipping exe has a debug directory")
        require(list(ship.sections) == list(twin.sections), "section lists differ: %s, %s" % (list(ship.sections), list(twin.sections)))
        self.rdata = ship.sections[".rdata"]
        directory, self.directory_size = twin.directories[6]
        require(directory == twin.sections[".rdata"].rva, "the twin's debug directory does not lead .rdata")
        require(self.directory_size and self.directory_size % 28 == 0, "debug directory size %d" % self.directory_size)
        self.shift = twin.sections[".rdata"].vsize - self.rdata.vsize
        require(self.directory_size <= self.shift < self.directory_size + 8,
                "the twin's .rdata grows by %d bytes for a %d-byte directory" % (self.shift, self.directory_size))
        at = twin.offset(directory)
        padding = twin.data[at + self.directory_size:at + self.shift]
        require(padding == bytes(len(padding)), "nonzero bytes between the debug directory and .rdata's contents")
        self.padding = len(padding)
        self.records = [Record(*struct.unpack_from("<IIII", twin.data, at + 28 * k + 12)) for k in range(self.directory_size // 28)]
        self.fixups = [s for s in sites(ship) if self.in_rdata(self.target(s))]
        self.changed = collections.Counter()
        self._records()
        self._headers()
        for name in ship.sections:
            self._section(name)
        self._overlay()

    def in_rdata(self, rva):
        return self.rdata.rva <= rva < self.rdata.rva + self.rdata.vsize

    def target(self, site):
        return struct.unpack_from("<I", self.shipping.data, self.shipping.offset(site))[0] - self.shipping.base

    def shipping_address(self, address):
        rva, twin = address - self.twin.base, self.twin.sections[".rdata"]
        if twin.rva <= rva < twin.rva + twin.vsize:
            if rva < twin.rva + self.shift:
                raise Mismatch("0x%08x is in the twin's debug directory, which the shipping exe does not have" % address)
            return address - self.shift
        return address

    def _headers(self):
        ship, twin = self.shipping, self.twin
        first = min(s.rawptr for s in ship.sections.values())
        require(first == min(s.rawptr for s in twin.sections.values()), "the headers differ in size")
        expected = bytearray(ship.data[:first])
        pe = struct.unpack_from("<I", expected, 0x3c)[0]
        flags = struct.unpack_from("<H", expected, pe + 22)[0]
        require(flags & LINE_NUMBERS_STRIPPED, "the shipping exe is not marked line-number-stripped")
        struct.pack_into("<H", expected, pe + 22, flags & ~LINE_NUMBERS_STRIPPED)
        struct.pack_into("<II", expected, pe + 24 + 96 + 6 * 8, twin.sections[".rdata"].rva, self.directory_size)
        header = pe + 24 + struct.unpack_from("<H", expected, pe + 20)[0] + 40 * list(ship.sections).index(".rdata")
        struct.pack_into("<I", expected, header + 8, self.rdata.vsize + self.shift)
        wrong = [k for k in range(first) if expected[k] != twin.data[k]]
        require(not wrong, "header bytes differ beyond the debug flag, directory and .rdata size: %s" % ", ".join("0x%x" % k for k in wrong[:8]))

    def _section(self, name):
        ship, twin = self.shipping, self.twin
        a, b = ship.sections[name], twin.sections[name]
        require((a.rva, a.rawsize, a.rawptr) == (b.rva, b.rawsize, b.rawptr), "%s is placed differently" % name)
        require(name == ".rdata" or a.vsize == b.vsize, "%s has a different size" % name)
        raw = bytearray(ship.raw(name))
        for site in self.fixups:
            if a.rva <= site < a.rva + a.rawsize:
                at = site - a.rva
                before = raw[at:at + 4]
                struct.pack_into("<I", raw, at, struct.unpack_from("<I", raw, at)[0] + self.shift)
                self.changed[name] += sum(x != y for x, y in zip(before, raw[at:at + 4]))
        if name == ".rdata":
            require(not any(raw[a.rawsize - self.shift:]), ".rdata's contents would not fit the twin's section")
            raw = bytearray(twin.raw(name)[:self.shift]) + raw[:a.rawsize - self.shift]
        elif name == ".reloc":
            raw = self._relocations(raw)
        wrong = [a.rva + k for k, (x, y) in enumerate(zip(raw, twin.raw(name))) if x != y]
        require(not wrong, "%s differs beyond the mapping at %s" % (name, ", ".join("0x%08x" % (ship.base + r) for r in wrong[:8])))

    def _relocations(self, raw):
        out, at = bytearray(), 0
        for page, words in relocation_blocks(self.shipping):
            moved = []
            for w in words:
                if w >> 12 == HIGHLOW and self.in_rdata(page + (w & 0xfff)):
                    require((w & 0xfff) + self.shift < 0x1000, "a moved .rdata fixup site leaves its page")
                    w += self.shift
                moved.append(w)
            out += struct.pack("<II%dH" % len(moved), page, 8 + 2 * len(moved), *moved)
            at += 8 + 2 * len(words)
        return out + raw[at:]

    def _records(self):
        kinds = [r.kind for r in self.records]
        require(sorted(kinds) == sorted(DEBUG_TYPES_LINKED), "the twin's debug records are %s, not one each of %s" % (
            ", ".join(DEBUG_TYPES.get(k, str(k)) for k in kinds), ", ".join(DEBUG_TYPES[k] for k in sorted(DEBUG_TYPES_LINKED))))
        data = self.twin.data
        for r in self.records:
            require(r.address == 0, "the twin maps a debug record")
            require(r.size and r.pointer + r.size <= len(data), "a %s record lies outside the twin" % DEBUG_TYPES[r.kind])
            body = data[r.pointer:r.pointer + r.size]
            if r.kind == MISC:
                kind, length, unicode = struct.unpack_from("<IIB", body, 0)
                require(r.size >= 16 and r.size % 4 == 0, "the MISC record is %d bytes" % r.size)
                require((kind, length, unicode) == (1, r.size, 0), "the MISC record is not an ANSI exe name filling its record")
                name = body[12:]
                require(0 in name and name.index(0) and not any(name[name.index(0):]), "the MISC record's exe name is not one string")
            elif r.kind == FPO:
                require(r.size % 16 == 0, "the FPO record is %d bytes, not whole 16-byte entries" % r.size)
            elif r.kind == CODEVIEW:
                require(r.size > 17 and body[:4] == b"NB10", "the CodeView record is not an NB10 PDB reference")
                offset, age = struct.unpack_from("<I", body, 4)[0], struct.unpack_from("<I", body, 12)[0]
                require(offset == 0 and age, "the CodeView record's offset or age is wrong")
                require(body.index(0, 16) == r.size - 1, "the CodeView record's PDB path is not one string ending the record")

    def _overlay(self):
        ship, twin = self.shipping, self.twin
        end = max(s.rawptr + s.rawsize for s in ship.sections.values())
        require(len(ship.data) == end, "the shipping exe has %d bytes after its last section" % (len(ship.data) - end))
        pe = struct.unpack_from("<I", twin.data, 0x3c)[0]
        alignment = struct.unpack_from("<I", twin.data, pe + 24 + 36)[0]
        at = end
        for r in sorted(self.records, key=lambda r: r.pointer):
            require(r.pointer == (at + 3) & ~3, "the %s record starts at %d, not at %d" % (DEBUG_TYPES[r.kind], r.pointer, (at + 3) & ~3))
            at = r.pointer + r.size
        expected = -(-at // alignment) * alignment
        require(len(twin.data) == expected, "the twin is %d bytes; its debug records end at %d, padded to %d" % (
            len(twin.data), at, expected))
        require(not any(twin.data[at:]), "the twin's final padding is not zero")
        self.overlay = len(twin.data) - end

    def summary(self):
        where = collections.Counter(next(n for n, s in self.shipping.sections.items() if s.rva <= f < s.rva + s.rawsize) for f in self.fixups)
        records = ", ".join("%s %s" % (DEBUG_TYPES.get(r.kind, r.kind), format(r.size, ",")) for r in self.records)
        return ("Debug twin: the shipping exe plus a debug directory of %d bytes and %d of padding at the head of .rdata, listing %s "
                "in its %s-byte tail. Everything in .rdata sits %d bytes later in the twin, and so do the values of the %d of %s fixups "
                "that point into it (%s), which changes %s. No other byte of either file differs." % (
                    self.directory_size, self.padding, records, format(self.overlay, ","), self.shift, len(self.fixups),
                    format(len(sites(self.shipping)), ","), ", ".join("%d in %s" % (n, s) for s, n in sorted(where.items())),
                    ", ".join("%d bytes in %s" % (n, s) for s, n in sorted(self.changed.items()))))
