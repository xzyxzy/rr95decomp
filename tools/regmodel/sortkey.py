import collections, struct
from toolchain import msvc400

M32 = 0xffffffff
_img = None


def opflags(op):
    global _img
    if _img is None:
        d = open(msvc400() / "bin" / "c2.exe", "rb").read()
        pe = struct.unpack_from("<I", d, 0x3c)[0]
        nsec, opt = struct.unpack_from("<H", d, pe + 6)[0], struct.unpack_from("<H", d, pe + 20)[0]
        _img = (d, [struct.unpack_from("<IIII", d, pe + 24 + opt + i * 40 + 8) for i in range(nsec)])
    d, secs = _img
    r = 0x484828 + op * 2 - 0x400000
    for vs, va, rs, ro in secs:
        if va <= r < va + max(vs, rs):
            return struct.unpack_from("<H", d, ro + r - va)[0]
    return 0


def s8(v):
    v &= 0xff
    return v - 256 if v >= 128 else v


def sar(v, n):
    v &= M32
    if v & 0x80000000:
        v -= 1 << 32
    return (v >> n) & M32


def leaf_sym(key):
    x = key & M32
    a = x >> 8
    d = ((a - x) & M32) >> 4
    return ((d - a + x) & 0xf) | 0x10


def leaf_const(v):
    edx = v & M32
    esi = sar(edx, 16)
    eax = (edx - esi) & M32
    ecx = sar((esi - edx) & M32, 8)
    eax = sar((eax + ecx) & M32, 4)
    return (eax - ecx - edx + esi) & 0xf


def model_leaf(leaf, shift=None):
    if leaf[0] == "T":
        return 0x10
    if leaf[0] == "S":
        d = shift[1] if shift and leaf[1] >= shift[0] else 0
        return leaf_sym(leaf[1] + d)
    if leaf[0] == "C":
        return leaf_const(leaf[1])
    op = leaf[1]
    return (((op >> 4) - op) & 0xf) | 0x10


def model_comb(rec, e, x):
    op = rec["op"]
    cls = opflags(op) & 3
    if cls == 0:
        if op == 0x44:
            return x
        return ((((op >> 4) - op + x + e) & 0xf) | ((x + e + 0x20) & 0xfff0)) & 0xffff
    if cls == 3:
        return ((((op >> 4) - op + x + e) & 0xf) | ((x + e + 0x70) & 0xfff0)) & 0xffff
    if op == 0x30:
        return ((((s8(op) >> 4) - s8(op) + e) & 0xf) | ((e + 0x10) & 0xfff0)) & 0xffff
    if op == 0x31 or (op == 0x34 and rec.get("strip")):
        return e
    return ((((s8(op) >> 4) - s8(op) + e) & 0xf) | ((e + 0x20) & 0xfff0)) & 0xffff


def replay(ev, shift=None):
    stats = collections.Counter()
    lastret, lastcomb, edi_model, out = {}, {}, {}, []
    for r in ev:
        if r["k"] == "comb":
            stats["keys"] += 1
            if "leaf" in r:
                m_local = model_leaf(r["leaf"])
                m = model_leaf(r["leaf"], shift)
                edi_model[r["n"]] = (0, 0)
            else:
                m_local = model_comb(r, r["e"], r["x"])
                e = lastret.get(r["c0"])
                x = lastret.get(r["c1"]) if r["c1"] else (0, 0)
                me = e[1] if e is not None and e[0] == r["e"] else r["e"]
                mx = x[1] if x is not None and x[0] == r["x"] else r["x"]
                m = model_comb(r, me, mx)
                edi_model[r["n"]] = (r["x"], mx)
            stats["keys_ok"] += m_local == r.get("r")
            lastret[r["n"]] = (r.get("r"), m)
            lastcomb[r["n"]] = r
        elif r["k"] == "swap":
            stats["swaps"] += 1
            c = lastcomb.get(r["n"])
            ma, mb = r["h0c"], r["h10"]
            if c is not None and "c0" in c:
                a0, b0 = lastret.get(c["c0"]), lastret.get(c["c1"])
                if a0 and a0[0] == r["h0c"]:
                    ma = a0[1]
                if b0 and b0[0] == r["h10"]:
                    mb = b0[1]
            actual, pred = r["h10"] > r["h0c"], mb > ma
            stats["swaps_ok"] += pred == actual
            edi_model[r["n"]] = (r.get("r"), ma if pred else mb)
            out.append(("swap", r, ma, mb, actual, pred))
        elif r["k"] == "reas":
            stats["rotates"] += 1
            c = lastcomb.get(r["n"])
            mh, mm = r["h10"], r["m"]
            if c is not None and "c0" in c:
                b0 = lastret.get(c["c1"])
                if b0 and b0[0] == r["h10"]:
                    mh = b0[1]
                em = edi_model.get(c["c0"])
                if em and em[0] == r["m"]:
                    mm = em[1]
            actual, pred = r["m"] < r["h10"], mm < mh
            stats["rotates_ok"] += pred == actual
            out.append(("rotate", r, mm, mh, actual, pred))
    return stats, out


def own_first(ev):
    keys = [r["leaf"][1] for r in ev if r["k"] == "comb" and r.get("leaf", ("",))[0] == "S"
            and r["leaf"][2].startswith("_") and not r["leaf"][2].startswith(("_g_", "__imp_"))]
    return min(keys) if keys else None


def operands(ev, n, depth=0):
    recs = {r["n"]: r for r in ev if r["k"] == "comb"}

    def walk(m, d):
        r = recs.get(m)
        if r is None or d > 12:
            return "?"
        if "leaf" in r:
            lf = r["leaf"]
            return lf[2].lstrip("_") if lf[0] == "S" else ("%d" % lf[1] if lf[0] == "C" else "tmp")
        kids = [walk(r["c0"], d + 1)] + ([walk(r["c1"], d + 1)] if r["c1"] else [])
        return "op%x(%s)" % (r["op"], ", ".join(kids))
    r = recs.get(n)
    if not r or "c0" not in r:
        return "?", "?"
    return walk(r["c0"], depth), walk(r["c1"], depth) if r["c1"] else "-"


def whatif(ev, delta, k0=None):
    k0 = own_first(ev) if k0 is None else k0
    st0, base = replay(ev)
    st1, moved = replay(ev, shift=(k0, delta))
    flips = []
    for a, b in zip(base, moved):
        if a[5] != b[5]:
            flips.append((a[0], a[1], b))
    return k0, flips
