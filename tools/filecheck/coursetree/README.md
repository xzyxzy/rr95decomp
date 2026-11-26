# Course-tree builders and their two terminator nodes

[COURSETREE.C](../../../src/COURSETREE.C) reconstructs ten procedures found among the anniversary game's course-tree functions: `InsertCourseSplit`, `InsertCourseMerge`, and eight helpers for creating nodes, copying segments, setting curves and reading path chunks. Retail keeps none of those procedures. It does keep 16 bytes that explain how the builders marked the ends of their branches.

| Retail address | Two words | What the anniversary builder does with its counterpart |
|---|---|---|
| `0x00475360` | `{3, 0}` | The merge builder links its new branch to the start node. |
| `0x00475368` | `{4, 0}` | The split builder links its new branch to the end node. |

Retail does not reference either address. Its bytes alone cannot distinguish two nodes from one two-element array. The node interpretation comes from the anniversary builders' references and the retail walkers' type and flag reads. Three uncalled helpers (`NewCourseSegment`, `GetPathTileCount`, `IsPathChunk`) are associated with this file by position and record layout only.

## What the verifier checks

The [verifier](verify.py) compares **49,056 paired cases** against the anniversary code: return values, allocation order, course links and allocated bytes, including partial trees after a failed allocation. Sixteen deliberately incorrect variants must disagree. This tests behavior, not instruction identity.

The two builders each add seven [relocation-sizing contributions](../../../docs/PE_RELOC_RESERVATION.md); the other eight procedures add none. `CloneCourseSegment` copies four stream slots (0, 4, 5 and 6). VC4 implements those cases without a jump table. Naming additional cases that do nothing gives the same tested behavior but can raise the family total from **14** to **20, 21 or 22**. The reconstruction names only the four cases visible in the anniversary code; the original switch is unknown.

`--link-proof` checks the **+14** difference, that both nodes retain their retail addresses and bytes, and that the ten procedures are absent from the shipping link.

## Run

After the [build and local reference setup](../../../docs/BUILD.md#optional-compare-functions-with-your-own-copy), run from the repository root:

```bash
.venv/Scripts/python.exe tools/filecheck/coursetree/verify.py --link-proof
```

Report: `build/coursetree-check/result.json`.
