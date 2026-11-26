# Racer motion and position-publishing variants

The anniversary executable retains simpler versions of two functions that also exist in retail. Neither simpler version survives in the retail executable.

| Reconstructed variant | What distinguishes it from its retail neighbor |
|---|---|
| `UpdateRacerVerticalBasic`, anniversary `0x0044bab0`, [BIKEPHYSICS.C](../../../src/BIKEPHYSICS.C) | Samples the surface twice at the same position and applies the terrain shift only while in ground contact. Its ejection block is shared with `UpdateRacerVerticalMotion`. |
| `SyncRacerPositionBasic`, anniversary `0x00452420`, [RACEREPLICATION.C](../../../src/RACEREPLICATION.C) | Writes the bike or rider position and broadcasts the update, like `SyncRacerPosition`, but omits its frame-stamp write and handover logic. |

## What the verifier checks

The [verifier](verify.py) compares **53,760 paired cases**: 41,480 vertical updates and 12,280 position updates. Both sides use the same callee substitutes. Some change the racer between surface samples, distinguishing a saved position from a re-read. Others compare the publisher's partially written record when an input read faults. Those checks establish order at the observed reads, not the order of every independent store. Ten compiled variants with known errors must fail in their own procedure.

The four isolated links use neither variant, each alone, and both together. **Each adds five [sizing contributions](../../../docs/PE_RELOC_RESERVATION.md)** in its own object, ten together, with no new live code or data. With both, the shipping file matches retail.

Their use of retail globals, callees and shared code supports a 1996 origin; it does not prove one. Placement beside the corresponding retail functions is a reconstruction choice, and the modern instruction bytes are not the comparison target.

## Run

After the [build and local reference setup](../../../docs/BUILD.md#optional-compare-functions-with-your-own-copy), run from the repository root:

```bash
.venv/Scripts/python.exe tools/filecheck/racervariants/verify.py --link-proof
```

Report: `build/racervariants-check/result.json`.
