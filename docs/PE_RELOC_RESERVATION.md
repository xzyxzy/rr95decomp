# Why `.reloc` is larger than the relocation directory

LINK 3.00 reserves space before it knows which addresses the Windows loader will need to fix up. The shipping build counts **12,369** contributions when sizing `.reloc`, but emits only **11,704** `HIGHLOW` entries. Both numbers matter for a byte match: the loader uses the directory, but the executable also records the reserved section size.

| Measurement | Retail and rebuilt `ROADRASH.EXE` |
|---|---:|
| Live `HIGHLOW` entries | 11,704 in 112 page blocks |
| Relocation directory actually used | 24,420 bytes (`0x5f64`) |
| `.reloc` virtual size reserved by LINK | 26,818 bytes (`0x68c2`) |
| `.reloc` size on disk after file alignment | 27,136 bytes (`0x6a00`) |

## How LINK sizes the section

For this non-incremental i386 link, let `N` be the number of input contributions LINK counts and `P` the number of possible 4 KiB pages between the start of code and `.reloc`:

```text
P = ceil((reloc_rva - BaseOfCode) / 4096)
reserved_bytes = 2 * N + 10 * min(N, P)
```

Here `P` is 208, **not** the 112 page blocks eventually emitted. A trace of the rebuild counted 12,369 contributions: `2 × 12,369 + 10 × 208 = 26,818` bytes. The same count for retail is *inferred* from its section size; the original link was not observed.

## Why unused code changes the file

LINK counts some references in code it later discards. It also counts references to absolute symbols, whose values do not change when the program is loaded at another address. Neither produces a live relocation. The difference of 665 is therefore not a count of missing functions or loader entries.

For example, the [DCL encoder](../tools/filecheck/encoder/README.md) added 11 contributions and 22 reserved bytes in an isolated comparison. No encoder code survived the link, and the live relocation directory did not change. The current build matches the entire retail file; that proves the output, not a unique reconstruction of the original discarded inputs.

## Verify

From the repository root after [building](BUILD.md#build-and-check), check the shipping executable without a retail copy:

```bat
python .github\scripts\decomp_ci.py hash
```

To observe the rebuild's sizing pass, [configure reccmp with your own retail executable](BUILD.md#optional-compare-functions-with-your-own-copy), then run:

```bat
.venv\Scripts\python tools\filecheck\reloc_audit.py --trace
```

The [audit](../tools/filecheck/reloc_audit.py) compares a traced link with an ordinary link of the same objects. It writes totals to `build/reloc-audit/trace-summary.json` and per-module counts to `modules.json` in the same directory.
