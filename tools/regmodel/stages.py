import bisect, difflib, re, struct
from toolchain import msvc400

FAMILY = ("eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi")
BYTE_REGS = ("al", "cl", "dl", "bl", "ah", "ch", "dh", "bh")
WORD_REGS = ("ax", "cx", "dx", "bx", "sp", "bp", "si", "di")
CC = ("o", "no", "b", "ae", "e", "ne", "be", "a", "s", "ns", "p", "np", "l", "ge", "le", "g")
PIPELINE = ("operand sort", "code shape", "coloring", "renaming", "frame layout", "scheduling")
SWAP_CC = {"g": "l", "l": "g", "ge": "le", "le": "ge", "a": "b", "b": "a", "ae": "be", "be": "ae", "e": "e", "ne": "ne"}
COMMUTES = ("cmp", "test", "add", "and", "or", "xor", "imul", "xchg")
_names = None


def bare(name):
    return re.sub(r"^[_@]|@\d+$", "", name or "")


def family(name):
    n = name.lower()
    if n in BYTE_REGS:
        return FAMILY[BYTE_REGS.index(n) % 4]
    if n in WORD_REGS:
        return FAMILY[WORD_REGS.index(n)]
    return n


def mnemonics():
    global _names
    if _names is None:
        d = open(msvc400() / "bin" / "c2.exe", "rb").read()
        pe = struct.unpack_from("<I", d, 0x3c)[0]
        nsec, opt = struct.unpack_from("<H", d, pe + 6)[0], struct.unpack_from("<H", d, pe + 20)[0]
        secs = [struct.unpack_from("<IIII", d, pe + 24 + opt + i * 40 + 8) for i in range(nsec)]

        def at(v):
            for vs, va, rs, ro in secs:
                if va <= v - 0x400000 < va + rs:
                    return ro + v - 0x400000 - va
            return None
        _names = {}
        for op in range(256):
            q = struct.unpack_from("<I", d, at(0x47fb60 + op * 4))[0]
            o = at(q) if 0x400000 <= q < 0x490000 else None
            _names[op] = d[o:d.index(b"\0", o)].decode("latin-1") if o is not None else "op%02x" % op
    return _names


def regname(r, size=4):
    if r == 0x18:
        r = 5
    if r >= 8:
        return "r%x" % r
    return (BYTE_REGS if size == 1 else WORD_REGS if size == 2 else FAMILY)[r]


def operand(row, slot, size):
    k, v = row["k"][slot], row["d"][slot]
    kind = k & 0xf
    if kind == 1:
        return regname(v & 0xffff, size)
    if kind == 2:
        return "%d" % struct.unpack("<i", struct.pack("<I", v))[0]
    if kind == 3:
        return "ADDR"
    if kind in (4, 5) and row["m"][slot]:
        disp, sym, base, idx = row["m"][slot]
        parts = [sym] if sym else []
        if base not in (0x1a, 0x1b):
            parts.append(regname(base))
        if kind == 5 and idx not in (0x1a, 0x1b):
            scale = 1 << ((k >> 8) & 3)
            parts.append(regname(idx) + ("*%d" % scale if scale > 1 else ""))
        return "[" + "+".join(parts) + ("%+d" % disp if disp else "") + "]"
    if kind == 8:
        return "L"
    return None


def il_text(row):
    w = row["w"]
    kind = w & 0xf
    if kind == 4:
        return "line %d" % row["c"]
    if kind not in (0, 8, 9):
        return None
    name = re.sub(r"^_(imul)\d|^_(mov[sz]x)\w$", lambda m: m.group(1) or m.group(2), mnemonics()[(w >> 8) & 0xff])
    size = {0x10: 1, 0x20: 2}.get(w & 0xf0, 4)
    if name == "_jcc":
        return "j" + CC[row["k"][1] & 0xf] + " L"
    if name == "_scc":
        return "set" + CC[row["k"][1] & 0xf] + " " + operand(row, 0, 1)
    ops = [x for x in (operand(row, 0, size), operand(row, 1, size)) if x]
    return (name + " " + ", ".join(ops[:1] if name in ("call", "idiv", "div", "mul") else ops)).strip()


def il_lines(rows):
    out, line = {}, None
    for r in rows:
        if r["w"] & 0xf == 4:
            line = r["c"]
        elif r["w"] & 0xf in (0, 8, 9):
            out[r["a"]] = line
    return out


REG_RE = re.compile(r"\b(e[abcd]x|e[sd]i|e[sb]p|[abcd][lh]|[abcd]x|si|di|bp|sp)\b")


STRING_OPS = ("rep", "repne", "repe", "movs", "movsb", "movsw", "movsd", "stos", "stosb", "stosw", "stosd", "cmps", "scas")


def signature(text):
    regs = [family(x) for x in REG_RE.findall(text)]
    mn = text.split()[0]
    if mn in STRING_OPS:
        return "string"
    return mn + " " + ",".join(sorted(regs) if mn == "test" else regs)


def padding(x):
    return x.mn == "nop" or (x.mn == "mov" and len(x.ops) == 2 and x.ops[0] == x.ops[1]) or (x.mn == "lea" and x.ops[1] == "[" + x.ops[0] + "]")


def emitted(rows):
    return [r for r in rows if r["w"] & 0xf in (0, 8, 9) and mnemonics()[(r["w"] >> 8) & 0xff] not in ("_data", "rep", "repnz", "repz", "nop")]


def code_rows(fn, ours):
    rows = emitted(fn.get("il_exit") or [])
    real = [x for x in ours if not padding(x)]
    sm = difflib.SequenceMatcher(None, [signature(il_text(r)) for r in rows], [signature(x.full) for x in real], autojunk=False)
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if i2 - i1 == j2 - j1:
            for k in range(i2 - i1):
                real[j1 + k].row = rows[i1 + k]


def il_match(rows, code, relocs, fpo):
    ours = decode(code, 0, relocs, fpo=fpo)
    a, b = [signature(il_text(r)) for r in emitted(rows)], [signature(x.full) for x in ours if not padding(x)]
    same = sum(x.size for x in difflib.SequenceMatcher(None, a, b, autojunk=False).get_matching_blocks())
    return same, max(len(a), len(b))


def listing_check(fn):
    fr, eq = fn.get("frame") or {}, (fn.get("listing") or {}).get("equates") or {}
    names = [r["sym"] for r in fr.get("list", ())]
    gaps = [eq[r["sym"]] - r["offset"] for r in fr.get("list", ()) if names.count(r["sym"]) == 1 and r["sym"] in eq and "offset" in r]
    common = max(set(gaps), key=gaps.count) if gaps else 0
    return gaps.count(common), len(gaps)


def temps_check(rows):
    return len(rows), sum(1 for a, b in zip(rows, rows[1:]) if b[0] - a[0] != 1 + (a[1] > 4))


def frame_names(events):
    names, per_line = {}, {}
    for e in events:
        if e[4] not in names:
            if e[0].startswith("t"):
                per_line[e[3]] = per_line.get(e[3], 0) + 1
                names[e[4]] = "temp%s" % e[3] + (".%d" % per_line[e[3]] if per_line[e[3]] > 1 else "")
            else:
                names[e[4]] = e[0].lstrip("_")
    return names


def alloc(top, size, align):
    if size == 2 and align > 1:
        return (top + size + 1) & ~1
    if size != 1:
        return (align + top + size - 1) & ~(align - 1)
    return top + size


def count_list(events, fpo):
    rows = []
    for e in events:
        addr, size, inc = e[4], e[1], e[2]
        i = next((k for k, r in enumerate(rows) if size <= r["size"]), len(rows))
        j = i
        while j < len(rows) and rows[j]["size"] == size and rows[j]["addr"] != addr:
            j += 1
        if j < len(rows) and rows[j]["size"] == size:
            c = rows[j]["count"] + inc
            rows[j]["count"] = c
            k = i
            while c < rows[k]["count"]:
                k += 1
            rows.insert(k, rows.pop(j))
        else:
            rows.insert(j, {"sym": e[0], "addr": addr, "size": size, "count": inc})
    return rows[::-1] if fpo else rows


def density(slot):
    n = slot["count"] * 1000
    q = abs(n) // slot["size"]
    return q if n >= 0 else -q


def slot_order(a, b):
    if a["size"] > 3 and b["size"] > 3:
        x, y = density(a), density(b)
        if x != y:
            return 1 if x < y else -1
        return 1 if a["size"] < b["size"] else 0 if a["size"] == b["size"] else -1
    return 1 if b["size"] < a["size"] else 0 if b["size"] == a["size"] else -1


def merge_sort(items, cmp):
    runs = [[x] for x in items]
    while len(runs) > 1:
        out = []
        for i in range(0, len(runs) - 1, 2):
            a, b, m, x, y = runs[i], runs[i + 1], [], 0, 0
            while x < len(a) and y < len(b):
                if cmp(a[x], b[y]) < 1:
                    m.append(a[x])
                    x += 1
                else:
                    m.append(b[y])
                    y += 1
            out.append(m + a[x:] + b[y:])
        if len(runs) % 2:
            out.append(runs[-1])
        runs = out
    return runs[0] if runs else []


def pack_slots(rows):
    slots = []
    for r in rows:
        conflicts = set(r.get("conflicts") or ())
        for sl in slots:
            if r["idx"] not in sl["mem"] and not sl["vars"] & conflicts:
                sl["mem"] |= conflicts
                sl["vars"].add(r["idx"])
                sl["rows"].append(r)
                sl["size"] = max(sl["size"], r["size"])
                sl["count"] += r["count"]
                break
        else:
            slots.append({"mem": set(conflicts), "vars": {r["idx"]}, "rows": [r], "size": r["size"], "count": r["count"]})
    return slots


def layout(frame, rows=None):
    rows = frame["list"] if rows is None else rows
    align, top = frame["align"], alloc(0, frame["first"], frame["align"]) if frame["first"] else 0
    offsets, slots = {}, []
    if not frame["packed"]:
        for r in rows:
            top = alloc(top, r["size"], align)
            offsets[r["addr"]] = -top
            slots.append({"rows": [r], "size": r["size"], "count": r["count"], "offset": -top})
        return offsets, slots, -top
    order = merge_sort(pack_slots(rows), slot_order)
    if frame.get("param"):
        order = order[::-1]
    for sl in order:
        top = alloc(top, sl["size"], align)
        sl["offset"] = -top
        for r in sl["rows"]:
            offsets[r["addr"]] = -top if frame.get("param") else (sl["size"] - r["size"]) - top
    return offsets, order, -top


def frame_check(frame):
    rows = frame["list"]
    predicted = count_list(frame["events"], frame["fpo"])
    same_list = [(r["addr"], r["count"]) for r in predicted] == [(r["addr"], r["count"]) for r in rows]
    offsets, order, top = layout(frame)
    match = sum(1 for r in rows if offsets.get(r["addr"]) == r.get("offset"))
    return {"list": same_list, "vars": len(rows), "match": match, "top": not rows or top == frame.get("top"), "slots": len(order)}


def forced_rows(frame, changes):
    events = [list(e) for e in frame["events"]]
    for addr, delta, at in changes:
        hits = [e for e in events if e[4] == addr]
        if not hits:
            raise SystemExit("symbol %s has no counted reference" % addr)
        hits[at][2] += delta
    info = {r["addr"]: r for r in frame["list"]}
    return [dict(info[r["addr"]], count=r["count"]) for r in count_list(events, frame["fpo"])]


def frame_solve(frame, target):
    addrs = [r["addr"] for r in frame["list"]]

    def fits(changes):
        offs, _, _ = layout(frame, forced_rows(frame, changes))
        return all(offs.get(a) == v for a, v in target.items())
    if not target or fits([]):
        return []
    found = [[(a, d)] for a in addrs for d in range(-8, 9) if d and (fits([(a, d, 0)]) or fits([(a, d, -1)]))]
    if found:
        return found
    for x in range(len(addrs)):
        for y in range(x + 1, len(addrs)):
            for dx in (-3, -2, -1, 1, 2, 3):
                for dy in (-3, -2, -1, 1, 2, 3):
                    if fits([(addrs[x], dx, 0), (addrs[y], dy, 0)]):
                        found.append([(addrs[x], dx), (addrs[y], dy)])
    return found


class Ins:
    __slots__ = ("pos", "addr", "size", "mn", "regs", "abs", "txt", "full", "ctl", "ops", "slot", "row")


def decode(code, base, relocs=(), image=False, fpo=True):
    try:
        import capstone
    except ImportError:
        raise SystemExit("this needs capstone, which reccmp installs: run it with .venv's Python")
    cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    cs.detail = True
    target = {r[0]: r[1] for r in relocs}
    marked = {r[0] + k for r in relocs for k in range(4)}
    frame_reg = "esp" if fpo else "ebp"
    out, limit = [], base + len(code)
    masked = lambda v, off: off in marked or (image and 0x400000 <= v < 0x500000)
    for ins in cs.disasm(code, base):
        if ins.address >= limit or ins.mnemonic == "int3":
            break
        off = ins.address - base
        x = Ins()
        x.pos, x.addr, x.size, x.mn = len(out), ins.address, ins.size, ins.mnemonic
        x.regs, x.slot, x.row = [], None, None
        x.ctl = ins.mnemonic.startswith(("j", "ret", "call", "loop"))
        full, txt, ab = [], [], []
        for op in ins.operands:
            if op.type == capstone.x86.X86_OP_REG:
                name = ins.reg_name(op.reg)
                x.regs.append(name)
                full.append(name)
                txt.append(name)
                ab.append("esp" if name == "esp" else "R%d" % op.size)
            elif op.type == capstone.x86.X86_OP_IMM:
                s = "X" if ins.mnemonic.startswith(("j", "loop", "call")) else "ADDR" if masked(op.imm, off + ins.imm_offset) else "%#x" % (op.imm & 0xffffffff)
                full.append(s)
                txt.append(s)
                ab.append(s)
            else:
                m = op.mem
                b, i = ins.reg_name(m.base) if m.base else None, ins.reg_name(m.index) if m.index else None
                parts_t, parts_a = [], []
                if b:
                    x.regs.append(b)
                    parts_t.append(b)
                    parts_a.append("S" if b == frame_reg else "R")
                if i:
                    x.regs.append(i)
                    scale = "*%d" % m.scale if m.scale > 1 else ""
                    parts_t.append(i + scale)
                    parts_a.append("R" + scale)
                reloc = ins.disp_offset and masked(m.disp, off + ins.disp_offset)
                disp = "+ADDR" if reloc else "%+#x" % m.disp if m.disp else ""
                sz = {1: "b", 2: "w", 8: "q", 10: "t"}.get(op.size, "")
                if b == frame_reg:
                    x.slot = m.disp
                    full.append(sz + "[" + "+".join(parts_t) + disp + "]")
                    txt.append(sz + "[" + "+".join(parts_t) + "+S]")
                    ab.append(sz + "[" + "+".join(parts_a) + "]")
                else:
                    s = "+".join(parts_t) + disp
                    full.append(sz + "[" + s + "]")
                    txt.append(sz + "[" + s + "]")
                    ab.append(sz + "[" + "+".join(parts_a) + disp + "]")
                if ins.mnemonic == "jmp" and i:
                    t = target.get(off + ins.disp_offset) if not image else m.disp
                    if t is not None and base <= t < limit:
                        limit = t
        x.ops = txt
        x.full = (ins.mnemonic + " " + ", ".join(full)).strip()
        x.txt = (ins.mnemonic + " " + ", ".join(txt)).strip()
        x.abs = (ins.mnemonic + " " + ", ".join(ab)).strip()
        out.append(x)
    return out


def longest_increasing(seq):
    tails, prev, idx = [], [None] * len(seq), []
    for i, v in enumerate(seq):
        k = bisect.bisect_left(tails, v)
        if k == len(tails):
            tails.append(v)
            idx.append(i)
        else:
            tails[k] = v
            idx[k] = i
        prev[i] = idx[k - 1] if k else None
    keep, i = set(), idx[-1] if idx else None
    while i is not None:
        keep.add(i)
        i = prev[i]
    return keep


def regions(ret, ours):
    sm = difflib.SequenceMatcher(None, [x.abs for x in ret], [x.abs for x in ours], autojunk=False)
    out, ri, oi = [], 0, 0
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == "equal":
            for k in range(i2 - i1):
                if ret[i1 + k].ctl:
                    out.append((ret[ri:i1 + k + 1], ours[oi:j1 + k + 1]))
                    ri, oi = i1 + k + 1, j1 + k + 1
    out.append((ret[ri:], ours[oi:]))
    return out


def match_region(rs, os_):
    if [x.abs for x in rs] == [x.abs for x in os_]:
        return list(zip(rs, os_)), [], []
    pairs, used_r, used_o = [], set(), set()

    def take(key):
        free = {}
        for o in os_:
            if o.pos not in used_o:
                free.setdefault(key(o), []).append(o)
        for r in rs:
            q = free.get(key(r)) if r.pos not in used_r else None
            if q:
                o = q.pop(0)
                pairs.append((r, o))
                used_r.add(r.pos)
                used_o.add(o.pos)
    take(lambda x: x.full)
    take(lambda x: x.txt)
    take(lambda x: x.abs)
    return sorted(pairs, key=lambda p: p[0].pos), [r for r in rs if r.pos not in used_r], [o for o in os_ if o.pos not in used_o]


def swapped(r, o):
    if r.mn != o.mn or r.mn not in COMMUTES + ("lea",) or r.txt == o.txt:
        return False
    if r.mn == "lea":
        return r.ops[0] == o.ops[0] and sorted(r.ops[1].strip("[]").split("+")) == sorted(o.ops[1].strip("[]").split("+"))
    return len(r.ops) == 2 and r.ops[0] == o.ops[1] and r.ops[1] == o.ops[0]


def flipped(r, o):
    if r.mn[0] == "j" and o.mn[0] == "j":
        return SWAP_CC.get(r.mn[1:]) == o.mn[1:]
    if r.mn.startswith("set") and o.mn.startswith("set"):
        return SWAP_CC.get(r.mn[3:]) == o.mn[3:] and r.ops == o.ops
    return False


def two_address(r, o):
    for a, b in ((r, o), (o, r)):
        if a.mn == "add" and b.mn == "lea" and len(a.ops) == 2 and a.ops[1].startswith("0x") and a.ops[0] == b.ops[0]:
            inner = b.ops[1].strip("[]").split("+")
            if len(inner) == 2 and inner[1].startswith("0x") and int(inner[1], 16) == int(a.ops[1], 16):
                return True
    return False


def is_reload(x):
    return x.mn == "mov" and x.slot is not None and len(x.ops) == 2 and "[" in x.ops[1]


class Row:
    __slots__ = ("r", "o", "stage", "note", "moved", "region")

    def __init__(self, r, o, stage, note="", moved=False):
        self.r, self.o, self.stage, self.note, self.moved, self.region = r, o, stage, note, moved, None


def stack_depth(xs):
    depth, d = {}, 0
    for x in xs:
        depth[x.pos] = d
        if x.mn == "push":
            d += 4
        elif x.mn == "pop":
            d -= 4
        elif x.mn in ("sub", "add") and x.ops[0] == "esp" and x.ops[1].startswith("0x"):
            d += int(x.ops[1], 16) * (1 if x.mn == "sub" else -1)
    return depth


def stack_adjust(r, o):
    return r.mn == o.mn and r.mn in ("sub", "add") and r.ops[0] == "esp" == o.ops[0]


def shifted(r, o, region):
    if r.mn != o.mn or r.txt == o.txt or len(r.regs) != len(o.regs) or [family(x) for x in r.regs] != [family(x) for x in o.regs]:
        return False
    base = lambda x: re.sub(r"[+-]0x[0-9a-f]+\]", "]", x.txt)
    if base(r) != base(o):
        return False
    return any(x.mn in ("add", "sub") and x.ops[0] in r.regs and x.ops[1].startswith("0x") for x in region)


def memory_operand(x):
    return next((op for op in x.ops if "[" in op), None)


def fused_pair(fused, split):
    m = memory_operand(fused)
    if not m or len(fused.ops) != 2:
        return None
    load = next((x for x in split if x.mn == "mov" and x.ops[1] == m and "[" not in x.ops[0]), None)
    if not load:
        return None
    other = fused.ops[1] if fused.ops[0] == m else fused.ops[0]
    work = next((x for x in split if x.mn == fused.mn and x is not load and load.ops[0] in x.ops and (other in x.ops or other.startswith("0x"))), None)
    if not work:
        return None
    store = next((x for x in split if x.mn == "mov" and x.ops[0] == m and x.ops[1] == load.ops[0]), None)
    return [load, work] + ([store] if store else [])


def compare(ret, ours):
    rows, spans = [], []
    for n, (rs, os_) in enumerate(regions(ret, ours)):
        pairs, rleft, oleft = match_region(rs, os_)
        keep = longest_increasing([o.pos for r, o in pairs])
        dr, do = stack_depth(rs), stack_depth(os_)
        reg_pairs = {(family(a), family(b)) for r, o in pairs if r.txt != o.txt and not swapped(r, o) and len(r.regs) == len(o.regs)
                     for a, b in zip(o.regs, r.regs) if family(a) != family(b)}
        found = []
        for k, (r, o) in enumerate(pairs):
            moved = k not in keep
            if swapped(r, o) and not {(family(a), family(b)) for a, b in zip(o.regs, r.regs)} & reg_pairs:
                found.append(Row(r, o, "operand sort", moved=moved))
            elif r.txt != o.txt:
                found.append(Row(r, o, "register", moved=moved))
            elif r.full != o.full and (r.slot is None or r.slot - dr[r.pos] != o.slot - do[o.pos]):
                found.append(Row(r, o, "frame layout", moved=moved))
            elif moved or r.full != o.full:
                found.append(Row(r, o, "scheduling", moved=moved))
        for r in list(rleft):
            for o in list(oleft):
                if flipped(r, o) or swapped(r, o):
                    found.append(Row(r, o, "operand sort"))
                elif two_address(r, o):
                    found.append(Row(r, o, "register", "add and lea are the same form here"))
                elif stack_adjust(r, o):
                    found.append(Row(r, o, "frame layout"))
                elif shifted(r, o, rs + os_):
                    found.append(Row(r, o, "scheduling", "the scheduler moves this across an add to its base register"))
                else:
                    continue
                rleft.remove(r)
                oleft.remove(o)
                break
        for fused, split, make in ((rleft, oleft, lambda f, x: Row(f, x, "scheduling", "fused here, split by the -G5 pass there")), (oleft, rleft, lambda f, x: Row(x, f, "scheduling", "fused here, split by the -G5 pass there"))):
            for x in list(fused):
                parts = fused_pair(x, split)
                if parts:
                    found.append(make(x, parts[0]))
                    fused.remove(x)
                    for y in parts:
                        split.remove(y)
        for side, make in ((rleft, lambda x: Row(x, None, "code shape")), (oleft, lambda x: Row(None, x, "code shape"))):
            for x in side:
                row = make(x)
                if x.mn == "nop":
                    row.stage, row.note = "scheduling", "padding"
                found.append(row)
        for row in found:
            row.region = n
        rows += found
        spans.append({"rs": rs, "os": os_, "pairs": pairs})
    lone = {}
    for row in rows:
        if row.stage == "code shape" and row.o and not row.r:
            lone.setdefault(row.o.txt, []).append(row)
    gone = []
    for row in rows:
        if row.stage == "code shape" and row.r and not row.o and lone.get(row.r.txt):
            other = lone[row.r.txt].pop(0)
            row.o, row.stage, row.moved, row.note = other.o, "scheduling", True, "moved across a branch"
            gone.append(other)
    return [x for x in rows if x not in gone], spans


def reg_number(name):
    return FAMILY.index(family(name))


class Registers:
    def __init__(self, fn, graph, table):
        self.fn, self.g, self.table = fn, graph, table
        self.final = fn.get("final") or {}
        self.target = {}

    def rep(self, node):
        info = self.g.nodes.get(node) if self.g else None
        while info and info["flags"] & 0x800 and info["alias"] in self.g.nodes and info["alias"] != node:
            node = info["alias"]
            info = self.g.nodes[node]
        return node

    def nodes_of(self, row):
        pre = (self.fn.get("slots_pre") or {}).get(row["a"]) if row else None
        out = {}
        for k, how, node in pre or ():
            if node < 0x20:
                continue
            if how == "r":
                reg = row["d"][k] & 0xffff
            elif row["m"][k]:
                reg = row["m"][k][3] if how == "b" and row["k"][k] & 0xf == 5 else row["m"][k][2]
            else:
                continue
            out[family(regname(reg))] = "%x" % node
        return out

    def color(self, node):
        info = self.final.get(node)
        return info["flags"] & 0x3f if info else None

    def spilled(self, node):
        info = self.g.nodes.get(node) if self.g else None
        return bool(info and info["flags"] & 0x40) or bool((self.final.get(node) or {}).get("flags", 0) & 0x40)

    def learn(self, rows):
        for row in rows:
            if row.stage != "register" or not row.o or not row.r or len(row.o.regs) != len(row.r.regs):
                continue
            nodes = self.nodes_of(row.o.row)
            for a, b in zip(row.o.regs, row.r.regs):
                node = nodes.get(family(a))
                if node and family(a) != family(b):
                    node = self.rep(node)
                    if self.color(node) is not None and FAMILY[self.color(node) & 7] == family(a):
                        self.target.setdefault(node, set()).add(family(b))

    def reachable(self, node, reg):
        g = self.g
        if not g or node not in g.adj:
            return False
        held = set()
        for nb in g.adj[node]:
            nb = self.rep(nb)
            want = self.target.get(nb)
            if want:
                held |= {reg_number(x) for x in want}
            elif int(nb, 16) < 0x20:
                held.add(g.nodes[nb]["flags"] & 0x3f)
            else:
                c = self.color(nb)
                if c is not None:
                    held.add(c)
        want = reg_number(reg)
        if want in held:
            return False
        for r in self.table[:g.K]:
            if r == want:
                return True
            if r not in held:
                return False
        return False

    def decide(self, row, copies):
        o, r = row.o, row.r
        if row.note:
            row.stage, row.note = "coloring", "a value coalesced with its source here, a register of its own in retail"
            return
        nodes = self.nodes_of(o.row)
        verdicts = []
        for a, b in zip(o.regs, r.regs):
            fa, fb = family(a), family(b)
            if fa == fb:
                continue
            node = nodes.get(fa)
            if (fa, fb) in copies or (fb, fa) in copies:
                verdicts.append(("scheduling", "the scheduler rewrites this operand across the copy between %s and %s" % (fa, fb)))
            elif node is None:
                verdicts.append(("renaming", "%s here was picked after coloring (a reload or split load), not by a graph node" % fa))
            else:
                node = self.rep(node)
                if self.spilled(node):
                    verdicts.append(("renaming", "node %s is spilled; %s only serves a reload, picked after coloring" % (node, fa)))
                elif self.color(node) is not None and FAMILY[self.color(node) & 7] != fa:
                    verdicts.append(("renaming", "node %s is colored %s; a later pass moved this operand to %s" % (node, FAMILY[self.color(node) & 7], fa)))
                elif len(self.target.get(node, ())) > 1:
                    verdicts.append(("coloring", "node %s has several registers in retail, so retail has more webs or copies of it" % node))
                elif self.reachable(node, fb):
                    verdicts.append(("coloring", "node %s can take %s in a coloring: every earlier table register is held by a neighbor" % (node, fb)))
                else:
                    verdicts.append(("renaming", "node %s cannot get %s from coloring (a table register ahead of it is free), so a pass after coloring must give it" % (node, fb)))
        if not verdicts:
            row.stage, row.note = "code shape", "operands differ in form"
            return
        verdicts.sort(key=lambda v: PIPELINE.index(v[0]))
        row.stage, row.note = verdicts[0]


def register_pairs(row):
    if not row.o or not row.r or len(row.o.regs) != len(row.r.regs):
        return []
    return [(family(a), family(b)) for a, b in zip(row.o.regs, row.r.regs) if family(a) != family(b)]


def classify(fn, ret, ours, graph=None, table=()):
    code_rows(fn, ours)
    rows, spans = compare(ret, ours)
    regs = Registers(fn, graph, table)
    regs.learn(rows)
    for n, span in enumerate(spans):
        here = [x for x in rows if x.region == n]
        copies = {(family(o.ops[0]), family(o.ops[1])) for o in span["os"] if o.mn == "mov" and len(o.regs) == 2 and "[" not in o.ops[0] + o.ops[1]}
        for row in here:
            if row.stage == "register":
                regs.decide(row, copies)
        one_sided = [x for x in here if x.stage == "code shape" and is_reload(x.r or x.o)]
        if one_sided and any(x.stage == "renaming" for x in here):
            for row in one_sided:
                row.stage, row.note = "renaming", "a reload kept on one side only; reload registers are picked after coloring"
    swaps = {pair for x in rows if x.stage == "coloring" and not x.note.startswith("a value") for pair in register_pairs(x)}
    for row in rows:
        if row.stage == "renaming" and "later pass" in row.note and set(register_pairs(row)) & swaps:
            row.stage, row.note = "coloring", "the same swap as a colored node, carried here by copy forwarding"
    return rows, spans


def frame_target(fn, spans):
    rows = {}
    for span in spans:
        for r, o in span["pairs"]:
            if r.slot is None or o.slot is None or not o.row:
                continue
            for m in o.row.get("m") or ():
                if m and m[1] and m[2] in (4, 5):
                    rows.setdefault(m[1], []).append(r.slot - o.slot)
    out = {}
    for r in (fn.get("frame") or {}).get("list", ()):
        ds = rows.get(r["sym"])
        if ds and "offset" in r:
            out[r["addr"]] = r["offset"] + max(set(ds), key=ds.count)
    return out
