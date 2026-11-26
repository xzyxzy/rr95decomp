# DirectDraw error names and the retained buffer

[GetDirectDrawErrorName](../../../src/DDERRNAME.C) reconstructs the routine at anniversary address `0x00422d20`. It returns a literal for `DD_OK` and 90 period DirectDraw errors. Otherwise it formats `Unknown error %d` using the **low 16 bits** of the code. Retail retains neither the routine nor its 92 literals.

## Evidence and limits

- **Behavior:** The [verifier](verify.py) compares **855,376 paired cases**, checking both the returned string and what the routine passes to the formatter. Three deliberately incorrect versions must disagree, including one that formats the whole code.
- **The switch:** VC4 emits 131 absolute references: 92 to literals, two to the buffer and 37 for jump tables. A chain of `if` tests leaves no code in retail either, but counts only 94. With `--modern-cl` (measured with x86 cl 19.41.34123), the switch produces the anniversary routine's 1,655 bytes outside the relocation fields and call displacement, with all 186 relocation targets checked. That optional comparison is not a VC4 instruction-byte match.
- **The buffer:** The anniversary routine writes to one static buffer. The reconstruction places a 32-byte array in an unreferenced retail gap at `0x00481ff8`. In test links, **29, 30, 31 and 32 bytes produced the same shipping executable; 28 and 33 did not.** The gap and neighboring globals support the placement, but retail proves neither the original size nor the owner.

`--link-proof` compares a placeholder for the storage with the reconstructed routine: **131 extra [sizing contributions](../../../docs/PE_RELOC_RESERVATION.md)**, no new live fixups. The routine and literals disappear; the buffer's storage remains.

## Run

After the [build and local reference setup](../../../docs/BUILD.md#optional-compare-functions-with-your-own-copy), run from the repository root:

```bash
.venv/Scripts/python.exe tools/filecheck/errornames/verify.py --link-proof
```

Report: `build/errornames-check/result.json`. The modern-compiler comparison is skipped unless `--modern-cl` or `RR95_MODERN_CL` supplies the compiler.
