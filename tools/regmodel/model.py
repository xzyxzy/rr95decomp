import argparse, json, os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from collections import Counter, defaultdict
import stages
from toolchain import OUT, retail

REGS = (0, 1, 2, 6, 7, 3, 5)
RN = ("EAX", "ECX", "EDX", "EBX", "ESP", "EBP", "ESI", "EDI")
FREE = 0x20


def rname(c):
    if c is None:
        return "-"
    return RN[c] if c < 8 else ("none" if c == FREE else "c%d" % c)


def tdiv(a, b):
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


bare = stages.bare


def load(path, func=None):
    cap = json.load(open(path))
    fns = cap["functions"]
    if func is None:
        return cap, fns
    for k, v in fns.items():
        if k == func or bare(k) == bare(func):
            return cap, v
    raise SystemExit("%s not in %s (has %s)" % (func, path, ", ".join(sorted(bare(k) for k in fns))))


class Graph:
    def __init__(self, it, creation=None):
        self.K = it["globals"]["K"]
        self.nodes = {n["id"]: n for n in it["nodes"]}
        self.adj = {i: list(n["adj"]) for i, n in self.nodes.items()}
        self.weight = {i: n["weight"] for i, n in self.nodes.items()}
        self.deg0 = {i: n["degree"] for i, n in self.nodes.items()}
        self.flags = {i: n["flags"] for i, n in self.nodes.items()}
        self.creation = creation or []
        self.layout = sorted((n["group"], n["bucket"], n["pos"], i) for i, n in self.nodes.items())
        self.fixed = {i: n["flags"] & 0x3f for i, n in self.nodes.items() if n["group"] == 0}
        self.names = {i: label(n) for i, n in self.nodes.items()}
        self.worklist = None

    def pseudo(self):
        return [i for g, b, p, i in self.layout if g]

    def active(self):
        return [i for i in self.pseudo() if not self.flags[i] & 0x800]

    def build_worklist(self):
        if self.worklist is not None:
            return list(self.worklist)
        return list(reversed(self.active()))

    def set_weight(self, i, w):
        self.weight[i] = w

    def edge(self, a, b, add):
        if add and b not in self.adj[a]:
            self.adj[a].insert(0, b)
            self.adj[b].insert(0, a)
            self.deg0[a] += 1
            self.deg0[b] += 1
        elif not add and b in self.adj[a]:
            self.adj[a].remove(b)
            self.adj[b].remove(a)
            self.deg0[a] -= 1
            self.deg0[b] -= 1

    def relayout(self, newid, creation):
        buckets = defaultdict(list)
        for i in creation:
            if i in self.nodes and self.nodes[i]["group"]:
                v = newid.get(i, int(i, 16))
                buckets[(self.nodes[i]["group"], v & 31)].insert(0, i)
        lay = [x for x in self.layout if x[0] == 0]
        for (gr, b), ids in buckets.items():
            for p, i in enumerate(ids):
                lay.append((gr, b, p, i))
        self.layout = sorted(lay)
        self.worklist = None

    def context(self, symtab, k):
        return self.renumber(symtab, k)

    def shift_temps(self, first, k):
        newid = {i: int(i, 16) + k for i in self.pseudo() if int(i, 16) >= max(first, 0x8000)}
        self.relayout(newid, list(self.creation) + [i for i in self.pseudo() if i not in self.creation])
        return newid

    def renumber(self, symtab, k=0, drop=(), add_temp=(), add_web=(), drop_web=(), symbols=()):
        def sym(e):
            for i in e["ids"]:
                y = (self.nodes.get(i) or {}).get("sym") or {}
                if y and y.get("class") != 0x18:
                    return y
            return None
        for i in list(drop) + list(drop_web):
            if i in self.nodes and not self.flags[i] & 0x800:
                raise SystemExit("node %s takes part in this pass, so removing it changes the graph, not only the numbering" % i)
        temp = lambda e: e.get("kind") == 0x18
        gone = [e for e in symtab if temp(e) and set(e["ids"]) & set(drop)]
        new = [e for e in symtab if temp(e) and set(e["ids"]) & set(add_temp)]
        shift = lambda f: f + 4 * sum(1 for d in gone if d["frame"] > f) - 4 * sum(1 for n in new if n["frame"] >= f)
        own = [y["num"] for y in (sym(e) for e in symtab) if y and y.get("class") in (1, 2, 3) and y.get("name")]
        k0 = min(own) if own else None
        rows = []
        for e in symtab:
            if e in gone:
                continue
            order = (0, -e["ins"]) if e.get("ins") is not None else (1, e["pos"])
            ids = [None if i == "0" else i for i in numbered(e) if i not in drop_web]
            if temp(e) and "frame" in e:
                bucket = shift(e["frame"]) & 31
            else:
                y = sym(e)
                bucket = (e["bucket"] + k) & 31 if y is not None and k0 is not None and y["num"] >= k0 else e["bucket"]
                name = ((y or {}).get("name") or "").lstrip("_").lower()
                bucket = (bucket + sum(d for sym, d in symbols if plain_symbol(sym) == plain_symbol(name))) & 31
                for spec in add_web:
                    var, _, blk = spec.partition("@")
                    if var.lower() in (name, *e["ids"]):
                        ends = [bl[1] for bl in e.get("blocks", [])]
                        at = len(ids) if not blk else sum(1 for x in ends if x >= int(blk))
                        ids.insert(min(at, len(ids)), None)
            rows.append((bucket, order, ids))
        for e in new:
            order = (0, -(e["ins"] - 0.5)) if e.get("ins") is not None else (1, e["pos"] - 0.5)
            rows.append(((shift(e["frame"]) + 4) & 31, order, [None]))
        rows.sort(key=lambda r: (r[0], r[1]))
        walk = [i for r in rows for i in r[2]]
        old = [i for e in symtab for i in numbered(e)]
        first = [i for e in sorted(symtab, key=lambda e: (e["bucket"], e["pos"])) for i in numbered(e)]
        base = next((int(i, 16) - n for n, i in enumerate(first) if i != "0"), 0x4020)
        last = max((int(i, 16) for i in old if i != "0"), default=0x401f)
        newid = {i: base + n for n, i in enumerate(walk) if i is not None}
        delta = len(walk) - len(old)
        for i in self.pseudo():
            v = int(i, 16)
            if i not in newid and 0x4000 <= v < 0x8000:
                newid[i] = v + delta if v > last else 0x7e00 + (v & 0xff)
        made = [i for i in walk if i is not None]
        rest = [i for i in self.creation if i not in made] + [i for i in self.pseudo() if i not in self.creation and i not in made]
        self.relayout(newid, made + rest)
        return newid

    def check_layout(self):
        save = list(self.layout)
        rest = [i for i in self.pseudo() if i not in self.creation]
        self.relayout({}, list(self.creation) + rest)
        same = save == self.layout
        self.layout = save
        return same


def plain_symbol(name):
    return re.sub(r"^(_*imp_)?_*|@\d+$", "", name or "").lower()


def numbered(e):
    if e.get("typ", 0) & 0xff == 8:
        return e["ids"]
    return e.get("slots", e["ids"])


def label(n):
    s = n.get("sym")
    if s and s.get("name"):
        return bare(s["name"])
    return None


def costs(g):
    c = {}
    for i in g.pseudo():
        w, d = g.weight[i], g.deg0[i]
        c[i] = (3000000, 3000000) if w == 30000 or d == 0 else (tdiv(w * 100, d), w * 100)
    return c


def simplify(g, mode, deg, cost):
    work = g.build_worklist()
    deg = dict(deg)
    K = g.K
    stack, steps = [], []
    while work:
        best = 0
        for j in range(1, len(work)):
            bd, cd = deg[work[best]], deg[work[j]]
            if bd < K:
                if cd < K and bd < cd:
                    best = j
            elif cd < K or cost[work[j]][mode] < cost[work[best]][mode]:
                best = j
        n = work[best]
        if deg[n] < K:
            ties = [x for x in work if x != n and deg[x] == deg[n]]
        else:
            ties = [x for x in work if x != n and deg[x] >= K and cost[x][mode] == cost[n][mode]]
        work.pop(best)
        steps.append((n, deg[n], deg[n] >= K, ties))
        stack.insert(0, n)
        for nb in g.adj[n]:
            if nb in deg:
                deg[nb] -= 1
    return stack, steps


def select(g, order):
    color = dict(g.fixed)
    for i in g.pseudo():
        color[i] = FREE
    spilled, why = [], {}
    for n in order:
        used, holders = 0, {}
        for nb in g.adj[n]:
            c = color.get(nb, FREE)
            if c != FREE:
                used |= 1 << (c & 31)
                holders.setdefault(c, []).append(nb)
        pick = None
        for r in REGS[:g.K]:
            if not used & (1 << r):
                pick = r
                break
        why[n] = holders
        if pick is None:
            spilled.insert(0, n)
        else:
            color[n] = pick
    return spilled, color, why


def run(g, plan=None):
    cost = costs(g)
    deg_full = {i: len(g.adj[i]) for i in g.nodes}
    deg = {i: g.deg0[i] for i in g.nodes}
    modes, best, bestsum, last = [], None, None, 2
    for mode in (0, 1):
        order, steps = simplify(g, mode, deg, cost)
        deg = deg_full
        spilled, color, why = select(g, order)
        s = sum(g.weight[i] for i in spilled)
        modes.append({"mode": mode, "order": order, "steps": steps, "spilled": spilled, "sum": s, "color": color, "why": why})
        if not spilled:
            best, last = mode, mode
            break
        if best is None or s < bestsum:
            best, bestsum = mode, s
    chosen = best if plan is None else plan
    if chosen == last:
        return {"modes": modes, "winner": chosen, "final": modes[-1], "redo": None, "cost": cost}
    order, steps = simplify(g, chosen, deg_full, cost)
    spilled, color, why = select(g, order)
    redo = {"mode": chosen, "order": order, "steps": steps, "spilled": spilled, "sum": sum(g.weight[i] for i in spilled), "color": color, "why": why}
    return {"modes": modes, "winner": chosen, "final": redo, "redo": redo, "cost": cost}


def postpass(g, color, glob, ebx_phys, rewrite_flag=0):
    flags = dict(g.flags)
    weight = dict(g.weight)
    for i in g.pseudo():
        flags[i] = (flags[i] & ~0x3f) | color.get(i, FREE)
    used = {r: 0 for r in range(3, 8)}
    wsum = {r: 0 for r in range(3, 8)}
    spill = []
    ids = [i for gg, b, p, i in g.layout if gg]
    grp = {i: gg for gg, b, p, i in g.layout}
    for i in ids:
        fl = flags[i]
        if not fl & 0x800:
            c = fl & 0x3f
            if c != FREE:
                if not fl & 0x4000 or weight[i] > 0:
                    if c > 2:
                        used[c] = 1
                        if not fl & 0x4000:
                            wsum[c] = 30000
                        elif wsum[c] < 30001:
                            wsum[c] += weight[i]
                else:
                    spill.insert(0, i)
                    if c > 2:
                        used[c] = 1
        else:
            rep = g.nodes[i]["alias"]
            if rep in flags and flags[rep] & 0x4000 and flags[rep] & 0x3f != FREE:
                rc = flags[rep] & 0x3f
                if grp[i] == 2:
                    if rc > 2:
                        wsum[rc] = 30000
                elif weight[rep] < 1:
                    spill.insert(0, i)
                else:
                    weight[i] = 1
    changed, ebp_dropped, ebp_used = False, False, glob.get("ebp_used", 0)
    dropped = []
    for r in range(3, 8):
        if used[r] and wsum[r] < 3 - (glob.get("opt", 1) == 0):
            changed = True
            used[r] = 0
            dropped.append(r)
            if r == 5:
                ebp_used, ebp_dropped = 0, True
    if changed:
        for i in ids:
            fl = flags[i] & 0xffff
            if fl & 0x4000:
                c = (flags[g.nodes[i]["alias"]] & 0x3f) if fl & 0x800 else fl & 0x3f
                if c != FREE and c > 2 and weight[i] > 0 and not used[c]:
                    spill.insert(0, i)
    spilled = []
    for i in spill:
        if flags[i] & 0x800 and int(i, 16) & 0x8000:
            continue
        flags[i] |= 0x440
        spilled.append(i)
    recolor = False
    if spill and rewrite_flag:
        if ebp_dropped:
            ebp_used = 1
    elif changed and ebp_used and not used[3] and ebx_phys and not ebx_phys["flags"] & 0x1000 and not ebx_phys["adj"]:
        for i in ids:
            if flags[i] & 0x3f == 5:
                flags[i] = (flags[i] & ~0x3c) | 3
        ebp_used, recolor = 0, True
    return {"flags": flags, "weight": weight, "spilled": spilled, "dropped": dropped, "wsum": wsum, "recolor": recolor, "ebp_used": ebp_used}


def replay_function(fn, edits=None, at=None):
    out = []
    its = [it for it in fn["iterations"] if "nodes" in it]
    for k, it in enumerate(its):
        g = Graph(it, fn.get("creation"))
        if edits and (it["iter"] == at if at else k == len(its) - 1):
            edits(g)
        out.append((it, g, run(g, (it.get("plan_forced") or [None, None])[1])))
    return out


def pick(res, at):
    for x in res:
        if at is not None and x[0]["iter"] == at:
            return x
    if at is not None:
        raise SystemExit("no coloring pass in iteration %d (have %s)" % (at, ", ".join(str(x[0]["iter"]) for x in res)))
    return res[-1]


def final_flags(fn, g, r):
    glob = dict(fn.get("post_globals") or {})
    passes = r["modes"] + ([r["redo"]] if r["redo"] else [])
    glob["ebp_used"] = int(any(c == 5 for p in passes for i, c in p["color"].items() if i in g.nodes and g.nodes[i]["group"]))
    if "post_in" in fn:
        pp = postpass(g, r["final"]["color"], glob, fn.get("ebx_phys"), (fn.get("final_globals") or {}).get("rewrite", 0))
        return pp["flags"], pp
    return {i: (g.flags[i] & ~0x3f) | r["final"]["color"].get(i, FREE) for i in g.pseudo()}, None


def numbering_rules(fn):
    keyed = buckets = multi = by_end = by_start = 0
    for e in fn.get("symtab") or []:
        if "kind" in e:
            keyed += 1
            want = e["frame"] if e["kind"] == 0x18 else e["num"] + e.get("offset", 0)
            buckets += (want & 31) == e["bucket"]
        bl = e.get("blocks") or []
        if len(bl) > 1:
            multi += 1
            by_end += all(bl[i][1] >= bl[i + 1][1] for i in range(len(bl) - 1))
            by_start += all(bl[i][0] >= bl[i + 1][0] for i in range(len(bl) - 1))
    return {"keyed": keyed, "buckets": buckets, "multi": multi, "by_end": by_end, "by_start": by_start}


def validate(fn):
    rep, ok = [], True
    res = replay_function(fn)
    for it, g, r in res:
        line = {"iter": it["iter"], "nodes": len(g.active()), "pseudo": len(g.pseudo()), "layout": g.check_layout()}
        cost = r["cost"]
        line["cost_ok"] = sum(1 for i in g.pseudo() if cost[i] == (g.nodes[i]["cost0"], g.nodes[i]["cost1"]))
        ours = r["modes"] + ([r["redo"]] if r["redo"] else [])
        cm = it["modes"]
        good = len(ours) == len(cm) and line["cost_ok"] == line["pseudo"]
        detail = []
        for a, b in zip(ours, cm):
            o = a["order"] == b["order"]
            sp = a["spilled"] == b["spilled"]
            cc = sum(1 for i, c in b["colors"].items() if a["color"].get(i) == c)
            extra = [i for i in g.pseudo() if a["color"].get(i, FREE) != FREE and i not in b["colors"]]
            detail.append("mode %d%s order %s, spills %s (sum %d), colors %d/%d" % (a["mode"], " again" if b.get("redo") else "",
                          "ok" if o else "DIFF", "ok" if sp else "DIFF", a["sum"], cc, len(b["colors"])))
            good = good and o and sp and cc == len(b["colors"]) and not extra and a["mode"] == b["mode"]
        line["detail"] = detail
        ev = [e for e in it.get("spill_events", []) if e["site"] == "coloring"]
        if ev or r["final"]["spilled"]:
            good = good and bool(ev) and ev[0]["nodes"] == r["final"]["spilled"]
        line["ok"] = good
        ok = ok and good
        rep.append(line)
    final = None
    if res and "final" in fn:
        it, g, r = res[-1]
        flags, pp = final_flags(fn, g, r)
        act = g.active()
        match = sum(1 for i in act if fn["final"].get(i) and (fn["final"][i]["flags"] & 0x7f) == (flags[i] & 0x7f))
        walk = [int(i, 16) for e in sorted(fn.get("symtab") or [], key=lambda e: (e["bucket"], e["pos"])) for i in e["ids"]]
        numbering = walk == sorted(walk) and len(set(walk)) == len(walk)
        g2 = Graph(it, fn.get("creation"))
        g2.context(fn.get("symtab") or [], 0)
        renumber = g2.layout == g.layout
        rules = numbering_rules(fn)
        final = {"active": len(act), "match": match, "numbering": numbering, "renumber0": renumber, "rules": rules,
                 "postpass": {"dropped": [rname(x) for x in pp["dropped"]], "spilled": pp["spilled"], "recolor": pp["recolor"]} if pp else None}
        ok = ok and match == len(act) and numbering and renumber and rules["buckets"] == rules["keyed"]
    elif not res:
        ok = False
    return ok, rep, final


def describe(g, i):
    n = g.nodes.get(i)
    if n is None:
        return i
    if int(i, 16) < 0x20:
        return rname(n["flags"] & 0x3f) + "(fixed)"
    nm = g.names.get(i)
    return "%s%s" % (i, "(" + nm + ")" if nm else "")


def cmd_validate(a):
    cap, fns = load(a.capture)
    names = [k for k in fns if not a.functions or bare(k) in map(bare, a.functions)]
    allok = True
    for k in names:
        ok, rep, final = validate(fns[k])
        allok = allok and ok
        print("%s: %s" % (bare(k), "REPRODUCED" if ok else "MISMATCH"))
        for line in rep:
            print("  iteration %d: %d active nodes, costs %d/%d, layout %s; %s%s" % (line["iter"], line["nodes"], line["cost_ok"], line["pseudo"],
                  "ok" if line["layout"] else "DIFF", "; ".join(line["detail"]), "" if line["ok"] else "  <-- differs"))
        if final:
            pp = final["postpass"]
            ru = final["rules"]
            print("  candidate numbering follows the 32-bucket walk: %s; context renumbering at 0 reproduces the layout: %s" % (
                "yes" if final["numbering"] else "NO", "yes" if final["renumber0"] else "NO"))
            print("  bucket rule (symbol number + element offset, or frame offset, mod 32): %d/%d; multi-web variables %d, webs by descending last block %d, by descending first block %d" % (
                ru["buckets"], ru["keyed"], ru["multi"], ru["by_end"], ru["by_start"]))
            print("  final registers: %d/%d active nodes match%s" % (final["match"], final["active"],
                  ("; post-pass dropped %s, spilled %s%s" % (",".join(pp["dropped"]) or "nothing", ",".join(pp["spilled"]) or "nothing",
                   ", EBP moved to EBX" if pp["recolor"] else "")) if pp else ""))
        if fns[k].get("frame"):
            ck = stages.frame_check(fns[k]["frame"])
            allok = allok and ck["list"] and ck["top"] and ck["match"] == ck["vars"]
            print("  frame layout: count list %s; offsets %d/%d in %d slots" % ("reproduced" if ck["list"] else "DIFFERS", ck["match"], ck["vars"], ck["slots"]))
    return 0 if allok else 1


def find_node(g, key):
    key = key.strip()
    k = key.lower().removeprefix("0x")
    if k in g.nodes:
        return k
    hits = [i for i in g.nodes if (g.names.get(i) or "").lower() == bare(key).lower()]
    live = [i for i in hits if not g.flags[i] & 0x800]
    if len(live) == 1:
        return live[0]
    if len(hits) == 1:
        return hits[0]
    raise SystemExit("no single node for %r%s" % (key, (" (candidates %s)" % ", ".join(hits)) if hits else ""))


def parse_edits(a, symtab=None):
    def edits(g):
        for w in a.weight or []:
            i, v = w.split("=")
            g.set_weight(find_node(g, i), int(v, 0))
        for e in a.edge or []:
            x, y = e.split("-")
            g.edge(find_node(g, x), find_node(g, y), True)
        for e in a.noedge or []:
            x, y = e.split("-")
            g.edge(find_node(g, x), find_node(g, y), False)
        moved = [(x.split("=")[0], int(x.split("=")[1])) for x in a.symbol or []]
        if a.context or a.drop_temp or a.add_temp or a.add_web or a.drop_web or moved:
            g.newid = g.renumber(symtab, a.context or 0, [find_node(g, x) for x in a.drop_temp or []],
                                 [find_node(g, x) for x in a.add_temp or []], a.add_web or [],
                                 [find_node(g, x) for x in a.drop_web or []], moved)
        for spec in a.shift_temps or []:
            first, k = spec.split("=")
            g.newid = g.shift_temps(int(first, 16), int(k, 0))
        for sw in a.swap or []:
            x, y = sw.split(",")
            wl = g.build_worklist()
            p, q = wl.index(find_node(g, x)), wl.index(find_node(g, y))
            wl[p], wl[q] = wl[q], wl[p]
            g.worklist = wl
    return edits


def plans(g, r):
    out = []
    for m in r["modes"]:
        out.append("mode %d (%s): %s" % (m["mode"], "cost per degree" if m["mode"] == 0 else "cost alone",
                   ("spills %d nodes, weight sum %d: %s" % (len(m["spilled"]), m["sum"], ", ".join(describe(g, i) for i in m["spilled"])))
                   if m["spilled"] else "colors every node"))
    if len(r["modes"]) == 2 and r["modes"][0]["spilled"] and r["modes"][1]["spilled"]:
        d = r["modes"][1]["sum"] - r["modes"][0]["sum"]
        out.append("mode %d wins by %d%s" % (r["winner"], abs(d), " (a tie keeps mode 0)" if d == 0 else ""))
    return out


def cmd_sweep(a, fn):
    nid, rng = a.sweep.split("=")
    lo, hi = (int(x, 0) for x in rng.split(":"))
    base = replay_function(fn)
    it, g0, r0 = pick(base, a.iter)
    key = find_node(g0, nid)
    print("%s iteration %d: sweeping the weight of %s (now %d)" % (bare(fn["name"]), it["iter"], describe(g0, key), g0.weight[key]))
    for w in range(lo, hi + 1):
        a.weight = (a.weight or [])[:0] + ["%s=%d" % (key, w)]
        it1, g1, r1 = pick(replay_function(fn, parse_edits(a, fn.get("symtab")), it["iter"]), it["iter"])
        sums = " vs ".join("%d" % m["sum"] for m in r1["modes"])
        ch = sum(1 for i in g1.active() if r0["final"]["color"].get(i) != r1["final"]["color"].get(i))
        print("  %5d: winner mode %d (spill sums %s), %d spilled, %d register changes%s" % (w, r1["winner"], sums,
              len(r1["final"]["spilled"]), ch, "" if set(r1["final"]["spilled"]) == set(r0["final"]["spilled"]) else ", different spill set"))


def cmd_replay(a):
    cap, fn = load(a.capture, a.function)
    if a.sweep:
        return cmd_sweep(a, fn)
    base = replay_function(fn)
    new = replay_function(fn, parse_edits(a, fn.get("symtab")), a.iter)
    if not base:
        raise SystemExit("no coloring pass captured")
    (it, g0, r0), (_, g1, r1) = pick(base, a.iter), pick(new, a.iter)
    print("%s iteration %d of %d, %d active nodes, K=%d" % (bare(fn["name"]), it["iter"], base[-1][0]["iter"], len(g1.active()), g1.K))
    print("  before: " + "; ".join(plans(g0, r0)))
    print("  after:  " + "; ".join(plans(g1, r1)))
    c0, c1 = r0["final"]["color"], r1["final"]["color"]
    changed = [i for i in g1.active() if c0.get(i) != c1.get(i)]
    if r1["final"]["spilled"]:
        print("  this pass still spills, so the compiler would rewrite the code and rebuild the graph; the model does not predict that rebuild")
    print("  %d of %d active nodes change register" % (len(changed), len(g1.active())))
    for i in changed:
        print("    %-24s %s -> %s" % (describe(g1, i), rname(c0.get(i)), rname(c1.get(i))))
    if a.all:
        for i in g1.active():
            print("    %-24s %s" % (describe(g1, i), rname(c1.get(i))))


def node_uses(it, i):
    lines = it.get("tuples", {})
    uses = [u for u in it["uses"] if u["id"] == i]
    by = Counter((u["base"], u["mult"]) for u in uses if u["base"] is not None)
    ln = sorted({lines.get(u["tuple"], [None])[0] for u in uses} - {None})
    return uses, by, ln


def edge_lines(it, i):
    lines, out = it.get("tuples", {}), {}
    for e in it["edges"]:
        if i in (e["a"], e["b"]):
            o = e["b"] if e["a"] == i else e["a"]
            if o not in out:
                out[o] = "coalescing" if e["site"] == "merge" else "%s, line %s" % (e["site"], lines.get(e["tuple"], [None])[0])
    return out


def rewrites(fn, i=None):
    pre, post = fn.get("slots_pre") or {}, fn.get("slots_post") or {}
    out = []
    for t, sl in pre.items():
        ps = post.get(t)
        if not ps or len(ps) != len(sl):
            continue
        for a, b in zip(sl, ps):
            if a[2] >= 0x20 and b[2] != a[2] and b[2] < 8 and (i is None or "%x" % a[2] == i):
                out.append((t, a[1], "%x" % a[2], b[2]))
    return out


def explain_node(fn, it, g, r, i, out, nits):
    n = g.nodes[i]
    fin = r["final"]
    col = fin["color"].get(i, FREE)
    nm = g.names.get(i)
    kind = "variable " + nm if nm else ("compiler temporary" if int(i, 16) & 0x4000 else "expression temporary")
    out.append("node %s: %s%s; iteration %d of %d" % (i, kind, ", %d bytes" % n["size"] if n["size"] else "", it["iter"], nits))
    if g.flags[i] & 0x800:
        out.append("  coalesced into %s, so it shares that node's register" % describe(g, n["alias"]))
        return
    fl = fn.get("final", {}).get(i) if it["iter"] == nits else None
    if fl:
        out.append("  final register: %s%s" % (rname(fl["flags"] & 0x3f), "; spilled to memory afterwards by the post-pass" if fl["flags"] & 0x40 and not g.flags[i] & 0x40 else ""))
    else:
        out.append("  register in this pass: %s" % rname(col))
    uses, by, ln = node_uses(it, i)
    if g.flags[i] & 0x40:
        out.append("  an earlier iteration spilled it, so its home is memory and its weight is pinned at 30000; the register serves its loads and stores")
    elif not it["uses"]:
        out.append("  weight %d (this capture was taken with --light, so its breakdown and the edge sources were not recorded)" % g.weight[i])
    else:
        parts = ["%d x %d%s" % (c, b, (" x %d (loop)" % m) if m != 1 else "") for (b, m), c in sorted(by.items(), key=lambda x: -x[1])]
        merges = [m for m in it["merges"] if m["rep"] == i]
        out.append("  weight %d = %s%s" % (g.weight[i], " + ".join(parts) or "0",
                   "".join("; absorbed %s by coalescing (move bonus %d)" % (describe(g, m["merged"]), m["pair"]) for m in merges)))
    if ln:
        out.append("  used on lines " + ", ".join(map(str, ln)))
    if it["iter"] == nits and fn.get("slots_post"):
        rw = rewrites(fn, i)
        own = Counter(rname(x[3]) for x in rw if x[1] == "r")
        mem = Counter(rname(x[3]) for x in rw if x[1] != "r")
        if own:
            out.append("  after coloring, the -G5 load-splitting pass (0x0041debf) put %d of its operands in %s instead" % (
                sum(own.values()), ", ".join("%s x%d" % kv for kv in own.items())))
        if mem:
            out.append("  %d memory operands addressed through it were split into separate loads into %s by that pass" % (
                sum(mem.values()), ", ".join("%s x%d" % kv for kv in mem.items())))
    nb = g.adj[i]
    fixed = [x for x in nb if int(x, 16) < 0x20]
    named = [x for x in nb if g.names.get(x)]
    out.append("  degree %d: %d fixed registers (%s), %d variables, %d temporaries" % (len(nb), len(fixed), ",".join(describe(g, x) for x in fixed) or "none",
               len(named), len(nb) - len(fixed) - len(named)))
    for line in plans(g, r):
        out.append("  plan " + line)
    order = fin["order"]
    if i in order:
        pos = order.index(i)
        st = [x for x in fin["steps"] if x[0] == i][0]
        out.append("  simplify removed it with degree %d (K=%d)%s, so it is colored #%d of %d" % (st[1], g.K,
                   ", choosing it as the cheapest spill candidate" if st[2] else ", trivially colorable", pos + 1, len(order)))
        if len(st) > 3 and st[3]:
            v = getattr(g, "newid", {}).get(i, int(i, 16))
            out.append("  it won a tie (%s) against %s because it comes earlier in the worklist: number %x, bucket %d" % (
                "same cost" if st[2] else "same degree", ", ".join(describe(g, x) for x in st[3][:8]) + (" ..." if len(st[3]) > 8 else ""),
                v, v & 31))
    holders = fin["why"].get(i, {})
    el = edge_lines(it, i)
    taken = []
    for reg in REGS[:g.K]:
        for x in holders.get(reg, []):
            src = el.get(x)
            taken.append("%s by %s%s%s" % (rname(reg), describe(g, x), "" if int(x, 16) < 0x20 else " (#%d)" % (order.index(x) + 1),
                         " [%s]" % src if src else ""))
    out.append("  at its turn: " + ("; ".join(taken) if taken else "no neighbor held a register"))
    free = [rname(reg) for reg in REGS[:g.K] if reg not in holders]
    out.append("  free in table order (EAX ECX EDX ESI EDI EBX EBP): %s -> %s" % (", ".join(free) or "none",
               rname(col) if col != FREE else "no register; it is spilled"))
    if col != FREE and len(free) > 1:
        out.append("  it would take %s only if a neighbor colored before it held %s" % (free[1], rname(col)))


def instr_lookup(fn, off):
    if not fn.get("listing"):
        raise SystemExit("this capture has no listing (it was taken with --quick); capture again without it to explain instructions")
    ins = [x for x in (fn.get("listing") or {}).get("instructions", []) if x["off"] <= off]
    if not ins:
        raise SystemExit("no instruction at offset %#x" % off)
    return ins[-1]


def instr_nodes(fn, it, g, r, x):
    regs = set(re.findall(r"\b(e[abcd]x|e[sd]i|ebp|[abcd][lh]|[abcd]x|si|di|bp)\b", x["text"].lower()))
    fam = {"al": "eax", "ah": "eax", "ax": "eax", "bl": "ebx", "bh": "ebx", "bx": "ebx", "cl": "ecx", "ch": "ecx", "cx": "ecx",
           "dl": "edx", "dh": "edx", "dx": "edx", "si": "esi", "di": "edi", "bp": "ebp"}
    lines = it.get("tuples", {})
    final = fn.get("final", {})
    want = set(x.get("lines") or [x["line"]])
    rw = rewrites(fn)
    moved = {(t, nid) for t, k, nid, reg in rw}

    def dist(ls):
        ls = set(ls) - {None}
        return min(min(abs(l - w) for w in want) for l in ls) if ls else None

    out = []
    for reg in sorted({fam.get(q, q).upper() for q in regs}):
        rc = RN.index(reg)
        cands = []
        for t, k, nid, rr in rw:
            d = dist([lines.get(t, [None])[0]])
            if rr == rc and d is not None and d <= 3:
                cands.append((d, 0, "rewrite" if k == "r" else "load", nid))
        for i in g.active():
            if (final[i]["flags"] & 0x3f if i in final else r["final"]["color"].get(i)) != rc:
                continue
            d = dist([lines.get(u["tuple"], [None])[0] for u in it["uses"] if u["id"] == i and (u["tuple"], i) not in moved])
            if d is not None and d <= 3:
                cands.append((d, 1, "color", i))
        cands = sorted(set(cands))
        best = cands[0][0] if cands else None
        seen, keep = set(), []
        for c in cands:
            if c[0] == best and c[3] not in seen:
                seen.add(c[3])
                keep.append(c)
        out.append((reg, keep))
    return out


def norm(mn, ops):
    if mn.startswith("j"):
        return mn + " L"
    if mn == "call":
        return "call X"
    ops = re.sub(r"0x[0-9a-f]+|\b\d+\b", "N", ops.lower()).replace(" ", "")
    ops = re.sub(r"\[([^\]]*?)[+-]N\]", r"[\1]", ops)
    return (mn + " " + ops).strip()


def code_only(ins):
    for k in range(len(ins) - 1, 0, -1):
        if ins[k][1] in ("ret", "jmp") and ins[k + 1:k + 3] and all(x[1] == "add" and x[2] == "byte ptr [eax], al" for x in ins[k + 1:k + 3]):
            return ins[:k + 1]
    return ins


def disasm(code, base):
    try:
        import capstone
    except ImportError:
        raise SystemExit("--retail needs capstone, which reccmp installs: run this with .venv's Python")
    cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    return [(ins.address, ins.mnemonic, ins.op_str) for ins in cs.disasm(code, base)]


def align_retail(fn, exe, base, addr):
    import difflib, struct
    code = bytes.fromhex(fn["code"])
    data = open(exe, "rb").read()
    pe = struct.unpack_from("<I", data, 0x3c)[0]
    nsec, opt = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]
    raw = None
    for k in range(nsec):
        vs, va, rs, ro = struct.unpack_from("<IIII", data, pe + 24 + opt + k * 40 + 8)
        if va <= base - 0x400000 < va + rs:
            raw = data[ro + base - 0x400000 - va: ro + base - 0x400000 - va + len(code) + 32]
    if raw is None:
        raise SystemExit("retail address %#x is outside the image" % base)
    ours = code_only(disasm(code, 0))
    ret = [x for x in disasm(raw, base) if x[0] - base <= ours[-1][0]]
    a = [norm(m, o) for _, m, o in ret]
    b = [norm(m, o) for _, m, o in ours]
    sm = difflib.SequenceMatcher(None, a, b, autojunk=False)
    idx = [k for k, x in enumerate(ret) if x[0] <= addr][-1]
    mapped, same = len(ours) - 1, False
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if i1 <= idx < i2:
            same = tag == "equal"
            mapped = j1 + idx - i1 if same else min(j1 + idx - i1, max(j1, j2 - 1))
            mapped = min(mapped, len(ours) - 1)
    return ret[idx], ours[mapped], same, round(sm.ratio() * 100, 2)


def cmd_explain(a):
    cap, fn = load(a.capture, a.function)
    res = replay_function(fn)
    it, g, r = pick(res, a.iter)
    nits = res[-1][0]["iter"]
    out = []
    q = a.query
    if q.startswith("+") or re.match(r"^0x[0-9a-fA-F]{6,}$", q):
        if q.startswith("+"):
            off = int(q[1:], 16)
        else:
            base = a.base or retail_base(cap, fn)
            if base is None:
                raise SystemExit("give --base <function address> for a retail address")
            if a.retail is not None:
                rins, oins, same, ratio = align_retail(fn, a.retail or str(retail()), base, int(q, 16))
                off = oins[0]
                out.append("retail %08x  %s %s" % (rins[0], rins[1], rins[2]))
                out.append("ours   +%04x     %s %s   (%s; %.2f%% of instructions align)" % (oins[0], oins[1], oins[2],
                           "same instruction" if same else "inside a run that differs", ratio))
            else:
                off = int(q, 16) - base
                out.append("retail %s is offset +%04x from %#x (mapped by offset; --retail aligns instructions)" % (q, off, base))
        x = instr_lookup(fn, off)
        src = (fn.get("listing") or {}).get("source", {})
        out.append("+%04x  %s" % (x["off"], x["text"]))
        for l in x.get("lines") or [x["line"]]:
            out.append("        %d: %s" % (l, src.get(str(l), src.get(l, "")).strip()))
        for reg, cands in instr_nodes(fn, it, g, r, x):
            if not cands:
                out.append("%s: no allocator node in %s is used within three lines (a fixed use such as a return value or a call)" % (reg, reg))
            for d, pri, how, i in cands:
                out.append("")
                away = "" if d == 0 else " (its use is %d line%s from this instruction's listing group)" % (d, "s" if d > 1 else "")
                if how == "color":
                    out.append("%s is the coloring's register for node %s%s" % (reg, describe(g, i), away))
                else:
                    out.append("%s was picked after coloring by the -G5 load-splitting pass (0x0041debf)%s: it %s node %s" % (
                        reg, away, "holds" if how == "rewrite" else "holds a value loaded through", describe(g, i)))
                explain_node(fn, it, g, r, i, out, nits)
    else:
        explain_node(fn, it, g, r, find_node(g, q), out, nits)
    print("\n".join(out))


def retail_base(cap, fn):
    try:
        text = open(cap["file"], errors="replace").read()
    except OSError:
        return None
    m = re.search(r"FUNCTION: ROADRASH (0x[0-9a-fA-F]+)\s*\n[^\n]*?\b" + re.escape(bare(fn["name"])) + r"\s*\(", text)
    return int(m.group(1), 16) if m else None


def operand_flips(ev, n):
    import sortkey
    k0, flips = sortkey.whatif(ev, n)
    out = []
    for kind, r, b in flips:
        if kind != "swap":
            continue
        x, y = sortkey.operands(ev, r["n"])
        if re.fullmatch(r"-?\d+|-|\?", x) or re.fullmatch(r"-?\d+|-|\?", y):
            continue
        item = "op%x(%s, %s)" % (r["op"], x, y)
        if item not in out:
            out.append(item)
    return out


def cmd_context(a):
    cap, fn = load(a.capture, a.function)
    res = replay_function(fn)
    it, g, r = res[-1]
    base = r["final"]["color"]
    ev = fn.get("sortkeys")
    if ev is None:
        print("no sort keys in this capture (capture with --sortkeys to predict operand-order changes); register predictions assume the IL stays the same")
    else:
        import sortkey
        st, _ = sortkey.replay(ev)
        print("sort model on this capture: keys %d/%d, swaps %d/%d, rotations %d/%d reproduced" % (st["keys_ok"], st["keys"], st["swaps_ok"], st["swaps"],
              st["rotates_ok"], st["rotates"]))
    if len(res) > 1:
        print("note: %d earlier iterations spilled; their decisions are taken as fixed" % (len(res) - 1))
    for n in range(a.first, a.last + 1):
        flips = operand_flips(ev, n) if ev is not None and n else []
        if flips:
            print("%+3d: operand order changes before allocation: %s" % (n, "; ".join(flips)))
            continue
        g2 = Graph(it, fn.get("creation"))
        g2.context(fn["symtab"], n)
        r2 = run(g2)
        c2 = r2["final"]["color"]
        ch = [i for i in g2.active() if c2.get(i) != base.get(i)]
        txt = ", ".join("%s %s->%s" % (describe(g2, i), rname(base.get(i)), rname(c2.get(i))) for i in ch)
        print("%+3d: %s%s" % (n, "same registers" if not ch else "%d register changes: %s" % (len(ch), txt),
              "; this pass would spill" if r2["final"]["spilled"] else ""))


def cmd_nodes(a):
    cap, fn = load(a.capture, a.function)
    res = replay_function(fn)
    it, g, r = pick(res, a.iter)
    col, order = r["final"]["color"], r["final"]["order"]
    print("iteration %d of %d, K=%d; %s" % (it["iter"], res[-1][0]["iter"], g.K, "; ".join(plans(g, r))))
    for i in g.active():
        uses, by, ln = node_uses(it, i)
        print("%-6s %-20s weight %5d degree %3d bucket %d.%-2d colored #%-4s %-4s lines %s" % (i, g.names.get(i) or "", g.weight[i], len(g.adj[i]),
              g.nodes[i]["group"], g.nodes[i]["bucket"], order.index(i) + 1 if i in order else "-", rname(col.get(i)), ",".join(map(str, ln[:10]))))


def needs(fn, key, flag):
    if not fn.get(key):
        raise SystemExit("this capture has no %s: capture again with --stages %s" % (key, flag))
    return fn[key]


def line_range(text):
    if not text:
        return None
    lo, _, hi = text.partition("-")
    return int(lo), int(hi or lo)


def in_range(line, span):
    return span is None or (line is not None and span[0] <= line <= span[1])


def cmd_frame(a):
    cap, fn = load(a.capture, a.function)
    fr = needs(fn, "frame", "frame")
    ck = stages.frame_check(fr)
    names = stages.frame_names(fr["events"])
    print("%s: %d frame symbols in %d slots; the count list %s, offsets predicted %d of %d, frame top %s" % (bare(fn["name"]), ck["vars"], ck["slots"],
          "reproduced" if ck["list"] else "DIFFERS", ck["match"], ck["vars"], "right" if ck["top"] else "WRONG"))
    changes = []
    by_name = {names[r["addr"]].lower(): r["addr"] for r in fr["list"]}
    print("(temp181 is the first temporary counted on line 181)") if any(n.startswith("temp") for n in by_name) else None
    for spec in a.count or []:
        m = re.fullmatch(r"([\w.]+)=([+-]?\d+)(?:@(-?\d+))?", spec)
        if not m or m.group(1).lower() not in by_name:
            raise SystemExit("--count wants SYM=+N[@K] with one of: " + ", ".join(sorted(by_name)))
        changes.append((by_name[m.group(1).lower()], int(m.group(2)), int(m.group(3) or 1) - 1))
    base = {r["addr"]: r.get("offset") for r in fr["list"]}
    offs, order, top = stages.layout(fr, stages.forced_rows(fr, changes) if changes else None)
    print("frame offsets are below the frame's top; slots are sorted by count per byte, densest lowest, the larger slot first on a tie")
    for sl in reversed(order):
        moved = [names[r["addr"]] for r in sl["rows"] if base.get(r["addr"]) != offs[r["addr"]]]
        print("  %6d  size %-5d count %-4d %7.1f per kB  %s%s" % (sl["offset"], sl["size"], sl["count"], stages.density(sl) if sl["size"] else 0,
              ", ".join(names[r["addr"]] for r in sl["rows"]), "  (moved)" if moved else ""))
    if changes:
        print("%d of %d symbols change offset" % (sum(1 for x, v in base.items() if v != offs[x]), len(base)))
    if a.refs:
        for e in fr["events"]:
            if names[e[4]].lower() == a.refs.lower():
                print("  +%d on line %s" % (e[2], e[3]))


def cmd_sched(a):
    cap, fn = load(a.capture, a.function)
    entry, leave = needs(fn, "il_entry", "sched"), needs(fn, "il_exit", "sched")
    span, lines = line_range(a.lines), stages.il_lines(entry)
    pick = lambda rows: [r for r in stages.emitted(rows) if in_range(lines.get(r["a"]), span)]
    x, y = pick(entry), pick(leave)
    print("%-6s %-46s %s" % ("line", "scheduler's input", "scheduler's output"))
    for k in range(max(len(x), len(y))):
        p, q = x[k] if k < len(x) else None, y[k] if k < len(y) else None
        print("%-6s %-46s %-46s %s" % (lines.get(q["a"]) if q else "", stages.il_text(p) if p else "", stages.il_text(q) if q else "", "" if p and q and p["a"] == q["a"] else "moved"))
    for d in fn.get("deps") or []:
        if a.deps and in_range(lines.get(d[0]["a"]), span) and in_range(lines.get(d[1]["a"]), span):
            desc = lambda m: "%s%+d %d bytes%s%s" % (m.get("sym") or "reg", m.get("disp") or 0, m["size"], " store" if m["rw"] & 2 else "", " location %s" % m["loc"] if "loc" in m else "")
            print("  %-13s line %s %s | line %s %s" % (d[2], lines.get(d[0]["a"]), desc(d[0]), lines.get(d[1]["a"]), desc(d[1])))


def reg_or_none(r):
    return "-" if r is None else stages.regname(r) if r < 8 or r == 0x18 else "none" if r == 0x1a else "r%x" % r


def cmd_recy(a):
    cap, fn = load(a.capture, a.function)
    visits = needs(fn, "recy", "recy")
    span = line_range(a.lines)
    texts = {r["a"]: stages.il_text(r) for r in stages.emitted(fn.get("il_entry") or [])}
    renamed = [v for v in visits if v.get("before") != v.get("after")]
    print("%s: %d instructions visited, %d renamed" % (bare(fn["name"]), len(visits), len(renamed)))
    for v in visits:
        if not in_range(v["line"], span) or (span is None and v not in renamed):
            continue
        cand = " candidates " + ",".join(stages.regname(c) for c in v["cand"] if c < 8) if "cand" in v else ""
        change = " renamed %s to %s" % (reg_or_none(v["before"]), reg_or_none(v["after"])) if v.get("before") != v.get("after") else ""
        print("  line %-5s .%-2d %-34s last %-4s before it %-4s%s%s" % (v["line"], v["nth"], texts.get(v["a"], ""), reg_or_none(v["last"]), reg_or_none(v["prev"]), cand, change))


def cmd_temps(a):
    cap, fn = load(a.capture, a.function)
    temps = needs(fn, "temps", "temps")
    res = replay_function(fn)
    it, g, r = res[-1]
    print("%s: %d expression temporaries, numbers %#x to %#x; an 8-byte one takes two numbers" % (bare(fn["name"]), len(temps), temps[0][0] | 0x8000 if temps else 0, temps[-1][0] | 0x8000 if temps else 0))
    col, span = r["final"]["color"], line_range(a.lines)
    for num, size, line, op in temps:
        i = "%x" % (num | 0x8000)
        if not in_range(line, span):
            continue
        if i in g.nodes and not g.flags[i] & 0x800:
            print("  %-6s line %-5d tree op %-4s size %-2d weight %-4d degree %-3d bucket %-2d %s" % (i, line, "%#x" % op if op is not None else "-", size, g.weight[i], len(g.adj[i]), g.nodes[i]["bucket"], rname(col.get(i))))
        elif a.all:
            print("  %-6s line %-5d tree op %-4s size %-2d not a node in the last pass" % (i, line, "%#x" % op if op is not None else "-", size))


def cmd_copies(a):
    cap, fn = load(a.capture, a.function)
    needs(fn, "copies", "copies")
    span = line_range(a.lines)
    for what, line, x, y in fn["copies"]:
        if in_range(line, span):
            print("  line %-5d %-13s %s" % (line, what, bare(x) if isinstance(x, str) else "?" if x is None and y is None else "%x <- %x" % (x or 0, y or 0)))


def cmd_symbols(a):
    cap, fn = load(a.capture, a.function)
    it, g, r = replay_function(fn)[-1]
    kinds = {1: "local", 2: "local", 3: "local", 4: "import", 0x18: "temporary"}
    for e in sorted(fn.get("symtab") or [], key=lambda e: (e.get("kind") != 4, e.get("num", 0))):
        y = next(((g.nodes.get(i) or {}).get("sym") for i in e["ids"] if (g.nodes.get(i) or {}).get("sym")), None) or {}
        print("  %-10s number %-7s bucket %-3d nodes %-20s %s" % (kinds.get(e.get("kind"), "other"), e.get("num", "-"), e["bucket"], ",".join(e["ids"]), bare(y.get("name")) if y.get("name") else ""))


def image_bytes(exe, base, n):
    data = open(exe, "rb").read()
    pe = struct.unpack_from("<I", data, 0x3c)[0]
    nsec, opt = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]
    for k in range(nsec):
        vs, va, rs, ro = struct.unpack_from("<IIII", data, pe + 24 + opt + k * 40 + 8)
        if va <= base - 0x400000 < va + rs:
            return data[ro + base - 0x400000 - va: ro + base - 0x400000 - va + n]
    raise SystemExit("retail address %#x is outside the image" % base)


def stage_diff(fn, exe, base):
    code = bytes.fromhex(fn["code"])
    fpo = bool((fn.get("frame") or {}).get("fpo", 1))
    ret = stages.decode(image_bytes(exe, base, len(code) + 96), base, image=True, fpo=fpo)
    ours = stages.decode(code, 0, fn.get("relocs") or (), fpo=fpo)
    res = replay_function(fn)
    rows, spans = stages.classify(fn, ret, ours, res[-1][1] if res else None, REGS)
    return rows, spans


def region_fixed(rows, spans, wanted):
    for n, span in enumerate(spans):
        if {r.pos for r in span["rs"]} & wanted and any(x.region == n and x.stage != "frame layout" for x in rows):
            return False
    return True


class WhatIf:
    def __init__(self, a, cap, fn, exe, base):
        self.a, self.cap, self.fn, self.exe, self.base = a, cap, fn, exe, base
        self.runs = 0

    def run(self, whatif, keep=("frame", "sched", "recy")):
        import capture
        flags = " ".join(self.cap["flags"]) if self.cap["cwd"] == os.path.dirname(self.cap["file"]) else None
        path = capture.capture(self.cap["file"], [self.a.function], self.a.out, flags=flags, quiet=True, quick=True, light=True, stages=keep, whatif=whatif, tag="whatif")
        self.runs += 1
        c, f = load(path, self.a.function)
        return f, stage_diff(f, self.exe, self.base)


def prove_orders(a, w, rows, spans):
    fn = w.fn
    lines = stages.il_lines(fn["il_entry"])
    opening = min((x for x in lines.values() if x is not None), default=None)
    for n, span in enumerate(spans):
        here = [x for x in rows if x.region == n]
        moved = [x for x in here if x.moved and x.r]
        if not moved or any(x.stage in ("code shape", "coloring", "renaming", "operand sort") for x in here):
            continue
        lo, hi = min(x.r.pos for x in moved), max(x.r.pos for x in moved)
        first = {}
        wanted = set()
        for r, o in span["pairs"]:
            line = lines.get(o.row["a"]) if o.row else None
            if line is not None and line != opening:
                first.setdefault(line, r.pos)
                if lo <= r.pos <= hi:
                    wanted.add(line)
        order = [x for x in sorted(first, key=first.get) if x in wanted]
        if len(order) < 2 or order == sorted(order):
            continue
        rset = {r.pos for r in span["rs"]}
        label = ", ".join(map(str, order))
        try:
            f, (r1, s1) = w.run({"order": [{"lines": order, "at": "sched"}]})
            if not region_fixed(r1, s1, rset):
                note = "with lines %s reordered ahead of the scheduler, this block still differs" % label
                for x in moved:
                    x.note = x.note or note
                continue
            f, (r2, s2) = w.run({"order": [{"lines": order, "at": "g5"}]})
        except SystemExit as e:
            for x in moved:
                x.note = x.note or "could not reorder lines %s: %s" % (label, e)
            continue
        if region_fixed(r2, s2, rset):
            note = "lines %s in this order give retail's block, so statement order decides it" % label
            for x in moved:
                x.note = x.note or note
            continue
        note = "the scheduler gives retail's block from lines %s, but with that order ahead of the renaming pass (0x0041e06f) the registers differ" % label
        for x in moved:
            x.stage, x.note = "renaming", note
        if a.prove:
            hit = None
            for v in f.get("recy") or []:
                if hit or v["line"] not in order:
                    continue
                for reg in (0, 1, 2):
                    f3, (r3, s3) = w.run({"order": [{"lines": order, "at": "g5"}], "last": [[v["line"], v["nth"], reg]]})
                    if region_fixed(r3, s3, rset):
                        hit = (v["line"], v["nth"], reg, not r3)
                        break
            if hit:
                print("proved: statement order %s and the renaming pass's last register forced to %s at line %d, instruction %d give retail's block%s" % (
                      label, stages.FAMILY[hit[2]], hit[0], hit[1], ", and the whole function is then exact" if hit[3] else ""))
            else:
                print("no single forced last register gives retail's block with statement order %s" % label)


def frame_hint(fn, spans):
    fr = fn.get("frame")
    if not fr:
        return []
    target = stages.frame_target(fn, spans)
    names = stages.frame_names(fr["events"])
    wanted = sorted(target, key=target.get)
    out = ["frame layout: retail's offsets (ours -> retail): " + ", ".join("%s %d -> %d" % (names[x], next(r["offset"] for r in fr["list"] if r["addr"] == x), target[x])
           for x in wanted if next(r["offset"] for r in fr["list"] if r["addr"] == x) != target[x])]
    found = stages.frame_solve(fr, target)
    if found:
        best = min(found, key=lambda c: (len(c), sum(abs(x[1]) for x in c)))
        out.append("  the model reaches them with %s (%d such changes found); capture.py --count SYM=+N forces one in the real compiler" % (
                   ", ".join("%+d count for %s" % (x[1], names[x[0]]) for x in best), len(found)))
    else:
        out.append("  no change to the counts of one or two symbols reaches them in the model")
    return out


def coloring_hint(fn, rows):
    res = replay_function(fn)
    if not res:
        return []
    it, g, r = res[-1]
    nodes = set()
    for x in rows:
        if x.stage == "coloring":
            nodes.update(re.findall(r"node (\w+)", x.note))
    out = []
    for n in sorted(nodes):
        st = [s for s in r["final"]["steps"] if s[0] == n]
        if st and st[0][3]:
            out.append("coloring: node %s tied at simplify with %s; model.py explain gives the rest" % (describe(g, n), ", ".join(describe(g, q) for q in st[0][3][:6])))
    return out


def cmd_classify(a):
    import capture
    if a.source.lower().endswith(".json"):
        path = a.source
    else:
        path = capture.capture(a.source, [a.function], a.out, quiet=True, quick=True, stages=("frame", "sched", "recy"))
    cap, fn = load(path, a.function)
    needs(fn, "il_exit", "sched")
    base = a.base or retail_base(cap, fn)
    if base is None:
        raise SystemExit("give --base <function address>: the source has no // FUNCTION: annotation for it")
    exe = a.retail or str(retail())
    rows, spans = stage_diff(fn, exe, base)
    if not rows:
        code, marked = bytes.fromhex(fn["code"]), {r[0] + k for r in fn.get("relocs") or () for k in range(4)}
        raw = image_bytes(exe, base, len(code))
        off = sum(1 for k in range(len(code)) if code[k] != raw[k] and k not in marked)
        print("%s @ %#010x: no instruction differs from retail; %s" % (bare(fn["name"]), base,
              "%d bytes differ outside the relocated fields, in a jump's target or encoding" % off if off else "byte-identical outside the relocated fields"))
        return
    w = WhatIf(a, cap, fn, exe, base)
    prove_orders(a, w, rows, spans)
    lines = stages.il_lines(fn["il_entry"])
    source = {}
    try:
        source = dict(enumerate(open(cap["file"], errors="replace").read().splitlines(), 1))
    except OSError:
        pass
    tally = Counter(x.stage for x in rows)
    print("%s @ %#010x: %d instructions differ from retail (%s); earlier stages feed later ones, so fix them first" % (bare(fn["name"]), base, len(rows),
          ", ".join("%s %d" % (st, tally[st]) for st in stages.PIPELINE if tally[st])))
    for st in stages.PIPELINE:
        for x in [y for y in rows if y.stage == st]:
            line = lines.get(x.o.row["a"]) if x.o and x.o.row else None
            print("  %-12s line %-5s retail %-36s ours %-36s%s" % (st, line or "-", x.r.full if x.r else "(none)", x.o.full if x.o else "(none)", "  [moved]" if x.moved else ""))
            if x.note:
                print("               " + x.note)
    if tally["frame layout"]:
        print("\n".join(frame_hint(fn, spans)))
    if tally["coloring"]:
        print("\n".join(coloring_hint(fn, rows)))
    for st, hint in (("operand sort", "operand sort: capture.py --sortkeys and model.py context show the keys; they are decided before allocation"),
                     ("code shape", "code shape: the instructions themselves differ; capture.py --stages copies and --keep-copy show what the early passes removed, and --force what a weight would do"),
                     ("renaming", "renaming: capture.py --stages recy and model.py recy show the candidates; --last-reg forces one"),
                     ("scheduling", "scheduling: model.py sched shows its input and output; capture.py --order and --recolor change the input")):
        if tally[st]:
            print(hint)
    if w.runs:
        print("%d what-if compiles were run to reach this" % w.runs)


def main():
    ap = argparse.ArgumentParser(description="Replay and explain c2.exe's register allocation from a capture.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    v = sub.add_parser("validate", help="replay every captured pass and compare with the compiler")
    v.add_argument("capture")
    v.add_argument("functions", nargs="*")
    rp = sub.add_parser("replay", help="what if: edit the graph and replay the coloring")
    rp.add_argument("capture")
    rp.add_argument("function")
    rp.add_argument("--iter", type=int, help="iteration to edit (default: the last)")
    rp.add_argument("--weight", action="append", help="NODE=W sets a use weight")
    rp.add_argument("--edge", action="append", help="A-B adds an interference")
    rp.add_argument("--noedge", action="append", help="A-B removes one")
    rp.add_argument("--context", type=int, help="renumber the candidates as N more declarations ahead of the function would")
    rp.add_argument("--swap", action="append", help="A,B swaps two nodes in the worklist")
    rp.add_argument("--drop-temp", action="append", help="ID: remove a coalesced-away compiler temporary; the temporaries below it move up one frame slot")
    rp.add_argument("--add-temp", action="append", help="ID: a new compiler temporary in the frame slot of this one, which moves down a slot")
    rp.add_argument("--add-web", action="append", help="VAR[@BLOCK]: one more web for a variable, placed by its last block")
    rp.add_argument("--drop-web", action="append", help="ID: remove a coalesced-away web")
    rp.add_argument("--all", action="store_true", help="list every node's register")
    rp.add_argument("--sweep", help="NODE=LO:HI replays the pass once per weight in the range")
    rp.add_argument("--shift-temps", action="append", help="FROM=K: expression temporaries numbered FROM (hex) and up take K more numbers")
    rp.add_argument("--symbol", action="append", help="NAME=K: this one symbol, an import or a local, is numbered K higher")
    ex = sub.add_parser("explain", help="say which register a value got and why")
    ex.add_argument("capture")
    ex.add_argument("function")
    ex.add_argument("query", help="variable name, node id, +offset in this compile, or a retail address")
    ex.add_argument("--iter", type=int)
    ex.add_argument("--base", type=lambda x: int(x, 16), help="retail function address (read from the FUNCTION comment by default)")
    ex.add_argument("--retail", nargs="?", const="", help="align a retail address to this compile instruction by instruction, reading this exe "
                    "(default: the one reccmp-user.yml names)")
    nd = sub.add_parser("nodes", help="list the active nodes of a pass")
    nd.add_argument("capture")
    nd.add_argument("function")
    nd.add_argument("--iter", type=int)
    cx = sub.add_parser("context", help="predict the effect of N more (or fewer) declarations ahead of the function")
    cx.add_argument("capture")
    cx.add_argument("function")
    cx.add_argument("--first", type=int, default=-8)
    cx.add_argument("--last", type=int, default=24)
    cl = sub.add_parser("classify", help="say which stage produces each instruction that differs from retail")
    cl.add_argument("source", help="the unit's .C file, captured for you, or a capture taken with --stages frame,il,recy")
    cl.add_argument("function")
    cl.add_argument("-o", "--out", default=str(OUT), help="output folder for captures (default: build/regmodel)")
    cl.add_argument("--base", type=lambda x: int(x, 16), help="retail function address (read from the FUNCTION comment by default)")
    cl.add_argument("--retail", help="the reference executable (default: the one reccmp-user.yml names)")
    cl.add_argument("--prove", action="store_true", help="also search forced last registers when a block turns on the renaming pass")
    fr = sub.add_parser("frame", help="the frame's counts, slots and offsets; a what-if with --count")
    fr.add_argument("capture")
    fr.add_argument("function")
    fr.add_argument("--count", action="append", help="SYM=+N[@K]: N more counts at the symbol's K-th reference, -1 for its last")
    fr.add_argument("--refs", help="SYM: list the references counted for this symbol")
    sc = sub.add_parser("sched", help="the scheduler's input and output")
    sc.add_argument("capture")
    sc.add_argument("function")
    sc.add_argument("--lines", help="LO[-HI]: only these source lines")
    sc.add_argument("--deps", action="store_true", help="also list the dependence test's memory verdicts (capture with --stages deps)")
    ry = sub.add_parser("recy", help="what the renaming pass saw and did")
    ry.add_argument("capture")
    ry.add_argument("function")
    ry.add_argument("--lines", help="LO[-HI]: every instruction on these lines (default: only the renames)")
    tp = sub.add_parser("temps", help="the expression temporaries in the order they were numbered")
    tp.add_argument("capture")
    tp.add_argument("function")
    tp.add_argument("--all", action="store_true", help="also those that are not nodes in the last pass")
    tp.add_argument("--lines", help="LO[-HI]: only these source lines")
    cp = sub.add_parser("copies", help="assignments the early substitution and the peephole removed")
    cp.add_argument("capture")
    cp.add_argument("function")
    cp.add_argument("--lines", help="LO[-HI]: only these source lines")
    sy = sub.add_parser("symbols", help="the symbol numbers c2 saw for a function's candidates")
    sy.add_argument("capture")
    sy.add_argument("function")
    a = ap.parse_args()
    return {"validate": cmd_validate, "replay": cmd_replay, "explain": cmd_explain, "nodes": cmd_nodes, "context": cmd_context, "classify": cmd_classify,
            "frame": cmd_frame, "sched": cmd_sched, "recy": cmd_recy, "temps": cmd_temps, "copies": cmd_copies, "symbols": cmd_symbols}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main() or 0)
