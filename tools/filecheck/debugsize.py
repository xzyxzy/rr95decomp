import argparse, re, shutil, struct, subprocess, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "regmodel"))
from filecheck import link_line
from pecoff import HIGHLOW, Image, differences
from toolchain import DECOMP, environment, msvc400, retail as configured_retail

OUT = DECOMP / "build" / "debugsize"
TYPES = {1: "COFF", 2: "CodeView", 3: "FPO", 4: "MISC", 5: "exception", 6: "fixup", 7: "OMAP to source", 8: "OMAP from source"}
PDB_MAGIC = b"Microsoft C/C++ program database 2.00\r\n\x1aJG\0\0"
LISTED = [
    ("makefile", "-DEBUG"),
    ("debugtype-cv", "-DEBUG -DEBUGTYPE:CV"),
    ("debugtype-coff", "-DEBUG -DEBUGTYPE:COFF"),
    ("debugtype-both", "-DEBUG -DEBUGTYPE:BOTH"),
    ("release", "-DEBUG -RELEASE"),
    ("profile", "-DEBUG -PROFILE"),
    ("pdb-none", "-DEBUG -PDB:NONE"),
    ("no-debug", ""),
]
UNLISTED = [
    ("debug-notmapped", "-DEBUG:NOTMAPPED"),
    ("debug-mapped", "-DEBUG:MAPPED"),
    ("debug-full", "-DEBUG:FULL"),
    ("debug-partial", "-DEBUG:PARTIAL"),
    ("debug-minimal", "-DEBUG:MINIMAL"),
    ("debug-none", "-DEBUG:NONE"),
    ("debugtype-fixup", "-DEBUG -DEBUGTYPE:FIXUP"),
    ("debugtype-fpo", "-DEBUG -DEBUGTYPE:FPO"),
    ("debugtype-misc", "-DEBUG -DEBUGTYPE:MISC"),
    ("debugtype-cv-fixup", "-DEBUG -DEBUGTYPE:CV,FIXUP"),
    ("debugtype-cv-fpo", "-DEBUG -DEBUGTYPE:CV,FPO"),
    ("debugtype-cv-misc", "-DEBUG -DEBUGTYPE:CV,MISC"),
    ("debugtype-fpo-misc", "-DEBUG -DEBUGTYPE:FPO,MISC"),
    ("partial-cv", "-DEBUG:PARTIAL -DEBUGTYPE:CV"),
    ("minimal-cv", "-DEBUG:MINIMAL -DEBUGTYPE:CV"),
]


def link(index, options, line, env):
    folder = OUT / ("%02d" % index)
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    name = "build\\debugsize\\%02d\\ROADRASH." % index
    pdb = [] if "-PDB:" in options else ["-PDB:" + name + "pdb"]
    args = [str(DECOMP / "build/linkbin/link.exe")] + line.flags + options.split() + pdb + ["-OUT:" + name + "EXE"] + line.libs
    r = subprocess.run(args, cwd=DECOMP, env=dict(env, LINK=" ".join(line.objects)), capture_output=True, text=True, errors="replace")
    log = r.stdout + r.stderr
    (folder / "link.log").write_text(log, errors="replace")
    pdbs = [p for p in folder.iterdir() if p.suffix.lower() == ".pdb"]
    if pdbs and pdbs[0].name != "ROADRASH.pdb":
        pdbs[0].rename(folder / "ROADRASH.pdb")
    exe = folder / "ROADRASH.EXE"
    return folder, (exe if r.returncode == 0 and exe.exists() else None), log


def debug_entries(image):
    rva, size = image.directories[6]
    if not size:
        return None, []
    at = image.offset(rva)
    return rva, [struct.unpack_from("<IIHHIIII", image.data, at + 28 * k)[4:] for k in range(size // 28)]


def codeview(image, entries):
    for typ, size, _, ptr in entries:
        record = image.data[ptr:ptr + size]
        if typ == 2 and record[:4] == b"NB10":
            signature, age = struct.unpack_from("<II", record, 8)
            return signature, age, record[16:].split(b"\0")[0].decode("latin1")
    return None


def pdb_signature(path):
    data = path.read_bytes()
    if not data.startswith(PDB_MAGIC):
        return None
    page, root_size = struct.unpack_from("<I", data, 44)[0], struct.unpack_from("<I", data, 52)[0]
    pages = struct.unpack_from("<%dH" % -(-root_size // page), data, 60)
    root = b"".join(data[p * page:(p + 1) * page] for p in pages)[:root_size]
    count = struct.unpack_from("<H", root, 0)[0]
    sizes = [struct.unpack_from("<I", root, 4 + 8 * k)[0] for k in range(count)]
    at, streams = 4 + 8 * count, []
    for size in sizes:
        n = 0 if size == 0xffffffff else -(-size // page)
        streams.append(struct.unpack_from("<%dH" % n, root, at))
        at += 2 * n
    info = b"".join(data[p * page:(p + 1) * page] for p in streams[1])
    return struct.unpack_from("<II", info, 4)


def rdata_shift(image, retail):
    ours, theirs = image.raw(".rdata"), retail.raw(".rdata")
    return next((d for d in range(len(ours) - 64) if ours[d:d + 64] == theirs[:64]), None)


def fixup_sites(image):
    rva, size = image.directories[5]
    at, end, sites = image.offset(rva), image.offset(rva) + size, []
    while at < end:
        page, block = struct.unpack_from("<II", image.data, at)
        if not block:
            break
        sites += [page + (w & 0xfff) for w in struct.unpack_from("<%dH" % ((block - 8) // 2), image.data, at + 8) if w >> 12 == HIGHLOW]
        at += block
    return sites


def drift(base, other, base_shift, other_shift):
    """Bytes that differ from the first link outside fixup sites and time stamps, and fixups that moved by anything but the
    .rdata shift. .rdata is compared from where retail's content starts in each link."""
    rdata, move = base.sections[".rdata"], other_shift - base_shift
    sites = fixup_sites(base)
    covered = {s + k for s in sites for k in range(4)}
    for at in base.time_fields():
        s = next((s for s in base.sections.values() if s.rawptr <= at < s.rawptr + s.rawsize), None)
        if s:
            covered.update(s.rva + at - s.rawptr + k for k in range(4))
    shifted = lambda rva: rdata.rva + base_shift <= rva < rdata.rva + rdata.vsize
    outside, wrong = 0, 0
    for s in base.sections.values():
        if s.name not in other.sections or s.name == ".reloc":
            continue
        a, b = base.raw(s.name), other.raw(s.name)
        start = base_shift if s.name == ".rdata" else 0
        b = b[other_shift:] if s.name == ".rdata" else b
        a = a[start:]
        outside += sum(1 for k, (x, y) in enumerate(zip(a, b)) if x != y and s.rva + start + k not in covered)
    for site in sites:
        a = struct.unpack_from("<I", base.data, base.offset(site))[0]
        b = struct.unpack_from("<I", other.data, other.offset(site + move if shifted(site) else site))[0]
        wrong += b - a != (move if shifted(a - base.base) else 0)
    return outside, wrong, len(sites)


def report(folder):
    (folder / "reccmp-build.yml").write_text("project: ../../..\ntargets:\n  ROADRASH:\n    path: ROADRASH.EXE\n    pdb: ROADRASH.pdb\n")
    r = subprocess.run([sys.executable, "-m", "reccmp.tools.asmcmp", "--target", "ROADRASH"], cwd=folder, capture_output=True, text=True, errors="replace")
    (folder / "reccmp.txt").write_text(r.stdout + r.stderr, errors="replace")
    found = dict(re.findall(r"^(Implemented|Accuracy):\s+(.*)$", r.stdout + r.stderr, re.M))
    return found.get("Implemented", "no report") + ", accuracy " + found.get("Accuracy", "none")


PLACEMENT = OUT / "placement"
RDATA_FLAGS = 0x40400040


def small_compile(name, source, *flags):
    (PLACEMENT / (name + ".c")).write_text(source)
    r = subprocess.run([str(msvc400() / "bin" / "cl.exe"), "-nologo", "-c", "-Zi", *flags, "-Fo" + name + ".obj", "-Fd" + name + ".pdb", name + ".c"],
                       cwd=PLACEMENT, env=environment(), capture_output=True, text=True, errors="replace")
    return r.returncode == 0, " ".join(re.findall(r"warning (C\d+)", r.stdout + r.stderr))


def small_link(label, objects, *flags):
    r = subprocess.run([str(DECOMP / "build/linkbin/link.exe"), "-nologo", "-DEBUG", "-PDB:" + label + ".pdb", "-INCREMENTAL:NO", "-OUT:" + label + ".exe", *flags] + objects,
                       cwd=PLACEMENT, env=environment(), capture_output=True, text=True, errors="replace")
    return Image(PLACEMENT / (label + ".exe")) if r.returncode == 0 else None


def directory_at(image):
    rva, size = image.directories[6]
    section = image.section_at(rva)
    _, entries = debug_entries(image)
    return "%s +%d, %s" % (section.name, rva - section.rva, ", ".join(TYPES.get(t, t) for t, _, _, _ in entries))


def offsets(image, markers):
    section = image.sections[".rdata"]
    raw = image.raw(".rdata")[:section.vsize]
    return ", ".join("%s at +%d" % (m.decode().strip("_").lower(), raw.find(m)) for m in markers)


def placement():
    from pecoff import Obj, Section, make_object
    shutil.rmtree(PLACEMENT, ignore_errors=True)
    PLACEMENT.mkdir(parents=True)
    markers = {"plain": (".rdata", b"PLAIN___"), "groupa": (".rdata$a", b"GROUPA__"), "groupz": (".rdata$z", b"GROUPZ__"),
               "merged": (".rdat2", b"MERGED__")}
    for name, (section, mark) in markers.items():
        make_object(PLACEMENT / (name + ".obj"), Section(section, RDATA_FLAGS, mark * 2, 16), {}, {"_" + name: 0})
    small_compile("main", "#include <stdio.h>\nextern const char plain[], groupa[], groupz[], merged[];\n"
                          "int main(void) { printf(\"%d\", plain[0] + groupa[0] + groupz[0] + merged[0]); return 0; }\n", "-O2")
    runtime = ["libc.lib", "kernel32.lib", "-SUBSYSTEM:CONSOLE"]
    print("\nWhere LINK 3.00 puts the debug directory in .rdata, each case linked from scratch objects:")
    for label, order, flags in (("grouped, plain first", ["plain", "groupa", "groupz"], []),
                                ("grouped, plain last", ["groupz", "groupa", "plain"], []),
                                ("merged from .rdat2", ["plain", "merged"], ["-MERGE:.rdat2=.rdata"])):
        objects = ["main.obj"] + [n + ".obj" for n in order + [n for n in markers if n not in order]]
        image = small_link(label.replace(" ", "-").replace(",", ""), objects, *(runtime + flags))
        names = [markers[n][1] for n in order]
        print("   %s: directory at %s; %s" % (label, directory_at(image), offsets(image, names)) if image else "   %s: link failed" % label)
    image = small_link("chain", ["main.obj"] + [n + ".obj" for n in markers], *(runtime + ["-MERGE:.rdata=.rdat2", "-MERGE:.rdat2=.rdata"]))
    if image:
        print("   -MERGE:.rdata=.rdat2 -MERGE:.rdat2=.rdata: sections %s; directory at %s" % (
            ", ".join("%s 0x%x" % (s.name, s.rva) for s in image.sections.values()), directory_at(image)))
    print("\nWhere cl 10 puts a const table, a const double and a floating-point literal:")
    body = ("static const int table[4] = {1, 2, 3, 4};\nconst double unit = 0.0254;\n"
            "double scale(double x, int i) { return x * 0.45359237 + table[i & 3] * unit; }\n")
    for label, prefix in (("no pragma", ""), ("#pragma data_seg(\".rdat2\")", "#pragma data_seg(\".rdat2\")\n"),
                          ("#pragma const_seg(\".rdat2\")", "#pragma const_seg(\".rdat2\")\n")):
        name = "pragma%d" % len(label)
        ok, warnings = small_compile(name, prefix + body, "-O2", "-G5")
        obj = Obj(PLACEMENT / (name + ".obj"))
        held = ["%s: %s" % (s.name, " ".join(y.name for y in obj.symbols if y.section == k and y.name != s.name))
                for k, s in enumerate(obj.sections, 1) if s.name.startswith((".rdata", ".rdat2"))]
        print("   %s: %s%s" % (label, "; ".join(held), "; warning " + warnings if warnings else ""))
    print("\nThe debug directory's entries with and without FPO records, no runtime library:")
    for label, flags in (("-Od", ["-Od"]), ("-O2", ["-O2"])):
        small_compile("bare" + label[1:], "int __stdcall start(void) { return 7; }\n", *flags)
        image = small_link("bare" + label[1:], ["bare" + label[1:] + ".obj"], "-SUBSYSTEM:CONSOLE", "-NODEFAULTLIB", "-ENTRY:start@0")
        print("   compiled %s: directory at %s" % (label, directory_at(image)) if image else "   compiled %s: link failed" % label)


def main():
    parser = argparse.ArgumentParser(description="Link the normal build again with other debug options and measure what each one changes: "
                                                 "file size, overlay, the debug directory, section placement, .rdata's shift against retail and the PDB.")
    parser.add_argument("--retail", help="retail ROADRASH.EXE; default: the path in reccmp-user.yml")
    parser.add_argument("--unlisted", action="store_true", help="also try options LINK 3.00 accepts but does not list in link /?")
    parser.add_argument("--report", action="store_true", help="run reccmp on each link whose PDB matches its exe")
    parser.add_argument("--placement", action="store_true", help="only link scratch objects to show where the directory goes in .rdata")
    parser.add_argument("labels", nargs="*", help="only these, plus makefile as the reference")
    args = parser.parse_args()
    if args.placement:
        placement()
        return
    subprocess.run(['cmd.exe', '/c', str(DECOMP / 'build.bat')], cwd=DECOMP, check=True)
    retail = Image(Path(args.retail) if args.retail else configured_retail())
    line, env = link_line(), environment()
    runs = list(enumerate(LISTED + (UNLISTED if args.unlisted or args.labels else []), 1))
    if args.labels:
        runs = [(i, r) for i, r in runs if r[0] == "makefile" or r[0] in args.labels]
    base = base_shift = None
    for index, (label, options) in runs:
        folder, exe, log = link(index, options, line, env)
        warnings = sorted(set(re.findall(r"warning (LNK\d+)", log)))
        print("\n%02d %s: link %s" % (index, label, " ".join(["-nologo ..."] + options.split()) or "-nologo ..."))
        if warnings:
            print("   warnings: %s" % ", ".join(warnings))
        if not exe:
            print("   no exe: %s" % " ".join(log.split())[:200])
            continue
        image = Image(exe)
        end = max(s.rawptr + s.rawsize for s in image.sections.values())
        directory, entries = debug_entries(image)
        shift = rdata_shift(image, retail)
        print("   file %s bytes (retail %s), overlay %s" % (format(len(image.data), ","), format(len(retail.data), ","), format(len(image.data) - end, ",")))
        if directory:
            section = image.section_at(directory)
            print("   debug directory at rva 0x%x, %s +%d, %d bytes: %s" % (directory, section.name, directory - section.rva, 28 * len(entries), ", ".join(
                "%s %d%s" % (TYPES.get(t, t), size, " mapped" if addr else "") for t, size, addr, _ in entries)))
        else:
            print("   no debug directory")
        moved = ["%s rva %+d" % (s.name, s.rva - retail.sections[s.name].rva) for s in image.sections.values() if s.name in retail.sections and s.rva != retail.sections[s.name].rva]
        offsets = ["%s %+d" % (s.name, s.rawptr - retail.sections[s.name].rawptr) for s in image.sections.values() if s.name in retail.sections and s.rawptr != retail.sections[s.name].rawptr]
        extra = [s.name for s in image.sections.values() if s.name not in retail.sections]
        print("   section rvas against retail: %s; file offsets: %s%s" % (", ".join(moved) or "all equal", ", ".join(offsets) or "all equal",
                                                                         "; extra sections: " + ", ".join(extra) if extra else ""))
        print("   .rdata: retail's content starts %s bytes in" % shift)
        diff = differences(retail, image)
        print("   bytes differing from retail at the same section offset: %s" % ", ".join("%s %s" % (k, format(len(v), ",")) for k, v in diff.items()))
        cv, pdb = codeview(image, entries), folder / "ROADRASH.pdb"
        state = "no PDB written"
        if pdb.exists():
            signature = pdb_signature(pdb)
            state = "fresh PDB, %s bytes, %s" % (format(pdb.stat().st_size, ","), "signature and age match the exe" if cv and signature == cv[:2] else
                                                 "does not match the exe's CodeView record" if cv else "the exe has no CodeView record")
        print("   %s" % state)
        if cv:
            print("   CodeView record names %s" % cv[2])
        if base is None:
            base, base_shift = image, shift
        elif shift is not None:
            outside, wrong, sites = drift(base, image, base_shift, shift)
            print("   against the first link: %d bytes differ outside fixups, %d of %d fixups moved by anything but the .rdata shift" % (outside, wrong, sites))
        if args.report and cv and pdb.exists() and pdb_signature(pdb) == cv[:2]:
            print("   reccmp: %s" % report(folder))


if __name__ == "__main__":
    main()
