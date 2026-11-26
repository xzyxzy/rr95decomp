# Archive writers and compressor callbacks

[DECOMPRESS.C](../../../src/DECOMPRESS.C) reconstructs five procedures present in the anniversary executable but absent from the retail executable: two block writers, `CompressBuffer`, and its read and write callbacks. The VC4 reconstruction is checked for **behavior**, not for matching the newer compiler's instructions.

## What the verifier checks

Both writers produce the 16-byte header the retail decoder reads: unpacked size, packed size, CRC and packed flag. The packed writer stores the CRC of the unpacked input; the stored writer writes the size twice, then two zeros. Neither writer reads its first argument, so its original meaning is unknown.

The [verifier](verify.py) compares **4,434 paired cases** with the anniversary procedures, using the real encoders on both sides and substitutes for file I/O and allocation. It checks written bytes, callback state and the order of calls, including two easily missed behaviors:

- If workspace allocation fails, the packed count is zero but the writer still emits a header. Its CRC word is uninitialized, not zero by design.
- The writers ignore `fwrite`'s return value and report the change in `ftell`. A short write therefore matters even when the requested count was correct.

The full and decoder-only links have the same live sections and loader fixups. The compressor adds **six** [relocation-sizing contributions](../../../docs/PE_RELOC_RESERVATION.md): four in `DECOMPRESS.obj` and two in the CRT's `ftell.obj`. LINK discards the five procedures, their private literals and that CRT member.

## Run

After the [build and local reference setup](../../../docs/BUILD.md#optional-compare-functions-with-your-own-copy), run from the repository root:

```bash
.venv/Scripts/python.exe tools/filecheck/compressor/verify.py --link-proof
```

Report: `build/compressor-check/result.json`.
