import argparse, hashlib, json, os, re, struct, subprocess, sys
import stages
from toolchain import OUT, environment, msvc400

HERE = os.path.dirname(os.path.abspath(__file__))
C2_SHA256 = "820ed4e4930db97bcba646afb88fdb7d1f329631ca8e5b84096c0d6daa82e9a9"
DEFAULT_FLAGS = "-nologo -c -W3 -O2 -G5 -MT -Zi -Gy -DWIN32 -D_WINDOWS"

DRIVER, ITER, COSTS = 0x4151f5, 0x41529d, 0x4152e5
ORDER, ORDER_REDO, SELECT, SELECT_REDO = 0x415308, 0x415516, 0x415364, 0x415523
SPILL, POST, FINAL, REWRITTEN = 0x42e957, 0x4153a3, 0x4153a8, 0x4153e7
USE, USE_ADD, TUPLE, EDGE, MERGE, NEWNODE, INSERT = 0x407037, 0x4070cb, 0x407293, 0x40bf3e, 0x40c962, 0x4074bd, 0x4197f8
DETAIL = (ITER, COSTS, ORDER, ORDER_REDO, SELECT, SELECT_REDO, SPILL, POST, REWRITTEN, USE, USE_ADD, TUPLE, EDGE, MERGE)
SORT = (0x408daa, 0x408daf, 0x408e07, 0x408e0c, 0x408e15, 0x408e1a)
PLAN = 0x415374
G5, RECY, RECY_CAND, RECY_DONE = 0x41e794, 0x41e06f, 0x41e275, 0x41e652
FRAME, FRAME_LIST, FRAME_PACK, FRAME_DONE, COUNT, COUNT_ARG = 0x41ee56, 0x41ef00, 0x41f04b, 0x415443, 0x4311bf, 0x4311c6
SCHED, SCHED_DONE, TEMP, TREE_NODE = 0x42123d, 0x40190a, 0x40e91a, 0x40d968
DEP_TEST, DEP_VOLATILE, DEP_READS, DEP_DONE = 0x42a33c, 0x42a376, 0x42a361, 0x42a385
SUBSTITUTE, NO_SUBSTITUTE, COPY_GONE, SUB_TEST, PEEPHOLE, PEEPHOLE_DONE = 0x413492, 0x4134ce, 0x40341d, 0x41343f, 0x40641b, 0x406420
FUNC, IL_HEAD, LAST_REG, PREV_REG, LIVE_REGS, CANDIDATES, CURRENT_LINE = 0x481734, 0x48cf18, 0x48b080, 0x48b1f0, 0x48b458, 0x48b3a0, 0x481714
TEMP_COUNTER, FRAME_LIST_HEAD, FRAME_ALIGN, FRAME_TOP, FRAME_FIRST = 0x47e080, 0x48b02c, 0x47ea30, 0x47ea40, 0x48b6a0
STAGES = {"frame": (FRAME, FRAME_LIST, FRAME_PACK, FRAME_DONE, COUNT), "sched": (SCHED, SCHED_DONE),
          "recy": (G5, RECY, RECY_CAND, RECY_DONE), "deps": (DEP_TEST, DEP_VOLATILE, DEP_READS, DEP_DONE)}
EARLY = {"temps": (TEMP, TREE_NODE), "copies": (SUBSTITUTE, NO_SUBSTITUTE, COPY_GONE)}
REG_NAMES = ("eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi")
SPILL_SITES = {0x415531: "coloring", 0x415f06: "prespill", 0x41dd7c: "postpass"}
EDGE_SITES = {0x407163: "live", 0x406e7c: "byte", 0x406e91: "byte", 0x406eaf: "byte", 0x42e31f: "merge"}
GLOBALS = {"G": 0x47ea00, "opt": 0x47ea04, "mode994": 0x47e994, "use_unit": 0x48b454, "nopt_unit": 0x485014,
           "K": 0x48b3c0, "ebp_free": 0x48b3bc, "ebp_used": 0x48b3b0, "iter": 0x48b284, "rewrite": 0x47f3b0}


def stub_path(outdir):
    return os.path.join(outdir, "dbgstub.exe")


def ensure_stub(outdir):
    exe, src = stub_path(outdir), os.path.join(HERE, "dbgstub.c")
    if os.path.exists(exe) and os.path.getmtime(exe) >= os.path.getmtime(src):
        return exe
    tools, env, obj = msvc400(), environment(), os.path.join(outdir, "dbgstub.obj")
    log = ""
    for cmd in ([str(tools / "bin" / "cl.exe"), "-nologo", "-c", "-W3", "-O2", "-MT", "-Fo" + obj, src],
                [str(tools / "bin" / "link.exe"), "-nologo", "-subsystem:console", "-out:" + exe, obj, "kernel32.lib", "libcmt.lib"]):
        r = subprocess.run(cmd, cwd=outdir, env=env, capture_output=True, text=True)
        log += r.stdout + r.stderr
        if r.returncode:
            raise SystemExit("could not build dbgstub.exe\n" + log)
    return exe


def check_c2():
    h = hashlib.sha256(open(msvc400() / "bin" / "c2.exe", "rb").read()).hexdigest()
    if h != C2_SHA256:
        raise SystemExit("c2.exe is not the cl 10.00.5270 build these addresses belong to (sha256 %s)" % h)


# Extra overlay.exe arguments for a unit that has an intervention record: ["-n"] compiles it without
# its insertions, the build's non-matching review mode, and ["-k", "N"] with only the first N records.
# See docs/INTERVENTIONS.md.
OVERLAY_ARGS = []


def overlay_unit(root, text, name):
    # A unit with a record compiles from build\overlay, as the Makefile does. Write that copy with
    # the build's own overlay tool, so this never applies the records differently from a build.
    bs = chr(92)
    m = re.search(r"^\t\$\(OVERLAY\) \$\(OVERLAY_FLAGS\) (src\\(?:\S+\\)?" + re.escape(name) + r")\s*$", text, re.M | re.I)
    if not m:
        return None
    path = m.group(1)
    c = re.search(r"^\tcl\.exe \$\(CFLAGS(?::([^=]+)=([^)]*))?\)(.*?)\s+\$\(OUTDIR\)\\overlay\\" + re.escape(path) + r"\s*$",
                  text, re.M | re.I)
    if not c:
        raise SystemExit(name + ": the Makefile runs the overlay but has no cl.exe line for its output")
    tool = os.path.join(root, "build", "overlay", "overlay.exe")
    if not os.path.exists(tool):
        raise SystemExit(name + " has an intervention record and " + tool + " is missing: run build.bat once")
    r = subprocess.run([tool] + OVERLAY_ARGS + [path], cwd=root, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(r.stdout + r.stderr)
    return c.group(3).split(), "build" + bs + "overlay" + bs + path, c.group(1), c.group(2)


def compile_args(cfile, flags=None):
    cfile = os.path.abspath(cfile)
    d = os.path.dirname(cfile)
    root = None
    probe = d
    for _ in range(4):
        if os.path.exists(os.path.join(probe, "Makefile")) and os.path.basename(d).lower() == "src":
            root = probe
            break
        probe = os.path.dirname(probe)
    if flags:
        return d, flags.split(), os.path.basename(cfile)
    if root is None:
        return d, DEFAULT_FLAGS.split(), os.path.basename(cfile)
    text = open(os.path.join(root, "Makefile"), errors="replace").read()
    base = re.search(r"^CFLAGS = (.*)$", text, re.M).group(1)
    base = " ".join(t for t in base.split() if not t.startswith(("-Fo", "-Fd")))
    name = os.path.basename(cfile)
    unit = overlay_unit(root, text, name)
    if unit:
        if unit[2]:
            base = base.replace(unit[2], unit[3])
        return root, base.split() + unit[0], unit[1]
    m = re.search(r"^\t(\S*cl\.exe) \$\((\w*CFLAGS)(?::([^=]+)=([^)]*))?\)(.*?)\s+(?:-Fo\S+\s+)?src\\" + re.escape(name) + r"\s*$", text, re.M | re.I)
    if m:
        if m.group(1).lower() != "cl.exe" or m.group(2) != "CFLAGS":
            raise SystemExit(name + " is not built by the MSVC 4.0 c2.exe this tool models")
        if m.group(3):
            base = base.replace(m.group(3), m.group(4))
        base += " " + m.group(5).strip()
    return root, base.split(), "src" + chr(92) + name


class Stub:
    def __init__(self, exe, cwd, log, cl_args, bps):
        cmd = subprocess.list2cmdline([str(msvc400() / "bin" / "cl.exe")] + cl_args)
        self.p = subprocess.Popen([exe, log, cmd], cwd=cwd, env=environment(), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  text=True, bufsize=1 << 16)
        for a in bps:
            self.send("bp %x" % a)
        self.send("run")

    def send(self, s):
        self.p.stdin.write(s + "\n")
        self.p.stdin.flush()

    def ask(self, s):
        self.send(s)
        return self.p.stdout.readline().strip()

    def rd(self, a, n):
        h = self.ask("rd %x %d" % (a, n))
        if h == "err":
            raise RuntimeError("read failed at %x" % a)
        return bytes.fromhex(h)

    def d(self, a):
        return struct.unpack("<I", self.rd(a, 4))[0]

    def rl(self, head, nextoff, n, stop=""):
        if not head:
            return []
        line = self.ask("rl %x %d %d 1000000 %s" % (head, nextoff, n, stop))
        out = []
        for item in line.split():
            a, h = item.split(":")
            out.append((int(a, 16), bytes.fromhex(h)))
        return out

    def cstr(self, a, n=96):
        if not a:
            return None
        try:
            b = self.rd(a, n)
        except RuntimeError:
            b = self.rd(a, 16)
        return b.split(b"\0")[0].decode("latin-1")

    def close(self):
        try:
            self.p.stdin.close()
        except OSError:
            pass
        try:
            self.p.wait(timeout=30)
        except subprocess.TimeoutExpired:
            self.p.kill()
            self.p.wait()


def short(b, off):
    return struct.unpack_from("<h", b, off)[0]


def bitset(s, head):
    out, chunk = [], s.d(head) if head else 0
    while chunk:
        nxt, base, mask = struct.unpack("<IiI", s.rd(chunk, 12))
        out += [base + k for k in range(32) if mask >> k & 1]
        chunk = nxt
    return out


def relink(s, rows, lines):
    groups, cur, order = {}, None, []
    for a, raw in rows:
        w, c = struct.unpack_from("<II", raw, 8)
        if w & 0xf == 4:
            cur = c
        if cur in lines:
            groups.setdefault(cur, []).append(a)
            order.append(a)
    if not order:
        raise SystemExit("no intermediate code on lines %s" % lines)
    addrs = [a for a, raw in rows]
    lo, hi = addrs.index(order[0]), addrs.index(order[-1])
    others = [a for a, raw in rows[lo:hi + 1] if struct.unpack_from("<I", raw, 8)[0] & 0xf not in (0, 4, 8, 9)]
    if others and (others != [order[-1]] or order[-1] not in groups[lines[-1]]):
        raise SystemExit("lines %s cross a block, so they cannot be reordered" % lines)
    keep = [a for a in addrs[lo:hi + 1] if a not in order]
    seq = keep + [a for line in lines for a in groups.get(line, ())]
    chain = [addrs[lo - 1]] + seq + ([addrs[hi + 1]] if hi + 1 < len(addrs) else [])
    for x, y in zip(chain, chain[1:]):
        s.ask("wr %x %s" % (x, struct.pack("<I", y).hex()))
        s.ask("wr %x %s" % (y + 4, struct.pack("<I", x).hex()))


def recolor(s, rows, spec):
    swap, seen, line, nth = {int(k): v for k, v in spec["map"].items()}, set(), None, 0
    for a, raw in rows:
        w = struct.unpack_from("<I", raw, 8)[0]
        if w & 0xf == 4:
            line = struct.unpack_from("<I", raw, 0xc)[0]
        if w & 0xf not in (0, 8, 9) or line is None or not spec["lo"] <= line <= spec["hi"]:
            continue
        nth += line == spec["lo"]
        if line == spec["lo"] and nth < spec["from"]:
            continue
        for off in (0x10, 0x18):
            k, v = struct.unpack_from("<II", raw, off)
            if k & 0xf == 1 and (v & 0xffff) in swap:
                s.ask("wr %x %s" % (a + off + 4, struct.pack("<H", swap[v & 0xffff]).hex()))
            elif k & 0xf in (4, 5) and v > 0x10000 and v not in seen:
                seen.add(v)
                base, _, idx = struct.unpack("<HHH", s.rd(v + 8, 6))
                if base in swap:
                    s.ask("wr %x %s" % (v + 8, struct.pack("<H", swap[base]).hex()))
                if k & 0xf == 5 and idx in swap:
                    s.ask("wr %x %s" % (v + 12, struct.pack("<H", swap[idx]).hex()))


class Capture:
    def __init__(self, stub, wanted, force=None, plan=None, whatif=None):
        self.s = stub
        self.whatif, self.tree_op = whatif or {}, None
        self.temps, self.fp_name = {}, (None, None)
        self.copies, self.locs, self.dep, self.bumped, self.lines, self.visit = {}, {}, None, set(), {}, None
        self.wanted = wanted
        self.force = force or {}
        self.plan = plan or {}
        self.ins = []
        self.funcs = []
        self.fn = None
        self.it = None
        self.creation = []
        self.pending = None
        self.tuple = 0
        self.sortev, self.sort_fp, self.sort_fn, self.sort_rec = {}, None, None, {}

    def want(self, name):
        if not self.wanted:
            return True
        bare = re.sub(r"^[_@]|@\d+$", "", name)
        return name in self.wanted or bare in self.wanted

    def node_table(self, full):
        s = self.s
        heads = struct.unpack("<96I", s.rd(0x48b460, 96 * 4))
        out = []
        for i, h in enumerate(heads):
            for pos, (a, raw) in enumerate(s.rl(h, 0, 0x38 if full else 0x20)):
                out.append((i // 32, i % 32, pos, a, raw))
        return out

    def snapshot(self):
        return {"%x" % (struct.unpack_from("<H", raw, 0x18)[0]): {"flags": struct.unpack_from("<I", raw, 0x1c)[0],
                "weight": short(raw, 0x16), "alias": struct.unpack_from("<H", raw, 0x1a)[0]}
                for g, b, pos, a, raw in self.node_table(False)}

    def leaf(self, n, raw):
        s = self.s
        op = struct.unpack_from("<I", raw, 0)[0]
        if op == 0x26:
            sym = struct.unpack_from("<I", raw, 0x14)[0]
            if not sym:
                return ["T"]
            sr = s.rd(sym, 0x28)
            if sr[0xc] == 0x18:
                return ["T"]
            return ["S", struct.unpack_from("<i", sr, 0x24)[0], s.cstr(struct.unpack_from("<I", sr, 0x14)[0]) or "?"]
        if op in (0x33, 0xb5):
            v = struct.unpack_from("<I", raw, 0xc)[0]
            if raw[5] & 0x30:
                v = s.d(v)
            return ["C", v]
        return ["L", op]

    def stripped(self, n):
        s = self.s
        eax = n
        while True:
            edx = s.d(eax + 0xc)
            bx = struct.unpack("<H", s.rd(edx + 4, 2))[0]
            if bx & 0x3000:
                if (struct.unpack("<H", s.rd(eax + 4, 2))[0] ^ bx) & 0xff00:
                    return eax != n
            elif s.rd(eax + 4, 1)[0] > (bx & 0xff):
                return eax != n
            eax = edx
            if s.d(edx) != 0x34:
                return True

    def sort_hit(self, a, eax, ecx, edx, s0, s1):
        import sortkey
        s = self.s
        fp = s.d(0x481734)
        if fp != self.sort_fp:
            self.sort_fp, self.sort_fn = fp, s.cstr(s.d(fp + 0x14)) if fp else None
        if not self.sort_fn or not self.want(self.sort_fn):
            return
        ev = self.sortev.setdefault(self.sort_fn, [])
        if a == SORT[0]:
            raw = s.rd(ecx, 0x18)
            op = struct.unpack_from("<I", raw, 0)[0]
            fl = sortkey.opflags(op)
            rec = {"k": "comb", "n": ecx, "op": op, "e": edx & 0xffff, "x": s0 & 0xffff}
            if fl & 3 == 2:
                rec["leaf"] = self.leaf(ecx, raw)
            else:
                rec["c0"] = struct.unpack_from("<I", raw, 0xc)[0]
                rec["c1"] = struct.unpack_from("<I", raw, 0x10)[0] if fl & 0x2000 else 0
                if op == 0x34:
                    rec["strip"] = self.stripped(ecx)
            ev.append(rec)
            self.sort_rec["comb"] = rec
        elif a == SORT[2]:
            rec = {"k": "reas", "n": ecx, "op": s.d(ecx), "h10": edx & 0xffff, "m": s0 & 0xffff, "flag": s1}
            ev.append(rec)
            self.sort_rec["reas"] = rec
        elif a == SORT[4]:
            rec = {"k": "swap", "n": ecx, "op": s.d(ecx), "h0c": edx & 0xffff, "h10": s0 & 0xffff}
            ev.append(rec)
            self.sort_rec["swap"] = rec
        else:
            key = {SORT[1]: "comb", SORT[3]: "reas", SORT[5]: "swap"}[a]
            if key in self.sort_rec:
                self.sort_rec[key]["r"] = eax if key == "reas" else eax & 0xffff

    def symtab(self):
        s, out = self.s, []
        heads = struct.unpack("<32I", s.rd(0x48a540, 0x80))
        order = {a: k for k, a in enumerate(self.ins)}
        for b, h in enumerate(heads):
            for pos, (a, e) in enumerate(s.rl(h, 0, 0x14)):
                webs = [(struct.unpack_from("<H", c, 4)[0], struct.unpack_from("<h", c, 8)[0], struct.unpack_from("<h", c, 0xc)[0])
                        for _, c in s.rl(struct.unpack_from("<I", e, 0x10)[0], 0, 0x10)]
                row = {"bucket": b, "pos": pos, "ins": order.get(a), "ids": ["%x" % w[0] for w in webs if w[0]],
                       "blocks": [[w[1], w[2]] for w in webs if w[0]], "slots": ["%x" % w[0] for w in webs]}
                tree = s.rd(struct.unpack_from("<I", e, 4)[0], 0x18)
                row["op"], row["offset"], row["typ"] = struct.unpack_from("<I", tree, 0)[0], 0, struct.unpack_from("<I", tree, 4)[0]
                row["entry"] = e.hex()
                if row["op"] == 0x30:
                    sub = s.rd(struct.unpack_from("<I", tree, 0xc)[0], 0x10)
                    if struct.unpack_from("<I", sub, 0)[0] == 0x26:
                        row["offset"] = struct.unpack_from("<i", sub, 0xc)[0]
                sym = struct.unpack_from("<I", tree, 0x14)[0]
                if sym:
                    sr = s.rd(sym, 0x28)
                    row["kind"], row["frame"], row["num"] = sr[0xc], struct.unpack_from("<i", sr, 4)[0], struct.unpack_from("<i", sr, 0x24)[0]
                out.append(row)
        return out

    def apply_force(self, iteration):
        done = []
        if not self.force or not self.want(self.fn["name"]):
            return done
        for g, b, pos, a, raw in self.node_table(True):
            nid = "%x" % struct.unpack_from("<H", raw, 0x18)[0]
            if nid in self.force:
                w, at = self.force[nid]
                if at is not None and at != iteration:
                    continue
                deg = struct.unpack_from("<h", raw, 0x14)[0]
                c0 = 3000000 if w == 30000 or deg == 0 else int(w * 100 / deg)
                c1 = 3000000 if w == 30000 or deg == 0 else w * 100
                self.s.ask("wr %x %s" % (a + 0xc, struct.pack("<iih", c0, c1, deg).hex() + struct.pack("<h", w).hex()))
                done.append([nid, w])
        return done

    def il_slots(self):
        s, out = self.s, {}
        blk = s.d(0x48adfc)
        while blk:
            b = s.rd(blk, 0x48)
            for ta, raw in s.rl(s.d(struct.unpack_from("<I", b, 8)[0]), 0, 0x30, "8 15 7"):
                if raw[8] & 0xf not in (0, 8, 9):
                    continue
                slots = []
                for k, off in ((0, 0x10), (1, 0x18)):
                    kind, data = struct.unpack_from("<II", raw, off)
                    if kind & 0xf == 1:
                        slots.append([k, "r", data & 0xffff])
                    elif kind & 0xf in (4, 5) and data:
                        rec = s.rd(data, 0x10)
                        slots.append([k, "b", struct.unpack_from("<H", rec, 0xc if kind & 0xf == 5 else 8)[0]])
                        if kind & 0xf == 5 and struct.unpack_from("<H", rec, 8)[0] != 0x1b:
                            slots.append([k, "i", struct.unpack_from("<H", rec, 8)[0]])
                out["%x" % ta] = slots
            blk = struct.unpack_from("<I", b, 0)[0]
        return out

    def read_globals(self):
        return {k: self.s.d(a) for k, a in GLOBALS.items()}

    def ids(self, head, nextoff=4):
        return ["%x" % struct.unpack_from("<H", raw, 0x18)[0] for a, raw in self.s.rl(head, nextoff, 0x20)]

    def dump_graph(self):
        s, it = self.s, self.it
        tab = self.node_table(True)
        addr2id = {a: struct.unpack_from("<H", raw, 0x18)[0] for g, b, pos, a, raw in tab}
        self.fn["addr2id"].update({"%x" % a: "%x" % i for a, i in addr2id.items()})
        nodes = []
        for g, b, pos, a, raw in tab:
            f = struct.unpack("<14I", raw)
            n = {"id": "%x" % (f[6] & 0xffff), "group": g, "bucket": b, "pos": pos, "addr": "%x" % a,
                 "flags": f[7], "weight": short(raw, 0x16), "degree": short(raw, 0x14), "alias": "%x" % (f[6] >> 16),
                 "cost0": struct.unpack_from("<i", raw, 0x0c)[0], "cost1": struct.unpack_from("<i", raw, 0x10)[0],
                 "size": raw[0x28], "raw": raw.hex()}
            n["adj"] = ["%x" % addr2id.get(struct.unpack_from("<I", x, 4)[0], 0xdead) for _, x in s.rl(f[2], 0, 8)]
            sym = f[12]
            if sym:
                sr = s.rd(sym, 0x30)
                n["sym"] = {"class": sr[0xc], "type": struct.unpack_from("<H", sr, 0xe)[0], "num": struct.unpack_from("<I", sr, 0x24)[0],
                            "offset": struct.unpack_from("<i", sr, 4)[0], "size": struct.unpack_from("<I", sr, 8)[0],
                            "name": s.cstr(struct.unpack_from("<I", sr, 0x14)[0]) if sr[0xc] in (1, 2, 3, 4) else None, "raw": sr.hex()}
            nodes.append(n)
        it["nodes"] = nodes
        it["globals"] = self.read_globals()
        lines, line = {}, None
        blk = 0 if getattr(self, "light", False) else s.d(0x48adfc)
        while blk:
            b = s.rd(blk, 0x48)
            depth = short(b, 0x46)
            for a, raw in s.rl(s.d(struct.unpack_from("<I", b, 8)[0]), 0, 0x10, "8 15 7"):
                if raw[8] & 0xf == 4:
                    line = struct.unpack_from("<I", raw, 0xc)[0]
                lines["%x" % a] = [line, depth, raw[9], raw[8] & 0xf]
            blk = struct.unpack_from("<I", b, 0)[0]
        it["tuples"] = lines

    def fname(self):
        fp = self.s.d(FUNC)
        if fp != self.fp_name[0]:
            self.fp_name = (fp, self.s.cstr(self.s.d(fp + 0x14)) if fp else None)
        return self.fp_name[1]

    def il(self):
        s, out = self.s, []
        for a, raw in s.rl(s.d(IL_HEAD), 0, 0x24):
            w, c, k0, d0, k1, d1 = struct.unpack_from("<6I", raw, 8)
            row = {"a": "%x" % a, "w": w, "c": c, "k": [k0, k1], "d": [d0, d1]}
            if w & 0xf in (0, 8, 9):
                row["m"] = [self.mem(k, v) for k, v in ((k0, d0), (k1, d1))]
            out.append(row)
        return out

    def symname(self, sym):
        sr = self.s.rd(sym, 0x18)
        return (self.s.cstr(struct.unpack_from("<I", sr, 0x14)[0]) if sr[0xc] in (1, 2, 3, 4) else None) or "t%x" % sym

    def mem(self, k, v):
        if k & 0xf not in (4, 5) or v < 0x10000:
            return None
        disp, sym, base, _, idx = struct.unpack("<iIHHH", self.s.rd(v, 14))
        return [disp, self.symname(sym) if sym > 0x10000 else None, base, idx]

    def lines_now(self):
        out, line, nth = {}, None, 0
        for a, raw in self.s.rl(self.s.d(IL_HEAD), 0, 0x10):
            w = struct.unpack_from("<I", raw, 8)[0]
            if w & 0xf == 4:
                line, nth = struct.unpack_from("<I", raw, 0xc)[0], 0
            elif w & 0xf in (0, 8, 9):
                nth += 1
                out[a] = (line, nth)
        return out

    def frame_entry(self, edx):
        s = self.s
        first = s.d(FRAME_FIRST)
        self.fn["frame"] = {"fpo": edx, "align": s.d(FRAME_ALIGN), "first": s.d(first + 8) if first else 0, "events": [], "list": [], "packed": False}
        self.lines = self.lines_now()

    def frame_rows(self):
        s, rows = self.s, []
        for a, raw in s.rl(s.d(s.d(FRAME_LIST_HEAD)), 0, 0x14):
            nxt, size, count, sym, idx = struct.unpack("<IIiII", raw)
            rows.append({"sym": self.symname(sym), "addr": "%x" % sym, "size": size, "count": count, "idx": idx})
        return rows

    def frame_done(self):
        fr, s = self.fn["frame"], self.s
        for r in fr["list"]:
            r["offset"] = struct.unpack("<i", s.rd(int(r["addr"], 16) + 4, 4))[0]
        fr["top"] = struct.unpack("<i", s.rd(FRAME_TOP, 4))[0]

    def count_hit(self, a, ecx, edx, esi, esp):
        fr, s = self.fn["frame"], self.s
        if a == COUNT:
            fr["events"].append([self.symname(ecx), s.d(ecx + 8), edx, self.lines.get(esi, (None, 0))[0], "%x" % ecx])
            return
        addr = fr["events"][-1][4]
        name = stages.frame_names(fr["events"])[addr]
        for spec in self.whatif.get("count", ()):
            if spec[0] in (name, "*" if len(fr["events"]) == 1 else None) and sum(1 for e in fr["events"] if e[4] == addr) == (spec[2] or 1):
                fr["events"][-1][2] += spec[1]
                s.ask("wr %x %s" % (esp + 4, struct.pack("<i", fr["events"][-1][2]).hex()))
                fr.setdefault("forced", []).append(list(spec))

    def temp_hit(self, ecx, esp):
        s, name = self.s, self.fname()
        if not name or not self.want(name):
            return
        number = struct.unpack("<H", s.rd(TEMP_COUNTER, 2))[0]
        spec = self.whatif.get("temps")
        if spec and name not in self.bumped and number >= spec[0]:
            number = (number + spec[1]) & 0xffff
            s.ask("wr %x %s" % (TEMP_COUNTER, struct.pack("<H", number).hex()))
            self.bumped.add(name)
        self.temps.setdefault(name, []).append([number, ecx & 0xff, s.d(CURRENT_LINE), self.tree_op])

    def copy_hit(self, a, ebx, esi):
        s, name = self.s, self.fname()
        if not name or not self.want(name):
            return
        ev = self.copies.setdefault(name, [])
        if a == COPY_GONE:
            k0, d0, k1, d1 = struct.unpack("<4I", s.rd(ebx + 0x10, 16))
            ev.append(["copy removed", s.d(CURRENT_LINE), d0 & 0xffff if k0 & 0xf == 1 else None, d1 & 0xffff if k1 & 0xf == 1 else None])
        else:
            ev.append(["substituted" if a == SUBSTITUTE else "kept", s.d(CURRENT_LINE), self.loaded(esi), None])

    def loaded(self, tree):
        s = self.s
        op, child = struct.unpack("<I", s.rd(tree, 4))[0], s.d(tree + 0xc)
        if op != 0x30 or child < 0x10000 or s.d(child) != 0x26:
            return None
        sym = s.d(child + 0x14)
        return self.symname(sym) if sym else None

    def node_names(self):
        s, out = self.s, {}
        for h in struct.unpack("<96I", s.rd(0x48b460, 96 * 4)):
            for a, raw in s.rl(h, 0, 0x34):
                sym = struct.unpack_from("<I", raw, 0x30)[0]
                if sym:
                    sr = s.rd(sym, 0x18)
                    if sr[0xc] in (1, 2, 3):
                        out[struct.unpack_from("<H", raw, 0x18)[0]] = s.cstr(struct.unpack_from("<I", sr, 0x14)[0])
        return out

    def keep_copy_hit(self, a, eax, ecx, esi, esp):
        s, name, want = self.s, self.fname(), self.whatif["keep_copy"]
        if not name or not self.want(name) or (self.fn and self.fn["name"] == name and "final" in self.fn):
            return
        at = s.d(CURRENT_LINE)
        if not want[1] <= at <= want[2]:
            return
        if a == SUB_TEST:
            if stages.bare(self.loaded(esi)) == want[0]:
                s.send("skip %x %x %x" % (NO_SUBSTITUTE, eax, esp))
            return
        raw = s.rd(ecx, 0x20)
        w, k0, d0, k1 = struct.unpack_from("<I", raw, 8)[0], *struct.unpack_from("<III", raw, 0x10)
        if (w >> 8) & 0xff != 1 or k0 & 0xf != 1 or k1 & 0xf != 1 or d0 & 0xffff < 0x20:
            return
        if stages.bare(self.node_names().get(d0 & 0xffff)) == want[0]:
            s.send("skip %x %x %x" % (PEEPHOLE_DONE, struct.unpack_from("<I", raw, 0)[0], esp + 4))

    def dep_row(self, m):
        s = self.s
        raw = s.rd(m, 0x1c)
        ins, opp = struct.unpack_from("<II", raw, 4)
        size, rw = raw[0x14], struct.unpack_from("<I", raw, 0x18)[0]
        k0, leaf = struct.unpack("<II", s.rd(opp, 8))
        row = {"a": "%x" % ins, "vol": (k0 >> 15) & 1, "size": size, "rw": rw & 3}
        if leaf:
            lr = s.rd(leaf, 0x14)
            disp, sym = struct.unpack_from("<iI", lr, 0)
            loc = struct.unpack_from("<I", lr, 0x10)[0]
            row["disp"], row["sym"] = disp, self.symname(sym) if sym > 0x10000 else None
            if loc:
                if loc not in self.locs:
                    self.locs[loc] = (struct.unpack_from("<h", s.rd(loc, 8), 4)[0], bitset(s, loc))
                row["loc"], row["may"] = self.locs[loc]
        return row

    def dep_hit(self, a, eax, ecx, edx):
        if a == DEP_TEST:
            self.dep = [self.dep_row(ecx), self.dep_row(edx)] if ecx and edx else None
        elif self.dep:
            verdict = {DEP_VOLATILE: "volatile pair", DEP_READS: "both read"}.get(a) or ("may alias" if eax else "independent")
            self.fn.setdefault("deps", []).append(self.dep + [verdict])
            self.dep = None

    def recy_entry(self, ecx):
        s, fn = self.s, self.fn
        at = self.lines.get(ecx)
        for spec in self.whatif.get("last", ()):
            if at == (spec[0], spec[1]):
                s.ask("wr %x %s" % (LAST_REG, struct.pack("<H", spec[2]).hex()))
                fn.setdefault("recy_forced", []).append(list(spec))
        k0, d0 = struct.unpack("<II", s.rd(ecx + 0x10, 8))
        self.visit = {"a": "%x" % ecx, "line": at[0] if at else None, "nth": at[1] if at else 0, "before": d0 & 0xffff if k0 & 0xf == 1 else None,
                      "last": struct.unpack("<H", s.rd(LAST_REG, 2))[0], "prev": struct.unpack("<H", s.rd(PREV_REG, 2))[0], "live": s.d(LIVE_REGS)}
        fn.setdefault("recy", []).append(self.visit)

    def recy_done(self):
        v = self.visit
        k0, d0 = struct.unpack("<II", self.s.rd(int(v["a"], 16) + 0x10, 8))
        v["after"] = d0 & 0xffff if k0 & 0xf == 1 else None
        self.visit = None

    def patch_il(self, tag):
        s = self.s
        for spec in self.whatif.get("order", ()):
            if spec["at"] == tag:
                relink(s, s.rl(s.d(IL_HEAD), 0, 0x10), spec["lines"])
        for spec in self.whatif.get("recolor", ()):
            if spec["at"] == tag:
                recolor(s, s.rl(s.d(IL_HEAD), 0, 0x20), spec)

    def stage_hit(self, a, eax, ecx, edx, esi, esp, s1):
        s, fn = self.s, self.fn
        if a == G5:
            self.patch_il("g5")
            self.lines = self.lines_now()
        elif a == RECY:
            self.recy_entry(ecx)
        elif a == RECY_CAND and self.visit is not None:
            self.visit["cand"] = list(struct.unpack("<8H", s.rd(CANDIDATES, 16)))
        elif a == RECY_DONE and self.visit is not None:
            self.recy_done()
        elif a == FRAME:
            self.frame_entry(edx)
        elif a in (COUNT, COUNT_ARG):
            self.count_hit(a, ecx, edx, esi, esp)
        elif a == FRAME_LIST:
            fn["frame"]["list"] = self.frame_rows()
        elif a == FRAME_PACK:
            fr = fn["frame"]
            fr["packed"], fr["param"] = True, s1
            ids = {r["idx"] for r in fr["list"]}
            for r in fr["list"]:
                r["conflicts"] = [x for x in bitset(s, s.d(edx + r["idx"] * 4)) if x in ids]
        elif a == FRAME_DONE and "frame" in fn:
            self.frame_done()
        elif a == SCHED:
            self.locs = {}
            self.patch_il("sched")
            fn["il_entry"] = self.il()
        elif a == SCHED_DONE:
            fn["il_exit"] = self.il()
        elif a in STAGES["deps"]:
            self.dep_hit(a, eax, ecx, edx)

    def finish_iteration(self):
        self.it = None

    def resolve(self, fn):
        a2i = fn["addr2id"]
        for it in fn["iterations"]:
            for e in it["edges"]:
                e["a"] = a2i.get(e["a"], "@" + e["a"])
                e["b"] = a2i.get(e["b"], "@" + e["b"])
            for m in it["merges"]:
                m["rep"] = a2i.get(m["rep"], "@" + m["rep"])
                m["merged"] = a2i.get(m["merged"], "@" + m["merged"])
        del fn["addr2id"]

    def hit(self, f):
        s = self.s
        a, eax, ecx, edx, ebx, esp, ebp, esi, edi, s0, s1, s2, s3 = (int(x, 16) for x in f[1:14])
        if a == DRIVER:
            self.finish_iteration()
            name = s.cstr(s.d(s.d(0x481734) + 0x14))
            on = self.want(name)
            self.fn = {"name": name, "iterations": [], "spills": [], "addr2id": {}} if on else None
            if on:
                self.funcs.append(self.fn)
                self.fn["symtab"] = self.symtab()
            for b in getattr(self, "detail", DETAIL) + self.stage_bps:
                s.send(("on %x" if on else "off %x") % b)
            return
        if a in SORT:
            self.sort_hit(a, eax, ecx, edx, s0, s1)
            return
        if a == TEMP:
            self.temp_hit(ecx, esp)
            return
        if a == TREE_NODE:
            self.tree_op = s.d(ecx)
            return
        if a in EARLY["copies"]:
            self.copy_hit(a, ebx, esi)
            return
        if a in (SUB_TEST, PEEPHOLE):
            self.keep_copy_hit(a, eax, ecx, esi, esp)
            return
        if a == NEWNODE:
            self.creation.append("%x" % (ecx & 0xffff))
            return
        if a == INSERT:
            if 0x48a540 <= edi < 0x48a5c0:
                self.ins.append(esi)
            return
        if a == FINAL and self.fn is None:
            self.creation, self.ins = [], []
            return
        if self.fn is None:
            return
        fn = self.fn
        if a in self.stage_bps:
            self.stage_hit(a, eax, ecx, edx, esi, esp, s1)
            return
        if a == ITER:
            self.finish_iteration()
            self.it = {"iter": s.d(0x48b284), "uses": [], "edges": [], "merges": [], "modes": []}
            fn["iterations"].append(self.it)
            return
        it = self.it
        if a == TUPLE:
            self.tuple = edx
        elif a == USE:
            self.pending = {"tuple": "%x" % ecx, "id": "%x" % (edx & 0xffff), "base": None, "mult": None, "operand": s2, "depth": s3}
            it["uses"].append(self.pending)
        elif a == USE_ADD and self.pending:
            self.pending["base"] = struct.unpack("<i", struct.pack("<I", edi))[0]
            self.pending["mult"] = eax
            self.pending = None
        elif a == EDGE:
            it["edges"].append({"a": "%x" % ecx, "b": "%x" % edx, "site": EDGE_SITES.get(s0, "%x" % s0), "tuple": "%x" % self.tuple})
        elif a == MERGE:
            pair = s.rd(edi, 16)
            it["merges"].append({"rep": "%x" % ecx, "merged": "%x" % edx, "pair": struct.unpack_from("<i", pair, 12)[0],
                                 "rep_weight": short(s.rd(ecx + 0x14, 4), 2)})
        elif a == COSTS:
            it["forced"] = self.apply_force(it["iter"])
            self.dump_graph()
        elif a in (ORDER, ORDER_REDO):
            mode = s.d(esp + (0x10 if a == ORDER else 0x14))
            it["modes"].append({"mode": mode, "redo": a == ORDER_REDO, "order": self.ids(eax)})
        elif a in (SELECT, SELECT_REDO):
            m = it["modes"][-1]
            m["spilled"] = self.ids(eax)
            colored = s.rl(s.d(esp + 0x18), 4, 0x20)
            m["colors"] = {"%x" % struct.unpack_from("<H", raw, 0x18)[0]: raw[0x1c] & 0x3f for _, raw in colored}
        elif a == SPILL:
            site = SPILL_SITES.get(s0, "%x" % s0)
            ev = {"site": site, "flag": edx, "nodes": self.ids(ecx), "iter": it["iter"] if it else None}
            fn["spills"].append(ev)
            if it is not None:
                it.setdefault("spill_events", []).append(ev)
        elif a == PLAN and it is not None and it["iter"] in self.plan:
            chosen = s.d(esp + 0x14)
            s.ask("wr %x %s" % (esp + 0x14, struct.pack("<I", self.plan[it["iter"]]).hex()))
            it["plan_forced"] = [chosen, self.plan[it["iter"]]]
        elif a == REWRITTEN:
            fn["slots_post"] = self.il_slots()
        elif a == POST:
            fn["post_in"] = self.snapshot()
            fn["post_globals"] = self.read_globals()
        elif a == FINAL:
            self.finish_iteration()
            fn["creation"] = [x for x in self.creation if int(x, 16) >= 0x20]
            self.creation, self.ins = [], []
            self.resolve(fn)
            if not getattr(self, "light", False):
                fn["slots_pre"] = self.il_slots()
            fn["final"] = self.snapshot()
            fn["final_globals"] = self.read_globals()
            ebx_node = [raw for g, b, pos, ad, raw in self.node_table(True) if g == 0 and struct.unpack_from("<H", raw, 0x18)[0] == 3]
            if ebx_node:
                fn["ebx_phys"] = {"flags": struct.unpack_from("<I", ebx_node[0], 0x1c)[0], "adj": struct.unpack_from("<I", ebx_node[0], 8)[0]}

    def run(self):
        for line in iter(self.s.p.stdout.readline, ""):
            f = line.split()
            if not f:
                continue
            if f[0] == "hit":
                self.hit(f)
                self.s.send("cont")
            elif f[0] == "c2start":
                if f[1] != "400000":
                    self.s.send("kill")
                    raise SystemExit("c2.exe loaded at %s, not 0x400000" % f[1])
                self.s.send("cont")
            elif f[0] == "exit":
                return int(f[1])
            elif f[0] == "fail":
                raise SystemExit("dbgstub could not start cl.exe: Windows error " + f[1])
        return None


def plain_compile(cwd, args, src, outdir, tag, listing):
    obj = os.path.join(outdir, tag + ".obj")
    extra = ["-Fo" + obj, "-Fd" + os.path.join(outdir, tag + ".pdb")]
    if listing:
        extra += ["-FAsc", "-Fa" + os.path.join(outdir, tag + ".cod")]
    r = subprocess.run([str(msvc400() / "bin" / "cl.exe")] + args + extra + [src], cwd=cwd, env=environment(), capture_output=True, text=True)
    if r.returncode or not os.path.exists(obj):
        raise SystemExit("compile failed:\n" + r.stdout + r.stderr)
    return obj


def coff_relocs(d, sec, index, symptr):
    out = []
    for k in range(sec[7]):
        off, sym, typ = struct.unpack_from("<IIH", d, sec[5] + k * 10)
        value, secno = struct.unpack_from("<Ih", d, symptr + sym * 18 + 8)
        here = secno == index and typ == 6
        out.append([off, value + struct.unpack_from("<I", d, sec[4] + off)[0] if here else None])
    return out


def coff_functions(path):
    d = open(path, "rb").read()
    nsec, symptr, nsym = struct.unpack_from("<H", d, 2)[0], struct.unpack_from("<I", d, 8)[0], struct.unpack_from("<I", d, 12)[0]
    secs = [struct.unpack_from("<8sIIIIIIHHI", d, 20 + 40 * i) for i in range(nsec)]
    strtab = symptr + 18 * nsym
    out, i = {}, 0
    while i < nsym:
        o = symptr + 18 * i
        raw, value, sec, typ, cls, naux = struct.unpack_from("<8sIhHBB", d, o)
        name = d[strtab + struct.unpack_from("<I", raw, 4)[0]:].split(b"\0")[0] if raw[:4] == b"\0\0\0\0" else raw.rstrip(b"\0")
        if sec > 0 and (typ >> 4) == 2 and cls in (2, 3):
            s = secs[sec - 1]
            if s[0].rstrip(b"\0") == b".text":
                out[name.decode()] = (d[s[4]:s[4] + s[3]], s[7], coff_relocs(d, s, sec, symptr))
        i += 1 + naux
    return out


def parse_listing(path, name):
    text = open(path, errors="replace").read()
    m = re.search(r"^" + re.escape(name) + r"\s+PROC NEAR.*?$(.*?)^" + re.escape(name) + r"\s+ENDP", text, re.S | re.M)
    if not m:
        return None
    seg = re.search(r"_TEXT\s+SEGMENT\n((?:\w+\$\d* = -?\d+\n)*)" + re.escape(name) + r"\s+PROC NEAR", text)
    equates = {k: int(v) for k, v in re.findall(r"^(\w+)\$\d* = (-?\d+)", seg.group(1), re.M)} if seg else {}
    ins, group, src, fresh = [], [], {}, False
    for l in m.group(1).splitlines():
        mm = re.match(r"^; (\d+)\s+:\s?(.*)$", l)
        if mm:
            if not fresh:
                group, fresh = [], True
            group.append(int(mm.group(1)))
            src[int(mm.group(1))] = mm.group(2).rstrip()
            continue
        mm = re.match(r"^  ([0-9a-f]{5})\t([0-9a-f ]+?)(?:\t+(\S.*))?$", l)
        if mm:
            fresh = False
            ins.append({"off": int(mm.group(1), 16), "bytes": mm.group(2).strip(), "text": re.sub(r"\s+", " ", (mm.group(3) or "").strip()),
                        "line": group[-1] if group else None, "lines": list(group)})
            continue
        mm = re.match(r"^\t([0-9a-f ]+?)\t+(\S.*)$", l)
        if mm and ins and not ins[-1]["text"]:
            ins[-1]["bytes"] += " " + mm.group(1).strip()
            ins[-1]["text"] = re.sub(r"\s+", " ", mm.group(2).strip())
    return {"instructions": ins, "source": src, "equates": equates}


LIGHT_SKIP = (USE, USE_ADD, TUPLE, EDGE, MERGE, REWRITTEN)


def capture(cfile, functions, outdir, flags=None, quiet=False, sortkeys=False, force=None, tag=None, plan=None, quick=False, light=False, stages=(), whatif=None):
    check_c2()
    os.makedirs(outdir, exist_ok=True)
    exe = ensure_stub(outdir)
    cwd, args, src = compile_args(cfile, flags)
    stem = os.path.splitext(os.path.basename(cfile))[0] + (("." + tag) if tag else "")
    obj = os.path.join(outdir, stem + ".traced.obj")
    cl_args = args + ["-Fo" + obj, "-Fd" + os.path.join(outdir, stem + ".traced.pdb"), src]
    detail = tuple(b for b in DETAIL if not (light and b in LIGHT_SKIP))
    whatif = whatif or {}
    stages = set(stages) | {st for st, keys in (("frame", ("count",)), ("recy", ("last",)), ("sched", ("order", "recolor")), ("temps", ("temps",))) if any(k in whatif for k in keys)}
    if whatif.get("order") and any(x["at"] == "g5" for x in whatif["order"]):
        stages.add("recy")
    stage_bps = tuple(b for st in stages if st in STAGES for b in STAGES[st]) + ((COUNT_ARG,) if whatif.get("count") else ())
    early = tuple(b for st in stages if st in EARLY for b in EARLY[st]) + ((SUB_TEST, PEEPHOLE) if whatif.get("keep_copy") else ())
    stub = Stub(exe, cwd, os.path.join(outdir, stem + ".cl.log"), cl_args,
                (DRIVER, NEWNODE, INSERT, FINAL) + detail + (SORT if sortkeys else ()) + ((PLAN,) if plan else ()) + stage_bps + early)
    cap = Capture(stub, set(functions), force, plan, whatif)
    cap.detail, cap.light, cap.stage_bps = detail, light, stage_bps
    try:
        rc = cap.run()
    finally:
        stub.close()
    if rc != 0:
        raise SystemExit("traced compile failed (exit %s), see %s" % (rc, os.path.join(outdir, stem + ".cl.log")))
    ft = coff_functions(obj)
    if quick:
        fp = fl = ft
    else:
        fp = coff_functions(plain_compile(cwd, args, src, outdir, stem + ".plain", False))
        fl = coff_functions(plain_compile(cwd, args, src, outdir, stem + ".listed", True))
    result = {"file": os.path.abspath(cfile), "cwd": cwd, "flags": args, "c2_sha256": C2_SHA256, "functions": {},
              "forced": {k: list(v) for k, v in (force or {}).items()}, "plan_forced": plan or {}, "whatif": whatif}
    for fn in cap.funcs:
        name = fn["name"]
        fn["code_identical"] = {"plain": ft.get(name) == fp.get(name), "listed": ft.get(name) == fl.get(name)}
        fn["code"] = ft[name][0].hex() if name in ft else None
        fn["relocs"] = ft[name][2] if name in ft else []
        if sortkeys:
            fn["sortkeys"] = cap.sortev.get(name, [])
        if "temps" in stages:
            fn["temps"] = cap.temps.get(name, [])
        if "copies" in stages:
            fn["copies"] = cap.copies.get(name, [])
        fn["listing"] = None if quick else parse_listing(os.path.join(outdir, stem + ".listed.cod"), name)
        if quick:
            fn["code_identical"] = {"plain": None, "listed": None}
        result["functions"][name] = fn
    out = os.path.join(outdir, stem + ".regcap.json")
    json.dump(result, open(out, "w"), indent=0)
    if not quiet:
        for name, fn in result["functions"].items():
            last = fn["iterations"][-1] if fn["iterations"] else None
            act = sum(1 for n in last["nodes"] if n["group"] and not n["flags"] & 0x800) if last and "nodes" in last else 0
            same = fn["code_identical"]["plain"] and fn["code_identical"]["listed"]
            print("%-40s iterations %d  active nodes %d  %s" % (name, len(fn["iterations"]), act,
                  ("forced choices, so the code differs from a normal compile" if not same else "forced choices left the code unchanged")
                  if force or plan or whatif else ("check compiles skipped (--quick)" if quick else "traced code identical to a normal compile: %s" % same)))
        print("wrote", out)
    return out


def parse_whatif(a):
    out = {}
    for spec in a.count:
        m = re.fullmatch(r"([\w.]+)=([+-]?\d+)(?:@(\d+))?", spec)
        if not m:
            raise SystemExit("--count wants SYM=+N[@K], not " + spec)
        out.setdefault("count", []).append([m.group(1).lstrip("_"), int(m.group(2)), int(m.group(3) or 1)])
    if a.bump_temps:
        k, _, at = a.bump_temps.partition("@")
        out["temps"] = [int(at, 0) & 0x7fff if at else 0, int(k, 0)]
    for spec in a.last_reg:
        reg, _, where = spec.partition("@")
        line, _, nth = where.partition(".")
        out.setdefault("last", []).append([int(line), int(nth or 1), REG_NAMES.index(reg.lower())])
    for spec in a.order:
        lines, _, at = spec.partition("@")
        out.setdefault("order", []).append({"lines": [int(x) for x in lines.split(",")], "at": at or "sched"})
    for spec in a.recolor:
        swaps, _, span = spec.partition("@")
        lo, _, hi = span.partition("-")
        lo, _, first = lo.partition(".")
        table = {REG_NAMES.index(x.split(":")[0].lower()): REG_NAMES.index(x.split(":")[1].lower()) for x in swaps.split(",")}
        out.setdefault("recolor", []).append({"map": table, "lo": int(lo), "from": int(first or 1), "hi": int(hi or lo), "at": "sched"})
    if a.keep_copy:
        m = re.fullmatch(r"(\w+)@(\d+)(?:-(\d+))?", a.keep_copy)
        if not m:
            raise SystemExit("--keep-copy wants VAR@LO[-HI], not " + a.keep_copy)
        out["keep_copy"] = [m.group(1), int(m.group(2)), int(m.group(3) or m.group(2))]
    return out


def main():
    ap = argparse.ArgumentParser(description="Record c2.exe's register allocator inputs and decisions for functions in a C file.")
    ap.add_argument("cfile")
    ap.add_argument("functions", nargs="*", help="function names to capture (default: all)")
    ap.add_argument("-o", "--out", default=str(OUT), help="output folder (default: build/regmodel)")
    ap.add_argument("--flags", help="compiler flags instead of the Makefile's")
    ap.add_argument("--sortkeys", action="store_true", help="also record c2's commutative-operand sort keys and swaps")
    ap.add_argument("--force", action="append", default=[], help="NODE=W[@ITER]: overwrite a node's weight inside c2 before coloring (a counterfactual compile)")
    ap.add_argument("--plan", action="append", default=[], help="ITER=MODE: make c2 take that spill plan in that iteration (a counterfactual compile)")
    ap.add_argument("--quick", action="store_true", help="skip the two untraced check compiles and the listing (for sweeps)")
    ap.add_argument("--light", action="store_true", help="also skip the per-reference weight, edge and coalesce trace (replay still works; explain says less)")
    ap.add_argument("--stages", default="", help="comma list of frame, sched, recy, temps, copies, deps, or all: also record those stages")
    ap.add_argument("--count", action="append", default=[], help="SYM=+N[@K]: add N to a frame symbol's count at its K-th reference (default the first); model.py frame names the temporaries")
    ap.add_argument("--bump-temps", help="K[@FROM]: add K to the expression-temporary counter once it reaches FROM, a number such as 0x8100")
    ap.add_argument("--last-reg", action="append", default=[], help="REG@LINE[.N]: set the renaming pass's last register when it visits the N-th instruction of a source line")
    ap.add_argument("--order", action="append", default=[], help="L1,L2,...[@sched|g5]: put those source lines' code in this order at the scheduler's entry (default) or ahead of the renaming pass")
    ap.add_argument("--recolor", action="append", default=[], help="A:B[,C:D]@LO[.N]-HI: rewrite registers on source lines LO (from its N-th instruction) to HI at the scheduler's entry")
    ap.add_argument("--keep-copy", help="VAR@LO[-HI]: keep VAR's assignment on those source lines up to coloring, blocking the early substitution and the peephole")
    ap.add_argument("--no-interventions", action="store_true", help="compile a unit that has an intervention record without its insertions")
    a = ap.parse_args()
    global OVERLAY_ARGS
    OVERLAY_ARGS = ["-n"] if a.no_interventions else []
    force = {}
    for spec in a.force:
        nid, w = spec.split("=")
        w, at = (w.split("@") + [None])[:2]
        force[nid.lower().removeprefix("0x")] = (int(w, 0), int(at) if at else None)
    plan = {int(x.split("=")[0]): int(x.split("=")[1]) for x in a.plan}
    whatif = parse_whatif(a)
    stages = tuple(STAGES) + tuple(EARLY) if a.stages == "all" else tuple(x for x in a.stages.split(",") if x)
    if whatif and not a.functions:
        raise SystemExit("name the function: a forced change applies to the functions listed")
    capture(a.cfile, a.functions, a.out, a.flags, sortkeys=a.sortkeys, force=force, tag="forced" if force or plan or whatif else None, plan=plan,
            quick=a.quick or a.light, light=a.light, stages=stages, whatif=whatif)


if __name__ == "__main__":
    main()
