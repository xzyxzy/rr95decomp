# Render-pool allocators, quad mapping and road bands

The anniversary executable retains five render procedures absent from retail. The reconstruction adds no storage or literals. Its **17 [relocation-sizing contributions](../../../docs/PE_RELOC_RESERVATION.md)** break down as follows:

| Source | Procedures | VC4 contributions |
|---|---|---:|
| [DISPCEL.C](../../../src/DISPCEL.C) | `PushOrderedHorizontalQuadNode`, `PushRenderNodeSteps`, `MapNodeToQuad` | 5 + 5 + 0 |
| [ROADSURFACE.C](../../../src/ROADSURFACE.C) | `EmitRoadSurfaceBands` | 7 |
| [ROADEDGE.C](../../../src/ROADEDGE.C) | `StepRenderNodeCel` | 0 |

The two allocators call `FlushRenderPool`, as retail's surviving allocators do; the anniversary compiler inlined it. The bands procedure calls the same file-local lane selector as the surviving road emitter. The cel step's placement in ROADEDGE.C has weaker evidence: it sits between that file's counterparts in the anniversary image. A sixth, uncalled procedure at anniversary `0x0046d350` was left out because no retail caller ties it to 1996.

## Why the road projection is written out

`EmitRoadSurfaceBands` projects each depth band using the perspective-table **value**, rather than calling `WorldToScreenCoord`. Retail's surviving band emitters write out this calculation too. Several alternatives pass the same behavioral tests but change the VC4 family count: **14** with a call to `WorldToScreenCoord`, **17** with the value form, and **18** with a pointer or a separate local helper.

The optional [modern-compiler check](modern_shape.py) distinguishes these forms. With the anniversary index clamp, x86 cl 19.41.34123 gives the value form two table reads, each with its own clamp, and the same 23-instruction projection pattern. **It is not a byte match:** the complete procedure is 1,103 bytes versus 1,119 in the anniversary image. The original compiler options and exact statement order are unknown. The earlier experiments trying different clamp spellings were calibration, not part of this check.

## What the verifier checks

The [verifier](verify.py) compares **159,008 paired cases**, including reversed quads, pool flushes, road-band boundaries and frame-row limits. It compares buffers and the order and arguments of substituted calls, and rejects twenty incorrect variants. Depth tests stay where retail and anniversary indexing agree (`0xd2`–`0x2fff`); they do not establish equivalence outside that range. The isolated link requires all five procedures to be discarded and the public addresses and live relocations to remain unchanged.

## Run

After the [build and local reference setup](../../../docs/BUILD.md#optional-compare-functions-with-your-own-copy), run from the repository root:

```bash
.venv/Scripts/python.exe tools/filecheck/renderpool/verify.py --link-proof
```

Report: `build/renderpool-check/result.json`. Supply `--modern-cl` or set `RR95_MODERN_CL` for the optional projection check; otherwise it is skipped.
