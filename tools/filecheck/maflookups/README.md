# MAF, tile and animation lookups

The anniversary executable retains five lookups that retail does not. Their neighbors and the data they read connect them to three source files:

| Source | Procedures | VC4 sizing contributions |
|---|---|---:|
| [MAF.C](../../../src/MAF.C) | `GetMafGroupLeafItem` walks a five-level bank index; `GetMafBankSize` reads the bank size. | 3 + 1 |
| [OBJQUERY.C](../../../src/OBJQUERY.C) | `GetTileEventSpan` walks forward and back along tile links to locate an event. | 0 |
| [ANIMLOOK.C](../../../src/ANIMLOOK.C) | `BindTdprFrame` binds a `TDPR` frame; `GetAnimHeadRecord` indexes a 32-byte CANS record. | 2 + 0 |

## What the evidence distinguishes

The anniversary compiler inlined the lock operations in all four depths of MAF lookup. Retail still has the two-, three- and four-level lookups: VC4 calls `TryAcquireMafLock` and `ReleaseMafLock` in all three. The five-level reconstruction calls the same helpers, which are defined in **MAF.C** and run unchanged in the probe. Writing the lock operations inline also passes the behavioral cases, but raises the family total from **6** to **7 or 13**, depending on how the lock is addressed.

`BindTdprFrame` is supported by its observed field offsets, not a proven input type; overlapping records and sizes above 1023 are not tested. The 1996 origin of `GetAnimHeadRecord` has weaker evidence than the others: its location and chunk offsets fit, but no surviving retail function indexes these 32-byte records. Their contents remain unknown.

The [verifier](verify.py) compares **2,649,844 paired cases**, including signed indexes, lock release, the 127-step event-walk limit and frame binding. Ten incorrect variants must disagree. The isolated link adds six [sizing contributions](../../../docs/PE_RELOC_RESERVATION.md), with no new storage or live fixups. The claim is about behavior and references, not matching anniversary instruction bytes.

## Run

After the [build and local reference setup](../../../docs/BUILD.md#optional-compare-functions-with-your-own-copy), run from the repository root:

```bash
.venv/Scripts/python.exe tools/filecheck/maflookups/verify.py --link-proof
```

Report: `build/maflookups-check/result.json`.
