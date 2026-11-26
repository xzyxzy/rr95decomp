#!/usr/bin/env python3
"""Check structcheck against small fixtures and against the examples the source reviews named."""
import argparse
import io
import os
import subprocess
import sys
import tarfile
import tempfile

import structcheck

REVIEW_EXAMPLES = [
    ("ef7e444", "AISTATES.C", 10, "wrong_cast/fn_table"),
    ("ef7e444", "ARCHSLOT.C", 12, "wrong_cast/int_to_ptr"),
    ("ef7e444", "ARCHSLOT.C", 12, "fake_array"),
    ("ef7e444", "BIKELEAN.C", 7, "untyped_angle/decl"),
    ("ef7e444", "BIKELEAN.C", 17, "untyped_angle/literal"),
    ("ef7e444", "CAMTARGET.C", 73, "wrong_cast/erase"),
    ("ef7e444", "TILESHUT.C", 3, "decl_in_c/struct"),
    ("ef7e444", "VOTETRACK.C", 4, "decl_in_c/extern"),
    ("ef7e444", "VOTETRACK.C", 6, "decl_in_c/proto"),
    ("ef7e444", "VOTETRACK.C", 7, "decl_in_c/proto"),
    ("ef7e444", "VOTETRACK.C", 8, "decl_in_c/proto"),
    ("ef7e444", "VOTETRACK.C", 9, "decl_in_c/proto"),
    ("ef7e444", "VOTETRACK.C", 10, "decl_in_c/proto"),
    ("ef7e444", "VOTETRACK.C", 47, "magic_size"),
    ("ef7e444", "VOTETRACK.C", 57, "fake_array"),
    ("16f1d64", "COMBATHIT.C", 12, "raw_offset/deref"),
    ("16f1d64", "DECWRITE.C", 13, "fake_array/high"),
    ("16f1d64", "DECWRITE.C", 17, "wrong_cast/int_to_ptr"),
]

FIXTURE = r"""
typedef unsigned char BYTE;
typedef unsigned long DWORD;
typedef int Angle;
struct Rec { int nA; int nB; };
const char *g_pszText = "*(int *)(p + 0x10)";
/* *(int *)(p + 0x10) */
int Raw(BYTE *p) { return *(int *)(p + 0x10); }
int Fake(DWORD *pCtx) { return pCtx[0] + pCtx[5] + pCtx[6]; }
int Alike(int *pList, int n) { int i, t = 0; for (i = 0; i < n; ++i) t += pList[i]; return t + pList[3]; }
int Pair(int *pXY) { return pXY[0] + pXY[1]; }
int Typed(struct Rec *pRec) { return pRec->nA + pRec[2].nB; }
void *ToPtr(DWORD dw) { return (void *)dw; }
DWORD ToInt(struct Rec *pRec) { return (DWORD)pRec; }
void Spin(int nAngle, Angle nGood) { if (nAngle > 0x200000) nAngle = 0; }
int Sum(void) { int aVals[4]; int i, t = 0; for (i = 0; i < 4; ++i) t += aVals[i]; return t; }
int __fastcall Proto(int);
"""

FIXTURE_EXPECT = {
    ("raw_offset/deref", 8): True,
    ("fake_array/high", 9): True,
    ("fake_array/high", 10): False,
    ("fake_array/low", 11): False,
    ("fake_array/high", 12): False,
    ("wrong_cast/int_to_ptr", 13): True,
    ("wrong_cast/ptr_to_int", 14): True,
    ("untyped_angle/decl", 15): True,
    ("untyped_angle/literal", 15): True,
    ("magic_size/equals_size", 16): True,
    ("decl_in_c/proto", 17): True,
    ("raw_offset/deref", 6): False,
    ("raw_offset/deref", 7): False,
}


def hit(findings, name, line, kind):
    for f in findings:
        if f["file"].lower() != name.lower() or f["line"] != line:
            continue
        family = f["kind"].split("/")[0]
        if f["kind"] == kind or family == kind or (kind.startswith("decl_in_c") and family == "decl_in_c"):
            return f
    return None


def run_fixture():
    bad = 0
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "FIX.C"), "w") as f:
            f.write(FIXTURE)
        fs = structcheck.analyze(structcheck.load(d)).findings
    for (kind, line), want in FIXTURE_EXPECT.items():
        got = any(x["kind"] == kind and x["line"] == line for x in fs)
        if got != want:
            print("FIXTURE FAIL line %d %s: wanted %s" % (line, kind, want))
            bad += 1
    print("fixture: %d of %d" % (len(FIXTURE_EXPECT) - bad, len(FIXTURE_EXPECT)))
    return bad


def extract(rev, dest, top):
    data = subprocess.run(["git", "archive", rev, "decomp/src"], capture_output=True, check=True, cwd=top).stdout
    with tarfile.open(fileobj=io.BytesIO(data)) as tf:
        for m in tf.getmembers():
            if m.isfile() and m.name.count("/") == 2:
                with open(os.path.join(dest, os.path.basename(m.name)), "wb") as f:
                    f.write(tf.extractfile(m).read())


def run_reviews(top):
    bad = 0
    for rev in sorted({e[0] for e in REVIEW_EXAMPLES}):
        with tempfile.TemporaryDirectory() as d:
            try:
                extract(rev, d, top)
            except subprocess.CalledProcessError:
                print("revision %s could not be read" % rev)
                bad += 1
                continue
            fs = structcheck.analyze(structcheck.load(d)).findings
        for r, name, line, kind in REVIEW_EXAMPLES:
            if r != rev:
                continue
            f = hit(fs, name, line, kind)
            print("%s %s %s:%d %s%s" % ("ok  " if f else "MISS", rev, name, line, kind, "  " + f["text"][:70] if f else ""))
            bad += f is None
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    group = ap.add_mutually_exclusive_group()
    group.add_argument("--fixture-only", action="store_true", help="run just the standalone fixtures (default)")
    group.add_argument("--review-repo", metavar="PATH", help="also check historical review cases in a local checkout containing those revisions")
    a = ap.parse_args()
    bad = run_fixture()
    if a.review_repo:
        bad += run_reviews(a.review_repo)
    print("SELFTEST OK" if not bad else "SELFTEST FAILED: %d" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
