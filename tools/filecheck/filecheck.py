import argparse, bisect, collections, hashlib, re, shutil, subprocess, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "regmodel"))
from floor import FOLDER, FUNCTION, IMPORT, THUNK, build_floor, with_relocation_padding
from pecoff import COMDAT, EXTERNAL, FUNCTION_TYPE, STATIC, Image, Obj, differences, whole_file_differences
from toolchain import DECOMP, environment, msvc400, retail as configured_retail
from twin import Mismatch, Twin

BUILD = DECOMP / "build"
SHIPPING = BUILD / "ROADRASH.EXE"
TWIN = BUILD / "debug" / "ROADRASH.EXE"
OUT = BUILD / "filecheck"
OUT_NAME = "build\\filecheck\\"
RUNTIME_START = 0x455d90
STRING = 4
Entry = collections.namedtuple("Entry", "orig name symbol recomp is_function")
Line = collections.namedtuple("Line", "objects flags libs")


def run(args, **kw):
    r = subprocess.run([str(a) for a in args], capture_output=True, text=True, errors="replace", **kw)
    if r.returncode:
        raise SystemExit("%s failed\n%s%s" % (Path(str(args[0])).name, r.stdout, r.stderr))
    return r.stdout + r.stderr


def database(retail, pinned):
    try:
        from reccmp.compare import Compare
        from reccmp.project.detect import GhidraConfig, RecCmpTarget, ReportConfig
    except ImportError:
        raise SystemExit("reccmp not found: run this with .venv\\Scripts\\python.exe, as the README describes")
    target = RecCmpTarget(target_id="ROADRASH", filename="ROADRASH.EXE", sha256=pinned, encoding=None, source_paths=(DECOMP / "src",),
                          ghidra_config=GhidraConfig(), report_config=ReportConfig(), original_path=retail,
                          recompiled_path=TWIN, recompiled_pdb=TWIN.with_suffix(".pdb"))
    return list(Compare.from_target(target)._db.get_matches())


def link_line(expand_archives=False):
    text = (DECOMP / "Makefile").read_text(errors="replace").replace("\\\n", " ")
    macros = dict(re.findall(r"^(\w+)[ \t]*=[ \t]*(.*)$", text, re.M))

    def expand(s):
        while "$(" in s:
            s = re.sub(r"\$\((\w+)\)", lambda m: macros.get(m.group(1), ""), s)
        return s.replace("$$", "$")

    tokens = [t for pattern in (r"^@set LINK=(.*)$", r"^@link\.exe (.*)$") for t in expand(re.search(pattern, text, re.M).group(1)).split()]
    objects = [t for t in tokens if t[0] != "-" and t.lower().endswith((".obj", ".res"))]
    libraries = [t for t in tokens if t[0] != "-" and t.lower().endswith(".lib")]
    if expand_archives:
        # The ordered auxiliary link needs individual COFF inputs. Native object
        # libraries such as DCL.lib keep their original inputs in the Makefile;
        # use those unchanged objects here, not extracted or rewritten members.
        rules = {expand(target).lower(): expand(deps).split() for target, deps in
                 re.findall(r"^([^\s:]+\.lib):([^\n]*)$", text, re.M)}
        for library in libraries[:]:
            members = [p for p in rules.get(library.lower(), []) if p.lower().endswith(".obj")]
            if members:
                objects.extend(members)
                libraries.remove(library)
    return Line(objects, [t for t in tokens if t[0] == "-" and not t.startswith(("-DEBUG", "-PDB:", "-OUT:"))], libraries)


def plain(symbol):
    return re.match(r"[_@]?([^@]+)", symbol).group(1)


def make_statics_public(line):
    # LINK ignores a static named in an -ORDER list, with LNK4037.
    objects = {p: Obj(DECOMP / p) for p in line.objects if p.lower().endswith(".obj")}
    taken = {y.name for o in objects.values() for y in o.symbols if y.storage == EXTERNAL and y.section > 0}
    statics, paths = collections.defaultdict(list), []
    (OUT / "obj").mkdir(exist_ok=True)
    for path in line.objects:
        obj, changed = objects.get(path), False
        for y in obj.symbols if obj else ():
            if y.storage == STATIC and y.type & 0xf0 == FUNCTION_TYPE and y.section > 0 and obj.sections[y.section - 1].flags & COMDAT:
                name = plain(y.name)
                statics[name].append(y.name.replace(name, name + "$" + Path(path).stem) if y.name in taken else y.name)
                y.name, y.storage, changed = statics[name][-1], EXTERNAL, True
                taken.add(y.name)
        if changed:
            path = OUT_NAME + "obj\\" + Path(path).name
            obj.write(DECOMP / path)
        paths.append(path)
    return line._replace(objects=paths), statics, taken


def code_entries(rows, statics, defined):
    out = []
    for r in sorted((r for r in rows if r.entity_type in (FUNCTION, THUNK)), key=lambda r: r.recomp_addr):
        symbol = r.get("symbol") or (statics[r.name].pop(0) if statics.get(r.name) else None)
        if r.entity_type == FUNCTION and r.orig_addr < RUNTIME_START and symbol not in defined:
            raise SystemExit("no object defines %s: LINK keeps a renamed function in an existing PDB, so run build.bat clean and try again" % symbol)
        if symbol:
            out.append(Entry(r.orig_addr, r.name, symbol, r.recomp_addr, r.entity_type == FUNCTION))
    return sorted(out)


def write_order(entries):
    # LINK puts the leading underscore back on a name in an -ORDER list.
    names = [e.symbol[1:] if e.symbol[0] == "_" else e.symbol for e in entries if e.orig < RUNTIME_START]
    (OUT / "order.txt").write_text("".join(n + "\n" for n in names))
    return "-ORDER:@" + OUT_NAME + "order.txt"


def import_libraries(line, table, lib):
    spelled = {dll.upper(): dll for dll, _, _ in table}
    hints = {i.key: i.hint for _, _, items in table for i in items}
    libs = []
    for name in line.libs:
        source = DECOMP / "src" / (Path(name).stem + ".DEF")
        if not source.exists():
            libs.append(name)
            continue
        head, exports = source.read_text().split("EXPORTS")
        # A hint is the export's position in the sorted list, so names that sort first pad it to retail's.
        padding = "".join("    A%d\n" % k for x in exports.split() for k in range(hints.get(x, 0)))
        (OUT / source.name).write_text("LIBRARY %s\nEXPORTS\n%s%s" % (spelled[head.split()[1].upper()], padding, exports.lstrip()))
        libs.append(OUT_NAME + Path(name).name)
        lib("-machine:ix86", "-def:" + OUT_NAME + source.name, "-out:" + libs[-1])
    return line._replace(libs=libs)


def linker_environment():
    tools, linker, temporary = msvc400(), OUT / "linkbin", OUT / "tmp"
    linker.mkdir(exist_ok=True)
    temporary.mkdir(exist_ok=True)
    # LINK sorts imports with MSVCRT40's qsort, and the system's forwarder orders equal keys differently.
    for name in ("bin/link.exe", "bin/mspdb40.dll", "redist/msvcrt40.dll"):
        shutil.copy2(tools / name, linker)
    env = environment()
    env["PATH"] = str(linker) + ";" + env["PATH"]
    env["TMP"] = env["TEMP"] = str(temporary)
    return env


def link(line, env, folder, includes, order):
    name = str(folder.relative_to(DECOMP)) + "\\ROADRASH."
    args = [OUT / "linkbin" / "link.exe"] + includes + line.flags + [order, "-MAP:" + name + "map", "-OUT:" + name + "EXE"] + line.libs
    log = run(args, cwd=DECOMP, env=dict(env, LINK=" ".join(line.objects)))
    (folder / "link.log").write_text(log, errors="replace")
    return folder / "ROADRASH.EXE"


def link_in_retail_import_order(line, env, folder, table, symbols, order):
    load_order = {}
    for dll, dll_rva, items in table:
        # A name string after its DLL's own was loaded in a later library pass, for the runtime, and needs no -INCLUDE.
        named = sorted((i for i in items if i.name_rva and i.name_rva < dll_rva), key=lambda i: i.name_rva)
        load_order[dll.upper()] = [symbols[dll.upper(), i.key] for i in named or items]
    unnamed = {dll.upper(): [symbols[dll.upper(), i.key] for i in items] for dll, _, items in table if not items[0].name_rva}
    for _ in range(4):
        exe = link(line, env, folder, ["-INCLUDE:" + n for names in load_order.values() for n in names], order)
        settled = True
        for dll, _, items in Image(exe).imports():
            dll, slots = dll.upper(), [symbols[dll.upper(), i.key] for i in items]
            if dll in unnamed and slots != unnamed[dll]:
                # Ordinals leave no name strings to show load order, but the sort moves equal keys by position alone.
                position = {n: k for k, n in enumerate(load_order[dll])}
                for place, n in enumerate(slots):
                    load_order[dll][position[n]] = unnamed[dll][place]
                settled = False
        if settled:
            break
    log = (folder / "link.log").read_text()
    if log:
        print(log)
    return exe


def read_map(path):
    addresses = {}
    for m in re.finditer(r"^ \d{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{8})", path.read_text(encoding="latin1"), re.M):
        addresses.setdefault(m.group(1), int(m.group(2), 16))
    return addresses


def print_row(label, cells, game, runtime):
    print("%-30s" % label + "".join("%9s" % c for c in cells) + "%16s%12s" % (game, runtime))


def measure(label, exe, retail, entries, addresses):
    image = Image(exe)
    diff = differences(retail, image)
    total = sum(len(v) for v in diff.values())

    def at_retail(game):
        here = [e for e in entries if e.is_function and (e.orig < RUNTIME_START) == game]
        return "%s of %s" % (format(sum(1 for e in here if addresses.get(e.symbol) == e.orig), ","), format(len(here), ","))

    counts = [len(image.data)] + [len(v) for v in diff.values()] + [total]
    cells = [format(n, ",") for n in counts] + ["%.2f%%" % (100.0 * total / len(retail.data)), format(whole_file_differences(retail, image), ",")]
    print_row(label, cells, at_retail(True), at_retail(False))
    return diff


def stamped_times(exe, retail):
    image, data = Image(exe), bytearray(Path(exe).read_bytes())
    ours, theirs = image.time_fields(), retail.time_fields()
    if len(ours) != len(theirs):
        raise SystemExit("%d time fields here, %d in retail" % (len(ours), len(theirs)))
    for a, b in zip(ours, theirs):
        data[a:a + 4] = retail.data[b:b + 4]
    return bytes(data), len(ours)


def list_differences(diff, retail, rows, sections, everything):
    owners = sorted((r.orig_addr, "(string)" if r.entity_type == STRING else plain(r.name)) for r in rows if r.entity_type != IMPORT)
    starts = [o[0] for o in owners]
    fixups = retail.fixups()
    counts, outside, first = collections.Counter(), collections.Counter(), {}
    for rva in (rva for s in sections for rva in diff[s]):
        k = bisect.bisect_right(starts, retail.base + rva) - 1
        counts[k] += 1
        outside[k] += rva not in fixups
        first.setdefault(k, retail.base + rva)
    print("\n%d entries differ in %s, %d of them only in fixups, the addresses retail's .reloc marks%s:" % (
        len(counts), " ".join(sections), len(counts) - len(+outside), "" if everything else " (--all lists those too)"))
    for k in sorted(counts):
        if outside[k] or everything:
            print("  0x%08x %-36s %6s bytes, %6s outside fixups, first at 0x%08x" % (
                starts[k], owners[k][1], format(counts[k], ","), format(outside[k], ","), first[k]))


def main():
    parser = argparse.ArgumentParser(description="Link the tree's objects again with functions and imports in retail's order, "
                                                 "and compare the whole file with retail.")
    parser.add_argument("--retail", help="retail ROADRASH.EXE; default: the path in reccmp-user.yml")
    parser.add_argument("--floor", action="store_true", help="link a third exe with the game's data at its retail addresses too")
    parser.add_argument("--all", action="store_true", help="also list the entries that differ only in fixups")
    args = parser.parse_args()
    retail_path = Path(args.retail) if args.retail else configured_retail()
    pinned = re.search(r"sha256:\s*(\w+)", (DECOMP / "reccmp-project.yml").read_text()).group(1)
    if hashlib.sha256(retail_path.read_bytes()).hexdigest() != pinned:
        raise SystemExit("%s is not the reference executable: its SHA-256 differs from reccmp-project.yml" % retail_path)

    run(["cmd.exe", "/c", DECOMP / "build.bat"], cwd=DECOMP)
    OUT.mkdir(exist_ok=True)
    try:
        pair = Twin(SHIPPING, TWIN)
    except Mismatch as e:
        raise SystemExit("The shipping exe and its debug twin differ beyond the twin's debug directory: %s" % e)
    rows = database(retail_path, pinned)
    retail = Image(retail_path)
    table = retail.imports()
    env = linker_environment()
    lib = lambda *a: run([msvc400() / "bin" / "lib.exe", "-nologo", *a], cwd=DECOMP, env=env)
    line, statics, defined = make_statics_public(link_line(expand_archives=True))
    line = import_libraries(line, table, lib)
    entries = code_entries(rows, statics, defined)
    order = write_order(entries)
    symbols = {(r.name.split("::")[0].upper(), r.name.split("::")[1]): r.get("symbol") for r in rows if r.entity_type == IMPORT}

    print("Retail: %s bytes. Differing bytes are counted section by section, at the same offset, over the shorter raw size.\n"
          "\"complete\" compares the two files offset by offset and counts every byte of a size gap as different.\n"
          "The normal build is the shipping exe, linked like retail without debug information. Its debug twin is the same link with\n"
          "-DEBUG, kept for the PDB that reccmp reads; its scores are the twin's.\n"
          % format(len(retail.data), ","))
    print_row("", ["file size", *retail.sections, "headers", "total", "of file", "complete"], "game at retail", "runtime")
    measure("normal build, shipping exe", SHIPPING, retail, entries, {e.symbol: pair.shipping_address(e.recomp) for e in entries})
    measure("debug twin, for reccmp", TWIN, retail, entries, {e.symbol: e.recomp for e in entries})
    exe = link_in_retail_import_order(line, env, OUT, table, symbols, order)
    diff = measure("retail code order", exe, retail, entries, read_map(OUT / "ROADRASH.map"))
    sections = [".text"]
    notes = [pair.summary()]
    if args.floor:
        folder = DECOMP / FOLDER
        folder.mkdir(exist_ok=True)
        floor, left_out, orphaned, discarded = build_floor(line, rows, retail, lib, read_map(OUT / "ROADRASH.map"))
        if left_out:
            notes.append("Left off the floor link as layout holders, not retail data: %s. Nothing refers to them and they have no retail "
                         "address of their own." % ", ".join(left_out))
        exe = link_in_retail_import_order(floor, env, folder, table, symbols, order)
        addresses = read_map(folder / "ROADRASH.map")
        if orphaned:
            kept = sorted({n for names in orphaned.values() for n in names} & addresses.keys())
            if kept:
                raise SystemExit("the floor link keeps %s, whose storage it left out" % ", ".join(kept))
            notes.append("Left off the floor link as storage of procedures both links discard: %s. It is zero storage with no retail "
                         "address of its own and nothing else refers to it, so the floor has no data to place for it." % ", ".join(
                             "%s (referred to only by %s)" % (name, ", ".join(names)) for name, names in sorted(orphaned.items())))
        if discarded & addresses.keys():
            raise SystemExit("unmapped data survived the floor link: %s" % ", ".join(sorted(discarded & addresses.keys())))
        if discarded:
            notes.append("Left %d unmapped COMDAT/common data definitions unchanged; both links discard them." % len(discarded))
        diff = measure("retail data layout too", exe, retail, entries, addresses)
        missing = (retail.sections[".reloc"].vsize - Image(exe).sections[".reloc"].vsize) // 2
        if missing > 0:
            exe = link_in_retail_import_order(with_relocation_padding(floor, missing), env, folder, table, symbols, order)
            addresses = read_map(folder / "ROADRASH.map")
            diff = measure("+ unreferenced .reloc padding", exe, retail, entries, addresses)
            notes.append("Padding, not recovered source: retail's .reloc is sized for %d more fixups than this link reads, so the link adds "
                         "an unreferenced table of %d pointers,\nwhich LINK counts and -OPT:REF drops." % (missing, missing))
        stamped, fields = stamped_times(exe, retail)
        diff = measure("+ times stamped after the link", stamped, retail, entries, addresses)
        notes.append("Stamped after the link, not reproduced by it: the link time and %d resource directory times, %d bytes, read from retail "
                     "into a copy in memory." % (fields - 1, fields * 4))
        same = stamped == retail.data
        notes.append("Complete file after both: %s (SHA-256 %s)." % ("identical to retail" if same else "%s bytes differ" % format(
            whole_file_differences(retail, Image(stamped)), ","), hashlib.sha256(stamped).hexdigest()))
        sections = [".text", ".rdata", ".data", ".idata", ".rsrc", ".reloc"]
    list_differences(diff, retail, rows, sections, args.all)
    if notes:
        print("\n" + "\n".join(notes))


if __name__ == "__main__":
    main()
