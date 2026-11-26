# Geometry x-intercept helper

[`FUN_00422c70` in RENDERLIST.C](../../../src/RENDERLIST.C) takes two points and returns the first X if the X coordinates are equal. Otherwise it computes the slope by **integer division first**, then uses double precision to calculate the intercept. Moving the cast before the slope division changes the result.

`0x00422c70` is an anniversary address; the helper has no surviving retail address. The maintainers confirmed that its source was unchanged between 1996 and the anniversary build. That establishes its historical presence, not the original C spelling or file boundary.

## Arithmetic verification and limits

The [verifier](verify.py) checks the anniversary helper's 69 instruction bytes and compares its behavior with the 96-byte VC4 implementation under CRT floating-point control word `0x0009001f`:

- **295,660 defined-domain cases agree.** A version that uses floating-point slope division must disagree in exactly 219,108 of them.
- **84,967 zero-slope cases disagree, as expected.** Converting the resulting infinity or NaN to `int` is outside C's defined domain. The anniversary SSE2 conversion yields `INT_MIN`; VC4's `_ftol` returns zero in EAX for these cases. The verifier requires this difference; the reconstruction does not add a guard.

No surviving caller establishes a wider input range or another floating-point mode. `--link-proof` verifies that the discarded helper adds one [relocation-sizing contribution](../../../docs/PE_RELOC_RESERVATION.md), the VC4 reference to `__adjust_fdiv`, without changing live code or storage. The full link must reproduce the retail hash.

## Run

After the [build and local reference setup](../../../docs/BUILD.md#optional-compare-functions-with-your-own-copy), run from the repository root:

```bash
.venv/Scripts/python.exe tools/filecheck/intercept/verify.py --link-proof
```

Report: `build/intercept-check/result.json`.
