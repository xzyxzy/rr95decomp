import argparse, concurrent.futures, json, os, re, sys, time, traceback
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import capture, model, stages
from toolchain import DECOMP, OUT

ALL_STAGES = ("frame", "sched", "recy", "temps", "copies", "deps")


def units():
    text = (DECOMP / "Makefile").read_text(errors="replace")
    return sorted(set(re.findall(r"^\tcl\.exe .*?src\\(\S+)\s*$", text, re.M)))


def plain_name(name):
    m = re.match(r"\?\?0(\w+)@@", name) or re.match(r"\?(\w+)@(\w+)@@", name)
    if m:
        return "%s::%s" % (m.group(m.lastindex), m.group(1))
    return model.bare(name.split("(")[0])


def facts(f, ok, final):
    pp = (final or {}).get("postpass") or {}
    row = {"ok": ok, "active": final["active"] if final else 0, "match": final["match"] if final else 0,
           "identical": bool(f["code_identical"]["plain"] and f["code_identical"]["listed"]),
           "rules": final["rules"] if final else None, "choices": 0, "mode1": 0, "ties": 0,
           "prespill": any(e["site"] == "prespill" for e in f["spills"]),
           "postpass": any(e["site"] == "postpass" for e in f["spills"]), "recolor": bool(pp.get("recolor")),
           "slots": sum(1 for sl in (f.get("slots_pre") or {}).values() for x in sl if x[2] >= 0x20),
           "rewritten": len(model.rewrites(f))}
    for it, g, r in model.replay_function(f):
        if r["modes"][0]["spilled"]:
            row["choices"] += 1
            row["mode1"] += r["winner"] == 1
            row["ties"] += len(r["modes"]) > 1 and bool(r["modes"][1]["spilled"]) and r["modes"][0]["sum"] == r["modes"][1]["sum"]
    return row


def add(row, key, value):
    row[key] = row.get(key, 0) + value


def stage_facts(f, row, nosched, norecy):
    fr = f.get("frame")
    if fr:
        ck = stages.frame_check(fr)
        row.update(frame_fn=1, frame_list=int(ck["list"]), frame_vars=ck["vars"], frame_match=ck["match"], frame_top=int(ck["top"]), frame_slots=ck["slots"],
                   frame_ok=int(ck["list"] and ck["top"] and ck["match"] == ck["vars"]))
        hit, total = stages.listing_check(f)
        row.update(listing_hit=hit, listing_total=total)
    fpo = bool((fr or {}).get("fpo", 1))
    code, relocs = bytes.fromhex(f["code"]), f.get("relocs") or ()
    same, total = stages.il_match(f.get("il_exit") or [], code, relocs, fpo)
    row.update(il_exit_same=same, il_exit_total=total, il_exit_ok=int(same == total), il_fn=1)
    moved = sum(1 for a, b in zip(stages.emitted(f.get("il_entry") or []), stages.emitted(f.get("il_exit") or [])) if a["a"] != b["a"])
    row.update(sched_changed=int(moved > 0))
    if f["name"] in nosched:
        same, total = stages.il_match(f.get("il_entry") or [], nosched[f["name"]][0], nosched[f["name"]][2], fpo)
        row.update(il_entry_same=same, il_entry_total=total, il_entry_ok=int(same == total))
    visits = f.get("recy") or []
    renames = sum(1 for v in visits if v.get("before") != v.get("after"))
    row.update(recy_visits=len(visits), recy_renames=renames, recy_fn=int(renames > 0))
    if f["name"] in norecy:
        differs = norecy[f["name"]][0] != code
        row.update(norecy_differs=int(differs), norecy_unexplained=int(differs and not renames))
    n, bad = stages.temps_check(f.get("temps") or [])
    row.update(temps=n, temps_bad=bad, copies=len(f.get("copies") or []))


def label_rows(f, g, ref, expected, row, key):
    fpo = bool((f.get("frame") or {}).get("fpo", 1))
    ret = stages.decode(ref[0], 0, ref[2], fpo=fpo)
    ours = stages.decode(bytes.fromhex(f["code"]), 0, f.get("relocs") or (), fpo=fpo)
    rows, spans = stages.classify(f, ret, ours, g, model.REGS)
    add(row, key + "_fn", int(bool(rows)))
    add(row, key + "_rows", len(rows))
    add(row, key + "_right", sum(1 for x in rows if x.stage in expected))
    tally = row.setdefault(key + "_tally", {})
    for x in rows:
        if x.stage not in expected:
            tally[x.stage] = tally.get(x.stage, 0) + 1


def by_first_use(frame):
    seen = []
    for e in frame["events"]:
        if e[4] not in seen:
            seen.append(e[4])
    return seen


def predict_counts(f, forced, row):
    fr, fo = f.get("frame"), forced.get("frame")
    if not fr or not fr["events"] or not fo or not fo["events"]:
        return
    offs, _, _ = stages.layout(fr, stages.forced_rows(fr, [(fr["events"][0][4], 3, 0)]))
    real = {r["addr"]: r.get("offset") for r in fo["list"]}
    same = [offs.get(a) for a in by_first_use(fr)] == [real.get(a) for a in by_first_use(fo)]
    row.update(p_frame_fn=1, p_frame_ok=int(same))


def predict_temps(f, forced, row):
    its, ito = [x for x in f["iterations"] if "nodes" in x], [x for x in forced["iterations"] if "nodes" in x]
    if not its or len(its) != len(ito):
        row.update(p_temp_other=1)
        return
    spills = lambda it: len(it["spill_events"][0]["nodes"]) if it.get("spill_events") else 0
    if [spills(x) for x in its[:-1]] != [spills(x) for x in ito[:-1]]:
        row.update(p_temp_other=1)
        return
    g = model.Graph(its[-1], f.get("creation"))
    newid = g.shift_temps(0x8000, 7)
    r = model.run(g)
    flags, pp = model.final_flags(f, g, r)
    final = forced.get("final") or {}
    good = sum(1 for i in g.active() if (final.get("%x" % newid.get(i, int(i, 16))) or {}).get("flags", 0) & 0x3f == flags[i] & 0x3f)
    row.update(p_temp_fn=1, p_temp_ok=int(good == len(g.active())))


def selftest(name, out, cap, rows, nosched, norecy):
    cfile = str(DECOMP / "src" / name)
    forced, caps = {}, {}
    for tag, whatif in (("temps", {"temps": [0, 7]}), ("counts", {"count": [["*", 3, 1]]})):
        path = capture.capture(cfile, [], out, quiet=True, quick=True, light=True, whatif=whatif, tag=tag)
        caps[tag] = json.load(open(path))["functions"]
        forced[tag] = capture.coff_functions(path.replace(".regcap.json", ".traced.obj"))
    for fn, f in cap["functions"].items():
        row = rows[model.bare(fn)]
        res = model.replay_function(f)
        g = res[-1][1] if res else None
        if fn in caps["counts"]:
            predict_counts(f, caps["counts"][fn], row)
        if fn in caps["temps"]:
            predict_temps(f, caps["temps"][fn], row)
        for ref, key, expected in ((nosched, "t_sched", ("scheduling",)), (norecy, "t_recy", ("renaming", "scheduling")), (forced["temps"], "t_color", ("coloring", "renaming", "frame layout", "scheduling")), (forced["counts"], "t_frame", ("frame layout",))):
            if fn in ref:
                label_rows(f, g, ref[fn], expected, row, key)


def flag_compile(name, out, flag):
    cwd, args, src = capture.compile_args(str(DECOMP / "src" / name))
    stem = os.path.splitext(name)[0] + flag
    obj = capture.plain_compile(cwd, args + ["-d2" + flag.lstrip(".")], src, out, stem, False)
    return capture.coff_functions(obj)


def run(name, out, keep, with_stages=False, test=False):
    t = time.time()
    try:
        path = capture.capture(str(DECOMP / "src" / name), [], out, quiet=True, stages=ALL_STAGES if with_stages else ())
        cap = json.load(open(path))
        rows = {}
        nosched = flag_compile(name, out, ".nosched") if with_stages else {}
        norecy = flag_compile(name, out, ".norecy") if with_stages else {}
        for fn, f in cap["functions"].items():
            ok, rep, final = model.validate(f)
            rows[model.bare(fn)] = facts(f, ok, final)
            if with_stages:
                stage_facts(f, rows[model.bare(fn)], nosched, norecy)
        if test:
            selftest(name, out, cap, rows, nosched, norecy)
    except SystemExit as e:
        return name, None, str(e), time.time() - t
    except Exception:
        return name, None, traceback.format_exc(), time.time() - t
    if not keep and all(r["ok"] and r["identical"] and r.get("frame_ok", 1) for r in rows.values()):
        stem = os.path.splitext(name)[0].lower() + "."
        for p in os.listdir(out):
            if p.lower().startswith(stem):
                try:
                    os.remove(os.path.join(out, p))
                except OSError:
                    pass
    return name, rows, None, time.time() - t


def summary(results, report):
    rows = {(u, fn): r for u, (rs, err) in results.items() if rs for fn, r in rs.items()}
    errors = sorted(u for u, (rs, err) in results.items() if err)
    n, total = len(rows), lambda k: sum(r[k] for r in rows.values())
    print("units: %d compiled, %d with functions, %d failed%s" % (len(results), len({u for u, fn in rows}), len(errors),
          (" (" + ", ".join(errors) + ")") if errors else ""))
    print("functions reproduced (every coloring pass, the post-pass and the final registers): %d of %d" % (total("ok"), n))
    print("final registers: %d of %d active nodes" % (total("match"), total("active")))
    print("traced code identical to the plain and listed compiles: %d of %d" % (total("identical"), n))
    ru = [r["rules"] for r in rows.values() if r["rules"]]
    print("bucket rule: %d of %d candidates; variables with several webs %d, listed by descending last block %d, by descending first block %d" % (
          sum(x["buckets"] for x in ru), sum(x["keyed"] for x in ru), sum(x["multi"] for x in ru), sum(x["by_end"] for x in ru), sum(x["by_start"] for x in ru)))
    print("spill choices: %d functions; mode 1 won %d passes, %d ties kept mode 0" % (sum(1 for r in rows.values() if r["choices"]), total("mode1"), total("ties")))
    print("negative weights spilled first: %d functions; callee-saved register given up in the post-pass: %d; EBP moved to EBX: %d" % (
          total("prespill"), total("postpass"), total("recolor")))
    print("operand slots naming a node: %d, rewritten after coloring by the -G5 pass: %d (%.1f%%)" % (
          total("slots"), total("rewritten"), 100.0 * total("rewritten") / max(total("slots"), 1)))
    if any("il_fn" in r for r in rows.values()):
        get = lambda k: sum(r.get(k, 0) for r in rows.values())
        print("frame layout: count list and sort reproduced in %d of %d functions, offsets predicted for %d of %d symbols in %d slots, frame size right in %d" % (
              get("frame_ok"), get("frame_fn"), get("frame_match"), get("frame_vars"), get("frame_slots"), get("frame_top")))
        print("frame layout against the listing: %d of %d named symbols sit where the model puts them" % (get("listing_hit"), get("listing_total")))
        print("scheduler: its output decodes to the final code in %d of %d functions (%d of %d instructions); its input decodes to the -d2nosched compile in %d of %d (%d of %d); it changed %d functions" % (
              get("il_exit_ok"), get("il_fn"), get("il_exit_same"), get("il_exit_total"), get("il_entry_ok"), get("il_fn"), get("il_entry_same"), get("il_entry_total"), get("sched_changed")))
        print("renaming: %d instructions visited, %d renamed in %d functions; -d2norecy changes %d functions, %d of them with no rename recorded" % (
              get("recy_visits"), get("recy_renames"), get("recy_fn"), get("norecy_differs"), get("norecy_unexplained")))
        print("expression temporaries: %d numbered, %d breaks in the rule that each takes one number and an 8-byte one two; early substitutions and removed copies traced: %d" % (get("temps"), get("temps_bad"), get("copies")))
    if any("p_frame_fn" in r or "p_temp_fn" in r for r in rows.values()):
        get = lambda k: sum(r.get(k, 0) for r in rows.values())
        print("what-ifs against real forced compiles: frame --count predicted the offsets in %d of %d functions; replay --shift-temps predicted the registers in %d of %d, and %d more changed an earlier pass, which a replay cannot follow" % (
              get("p_frame_ok"), get("p_frame_fn"), get("p_temp_ok"), get("p_temp_fn"), get("p_temp_other")))
    for key, what in (("t_sched", "-d2nosched against a normal compile"), ("t_recy", "-d2norecy against a normal compile"), ("t_color", "7 more expression temporaries"), ("t_frame", "3 more counts on each function's first frame symbol")):
        if any(key + "_rows" in r for r in rows.values()):
            get = lambda k: sum(r.get(key + k, 0) for r in rows.values())
            other = {}
            for r in rows.values():
                for st, count in r.get(key + "_tally", {}).items():
                    other[st] = other.get(st, 0) + count
            print("classifier on a known cause, %s: %d functions differ, %d of %d instructions named as expected%s" % (what, get("_fn"), get("_right"), get("_rows"), "; others: " + ", ".join("%s %d" % kv for kv in sorted(other.items())) if other else ""))
    if report:
        score = {plain_name(e["name"]): e["matching"] for e in json.load(open(report))["data"]}
        named = {(u, plain_name(fn)): r for (u, fn), r in rows.items()}
        exact = [r for (u, fn), r in named.items() if score.get(fn) == 1.0]
        other = sorted((fn, score[fn], r["ok"]) for (u, fn), r in named.items() if fn in score and score[fn] < 1.0)
        print("reccmp exact: %d, reproduced %d; not exact: %d, reproduced %d%s; not in the report: %d" % (
              len(exact), sum(r["ok"] for r in exact), len(other), sum(x[2] for x in other),
              (" (" + ", ".join("%s %.2f%%" % (fn, 100 * s) for fn, s, ok in other) + ")") if other else "",
              sum(1 for u, fn in named if fn not in score)))
    return not errors and total("ok") == n and total("identical") == n and all(r.get("frame_ok", 1) for r in rows.values())


def main():
    ap = argparse.ArgumentParser(description="Capture every unit the Makefile builds with cl 10 and check the model on every function.")
    ap.add_argument("units", nargs="*", help="unit file names such as LEVELRENDER.C (default: every cl 10 unit in the Makefile)")
    ap.add_argument("-j", "--jobs", type=int, default=1, help="units to compile at once")
    ap.add_argument("-o", "--out", default=str(OUT / "tree"), help="output folder (default: build/regmodel/tree)")
    ap.add_argument("--keep", action="store_true", help="keep every unit's capture and objects, not only those of units that differ")
    ap.add_argument("--report", help="a reccmp --json report of the same tree, to split the counts by reccmp's verdict")
    ap.add_argument("--stages", action="store_true", help="also check the frame layout, scheduler, renaming and temporary traces on every function")
    ap.add_argument("--selftest", action="store_true", help="also classify compiles whose cause is known (no scheduler, no renaming, forced counts and temporaries); implies --stages")
    a = ap.parse_args()
    a.stages = a.stages or a.selftest
    capture.check_c2()
    os.makedirs(a.out, exist_ok=True)
    capture.ensure_stub(a.out)
    names = a.units or units()
    results, start = {}, time.time()
    with concurrent.futures.ProcessPoolExecutor(max(1, a.jobs)) as pool:
        for fut in concurrent.futures.as_completed([pool.submit(run, x, a.out, a.keep, a.stages, a.selftest) for x in names]):
            name, rows, err, secs = fut.result()
            results[name] = (rows, err)
            bad = sorted(fn for fn, r in (rows or {}).items() if not (r["ok"] and r["identical"]))
            print("%-20s %s %.1fs%s" % (name, "ERROR " + err.strip().splitlines()[-1] if err else "%3d functions" % len(rows), secs,
                  ("  differs: " + ", ".join(bad)) if bad else ""), flush=True)
    print("%d units in %.0fs" % (len(results), time.time() - start))
    return 0 if summary(results, a.report) else 1


if __name__ == "__main__":
    sys.exit(main())
