import bisect, itertools, struct
from collections import defaultdict
from pathlib import Path

from pecoff import COMDAT, EXTERNAL, FUNCTION_TYPE, STATIC, Obj, Section, make_object
from toolchain import DECOMP, msvc400

FUNCTION, IMPORT, THUNK = 1, 7, 12
DIR32 = 6
FOLDER = "build\\filecheck\\floor\\"
FLAGS = {".rdata": 0x40400040, ".data": 0xc0500040, ".bss": 0xc0500080}
PADDING_FLAGS = 0x40301040


class Item:
    def __init__(self, obj, index, symbol, offset, size, name, orig, duplicate):
        self.obj, self.index, self.symbol, self.offset, self.size = obj, index, symbol, offset, size
        self.name, self.orig, self.duplicate = name, orig, duplicate
        self.inferred = False

    def raw(self):
        return self.obj.sections[self.index - 1].raw[self.offset:self.offset + self.size] if self.index else b""

    def relocations(self):
        relocations = self.obj.sections[self.index - 1].relocations() if self.index else []
        return [r for r in relocations if self.offset <= r[0] < self.offset + self.size]


class Region:
    def __init__(self, items):
        self.start, self.end = items[0].orig, max(i.orig + i.size for i in items)
        self.image = bytearray(self.end - self.start) if any(any(i.raw()) or i.relocations() for i in items) else None
        self.defined, self.relocs = {}, {}


def placed_name(symbol, obj):
    return symbol.name if symbol.storage == EXTERNAL else "%s$%s" % (symbol.name, Path(obj.path).stem)


def gather(objects, addresses, retail):
    rdata, rdata_rva = retail.raw(".rdata"), retail.base + retail.sections[".rdata"].rva
    items, seen = [], set()
    for obj in objects:
        for index, section in enumerate(obj.sections, 1):
            if section.name not in (".data", ".bss") and not section.name.startswith(".rdata"):
                continue
            symbols = sorted((y for y in obj.symbols if y.section == index and y.storage in (EXTERNAL, STATIC) and y.name != section.name),
                             key=lambda y: y.value)
            here = []
            for y, following in zip(symbols, symbols[1:] + [None]):
                public = y.storage == EXTERNAL
                # reccmp's symbol column loses non-ASCII bytes.
                orig = addresses.get(y.name.encode("ascii", "ignore").decode()) if public else None
                here.append(Item(obj, index, y, y.value, (following.value if following else section.size) - y.value, placed_name(y, obj), orig,
                                 public and bool(section.flags & COMDAT) and y.name in seen))
                seen.add(y.name)
            known = next((i for i in here if i.orig is not None), None)
            if here and not known and section.name.startswith(".rdata") and not section.relocs and section.raw in rdata:
                known = here[0]
                known.orig = rdata_rva + rdata.index(section.raw) + known.offset
            for i in here:
                if known and i.orig is None:
                    i.orig, i.inferred = known.orig + i.offset - known.offset, True
            items += here
        for y in obj.symbols:
            if y.storage == EXTERNAL and y.section == 0 and y.value > 0:
                items.append(Item(obj, 0, y, 0, y.value, y.name, addresses.get(y.name), y.name in seen))
                seen.add(y.name)
    return items


def split_regions(placed, data_rows):
    starts = [i.orig for i in placed]

    def is_game(address):
        k = bisect.bisect_right(starts, address) - 1
        return k >= 0 and address < placed[k].orig + placed[k].size

    runtime = sorted(r.orig_addr for r in data_rows if not is_game(r.orig_addr))
    regions = [Region(list(g)) for _, g in itertools.groupby(placed, key=lambda i: bisect.bisect_right(runtime, i.orig))]
    if len(regions) != 4:
        raise SystemExit("expected the game's data in 4 runs around the runtime's, found %d" % len(regions))
    return regions


def place(placed, regions):
    exposed = []
    for item in placed:
        region = next(r for r in regions if r.start <= item.orig <= r.end)
        at = item.orig - region.start
        region.defined[item.name] = at
        if region.image is None:
            continue
        for k, c in enumerate(item.raw()):
            if c and region.image[at + k] not in (0, c):
                raise SystemExit("%s overlaps different bytes at 0x%08x" % (item.name, item.orig + k))
            region.image[at + k] |= c
        for offset, index, kind in item.relocations():
            if kind != DIR32:
                raise SystemExit("relocation type %d in %s" % (kind, item.name))
            target = item.obj.by_index[index]
            name = placed_name(target, item.obj)
            if target.storage != EXTERNAL:
                exposed.append((target, name))
            region.relocs.setdefault(at + offset - item.offset, (name, kind))
    return exposed


def rewrite(items, objects, exposed):
    for item in items:
        if item.index:
            item.obj.drop_section(item.index)
            item.symbol.undefine(item.name)
        else:
            item.symbol.value = 0
    for target, name in exposed:
        if target.storage != EXTERNAL:
            target.storage, target.name = EXTERNAL, name
    for obj in objects:
        obj.write(DECOMP / (FOLDER + Path(obj.path).name))


def patched_runtime(defined, lib):
    # Retail loads assert.obj after crt0msg.obj, but only __assert pulls it there and naming that keeps code retail drops.
    libcmt = msvc400() / "lib" / "libcmt.lib"
    member = next(n.strip() for n in lib("-list", libcmt).splitlines() if n.strip().lower().endswith("\\assert.obj"))
    copy, patched = FOLDER + "assert.obj", FOLDER + "libcmt.lib"
    lib("-extract:" + member, "-out:" + copy, libcmt)
    obj = Obj(DECOMP / copy)
    for y in obj.symbols:
        if y.name.startswith("__assertstring"):
            y.storage, public = EXTERNAL, y.name
        elif y.section > 0 and y.name in defined:
            obj.drop_section(y.section)
            y.undefine(y.name)
    obj.write(DECOMP / copy)
    (DECOMP / patched).unlink(missing_ok=True)
    lib(libcmt, "-remove:" + member, copy, "-out:" + patched)
    return patched, public


def with_relocation_padding(line, count):
    # LINK sizes .reloc from every relocation it reads, including those in COMDATs that -OPT:REF drops.
    path, name = FOLDER + "padding.obj", "_filecheck_padding"
    section = Section(".rdata", PADDING_FLAGS, bytes(4 * count), 4 * count)
    make_object(DECOMP / path, section, {4 * k: (name, DIR32) for k in range(count)}, {name: 0})
    return line._replace(objects=line.objects + [path])


def placeholder_objects(objects, holders, keep):
    # Data-only holders may leave the link; an object containing executable
    # code must stay even when every one of its data items is a holder.
    code = {Path(o.path) for o in objects if any(s.size and s.flags & 0x20000000 for s in o.sections)}
    return {Path(i.obj.path) for i in holders} - {Path(i.obj.path) for i in keep} - code


def discarded_input_data(items, referenced, live_symbols):
    # The preceding ordinary link, not the presence of a COFF reference, decides
    # whether a COMDAT/common is live. Leave unmapped discarded inputs untouched
    # so LINK can prune them again, rather than inventing retail addresses.
    groups = defaultdict(list)
    for item in items:
        groups[item.obj, item.index or item.name].append(item)
    discarded = []
    for group in groups.values():
        first = group[0]
        if first.index and not first.obj.sections[first.index - 1].flags & COMDAT:
            continue
        if any(i.orig is not None or i.symbol.storage != EXTERNAL or i.name in live_symbols for i in group):
            continue
        if any(i.name in referenced for i in group):
            discarded.extend(group)
    return discarded


def discarded_users(item, objects, live_symbols):
    # Who refers to an item the floor leaves out: [] when nothing does, the procedures when every referring
    # section is a COMDAT procedure the preceding link discarded, and None when the link keeps a referrer.
    # A static is visible only to its own object, by its symbol or by its section and an offset.
    procedures = []
    for obj in objects if item.symbol.storage == EXTERNAL else [item.obj]:
        for index, section in enumerate(obj.sections, 1):
            if section.name.startswith(".debug"):
                continue
            for offset, target, kind in section.relocations():
                y = obj.by_index.get(target)
                if kind != DIR32 or y is None:
                    continue
                if obj is item.obj and item.index and y.section == item.index:
                    at = y.value + struct.unpack_from("<I", section.raw, offset)[0]
                    if not item.offset <= at < item.offset + item.size:
                        continue
                elif item.symbol.storage != EXTERNAL or y.storage != EXTERNAL or y.name != item.symbol.name:
                    continue
                names = [f.name for f in obj.symbols if f.section == index and f.storage == EXTERNAL and f.type & 0xf0 == FUNCTION_TYPE]
                if not section.flags & COMDAT or not names or any(n in live_symbols for n in names):
                    return None
                procedures += [n for n in names if n not in procedures]
                break
    return procedures


def build_floor(line, rows, retail, lib, live_symbols):
    if not live_symbols:
        raise SystemExit("the floor requires the preceding link's nonempty public-symbol map")
    data_rows = [r for r in rows if r.entity_type not in (FUNCTION, IMPORT, THUNK)]
    addresses = {r.get("symbol"): r.orig_addr for r in data_rows if r.get("symbol")}
    objects = [Obj(DECOMP / p) for p in line.objects if p.lower().endswith(".obj")]
    items = gather(objects, addresses, retail)
    referenced = {o.by_index[index].name for o in objects for s in o.sections if not s.name.startswith(".debug")
                  for _, index, kind in s.relocations() if kind == DIR32 and index in o.by_index}
    # Layout holders are not retail data, so they stay off the link: the src/bss and src/common placeholders (zero
    # storage with no retail address that nothing refers to), whole units with the -INCLUDE: flags that keep the
    # communal ones; and public definitions nothing refers to whose address could only be inferred from a neighbor,
    # such as the copies RACELOAD.C keeps for the layout after its font names, by dropping their section once their
    # neighbors' bytes are read. Statics are referenced through their section, so they never count as unreferenced.
    # Zero storage with no retail address that only discarded procedures refer to, such as the error-name routine's
    # function-static buffer, stays off the link the same way and is reported apart: it is not a holder that nothing
    # refers to. The floor stops if the link keeps anything that refers to such storage.
    def holder(i):
        if i.duplicate or i.name in referenced:
            return False
        return (i.orig is None and not any(i.raw())) or (i.symbol.storage == EXTERNAL and (i.orig is None or i.inferred))

    discarded = discarded_input_data(items, referenced, live_symbols)
    items = [i for i in items if i not in discarded]
    holders = [i for i in items if holder(i)]
    keep = [i for i in items if i not in holders]
    placeholders = placeholder_objects(objects, holders, keep + discarded)
    unkept = {"-INCLUDE:" + i.name for i in holders}
    items = keep
    missing = [i.name for i in items if i.orig is None and not i.duplicate]
    if missing:
        raise SystemExit("no retail address for %s: LINK keeps a renamed global in an existing PDB, so run build.bat clean and try again" % ", ".join(missing))
    placed = sorted((i for i in items if not i.duplicate), key=lambda i: i.orig)
    regions = split_regions(placed, data_rows)
    exposed = place(placed, regions)
    left_out, orphaned = [], {}
    for i in holders:
        if Path(i.obj.path) not in placeholders:
            users = discarded_users(i, objects, live_symbols)
            if users is None:
                raise SystemExit("no retail address for %s, and the link keeps something that refers to it" % i.name)
            if i.index:
                i.obj.drop_section(i.index)
            i.symbol.storage = STATIC
            if users:
                orphaned[i.name.lstrip("_")] = users
            else:
                left_out.append(i.name.lstrip("_"))
    rewrite(items, objects, exposed)

    made = []
    for k, region in enumerate(regions):
        name = ".bss" if region.image is None else retail.section_at(region.start - retail.base).name
        made.append(FOLDER + "region%d.obj" % k)
        section = Section(name, FLAGS[name], bytes(region.image or b""), region.end - region.start)
        make_object(DECOMP / made[-1], section, region.relocs, region.defined)
    late = FOLDER + "late.lib"
    (DECOMP / late).unlink(missing_ok=True)
    # The last region follows the runtime's .bss, so its object comes out of a library searched after libcmt.lib.
    lib("-out:" + late, made[-1])
    patched, public = patched_runtime({n for r in regions for n in r.defined}, lib)
    flags = [g for f in line.flags if f not in unkept for g in ([f, "-INCLUDE:" + public] if f == "-INCLUDE:__FF_MSGBANNER" else [f])]
    return line._replace(objects=made[:-1] + [FOLDER + Path(p).name if p.lower().endswith(".obj") else p for p in line.objects
                                             if Path(DECOMP / p) not in placeholders],
                         flags=flags + ["-NODEFAULTLIB:LIBCMT"],
                         libs=[patched if n.lower() == "libcmt.lib" else n for n in line.libs] + [late]), left_out, orphaned, {i.name for i in discarded}
