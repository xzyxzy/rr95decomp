# Identifying the reverse traversal strip

[`IsReverseStrip` in TILESTATE.C](../../../src/TILESTATE.C) compares a pointer with `g_TileStripReverseTraversal`. It does not dereference the pointer. Retail contains `IsForwardStrip` and both strip records, but no reverse test. The reverse test at `0x00474960` belongs to the anniversary executable.

## What is known

- **Strip identity is checked.** Tile initialization creates the forward strip with flag 1 and the reverse with flag 0. The camera's subsequent loads agree in both images. This identifies anniversary `0x005f3240` with retail `0x0049ea20`. One retail reference to that address is the **end of the preceding segment table**, not evidence of a reverse-strip test.
- **The code shape matches.** VC4 emits the same ten-byte pointer test as the forward sibling, with one absolute reference to the other strip. Its six non-address bytes also match the anniversary reverse test. Removing it leaves the other functions unchanged; placing it before `CopyForkGrades` can change that function's code, so it stays at the end of the file.
- **Its 1996 origin is circumstantial.** The anniversary test has the sibling's shape and calling convention, but no surviving retail caller, string or instruction dates it. Adjacency in the anniversary executable does not establish its original source file.

The [verifier](verify.py) compares **79,976 paired cases** across the forward and reverse tests, checking the low-byte result and that neither strip changes. Seven deliberately incorrect reverse tests must disagree while the forward pair still agrees. The isolated link adds one [sizing contribution](../../../docs/PE_RELOC_RESERVATION.md) in `TILESTATE.obj`; no function or new storage survives.

## Run

After the [build and local reference setup](../../../docs/BUILD.md#optional-compare-functions-with-your-own-copy), run from the repository root:

```bash
.venv/Scripts/python.exe tools/filecheck/striptest/verify.py --link-proof
```

Report: `build/striptest-check/result.json`.
