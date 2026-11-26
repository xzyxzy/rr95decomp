# DCL encoder: an exact VC2 match

[IMPLODE.C](../../../src/IMPLODE.C) is the shipping build's Visual C++ 2.0 encoder and CRC data. Retail discards the encoder procedures, so the code reference is the anniversary executable. Unlike a behavioral comparison, this check requires the instructions and their address operands to match.

## What matches

- **All eight procedures** match the anniversary code after resolving the object's 33 relocation fields to their actual targets: 11 absolute data references and 22 relative calls. The [verifier](verify.py) does not mask those operands.
- **1,137 bytes** of encoder tables and the banner match the anniversary image. The complete **2,361-byte** data block at retail `0x00476d10` matches retail, including alignment.
- Two ordinary VC2 compiles must agree outside debug information. Seven negative controls check that changes to instructions, relocation targets or table bytes are detected.

Ladislav Zezula's 2003 implementation, with a `WriteCmpData` correction credited to ShadowFlare, independently corroborates the seven coding tables (944 bytes). It was a reference only, not copied source or a dependency. The binary determines details such as the `0x8dd8` workspace and the forward copy of overlapping data; byte identity does not recover the original C text.

## What the link proves

The original comparison with a **data-only** object measured **11 extra sizing contributions** (22 reserved bytes), with no new live relocation. Today's `--link-proof` compares the normal encoder object with a freshly compiled encoder object. Both already contain the encoder, so their links must be identical; this does **not** remeasure the historical +11. See [why discarded code affects the file](../../../docs/PE_RELOC_RESERVATION.md#why-unused-code-changes-the-file).

## Run

After the [build and local reference setup](../../../docs/BUILD.md#optional-compare-functions-with-your-own-copy), run from the repository root:

```bash
.venv/Scripts/python.exe tools/filecheck/encoder/verify.py --link-proof
```

Report: `build/encoder-check/result.json`. Use `--object build/IMPLODE.obj` to inspect an existing object instead of compiling it twice; that mode does not establish which compiler produced it.
