# structcheck

Ranks `src` files by the patterns source review keeps finding, worst first. It reads real C
tokens, so comments, strings, `__asm` blocks and `#if 0` never match, and it keeps a light symbol
table (records, typedefs, globals, prototypes, locals, parameters) to know what a pointer points at.
No text search for offsets sees `pContext[5]`; this does. Python standard library only, no setup,
4 seconds on the tree. `pycparser` was not used: it needs preprocessed input, and these files lean on
`windows.h` and MSVC keywords. A clang-tidy plugin could replace this later.

    python tools/structcheck/structcheck.py                  worst 25 files
    python tools/structcheck/structcheck.py --top 0 --totals every file, counts per kind
    python tools/structcheck/structcheck.py --file MAF.C     every finding in one file
    python tools/structcheck/structcheck.py --kind fake_array/high --json out.json
    python tools/structcheck/selftest.py                     standalone fixtures

It only reports and always exits 0, so it gates nothing. A finding is a place to read, not a verdict.

## What it reports

| Kind | Sub-kinds, with the score each adds |
|---|---|
| `raw_offset` | `deref` 3 `*(T *)(p + 0x10)`; `index_cast` 3 `((T *)p)[7]`; `stride_index` 3 `p[i * 15 + 14]`; `interior` 2 `(T *)(p + 4)`; `stride_walk` 2 `p += 0x20`; `reinterpret` 1 `*(T *)&x`; `array_interior` 1; `vtable` 0 hand-written COM calls |
| `fake_array` | `high` 4: a scalar pointer or array, never indexed by a variable, with gaps in its constant indexes, elements cast to pointers or to different types, or stepped by a stride. `low` 1: dense constant indexes reaching 2 or more, which is often a real vector, so read it as a hint. Globals and fields are judged across the whole tree and reported once per file |
| `wrong_cast` | `int_to_ptr` 3; `ptr_to_int` 2; `erase` 2 record pointer to scalar pointer; `retype_param` 2 a scalar parameter cast to a record; `record_to_record` 2; `fn_ptr` and `fn_table` 2; `opaque_to_record` 1; `absolute` 1; `upcast` 0 to `struct Entity`, the shared head of bikes, riders and hazards. Arguments to functions outside the tree (Windows calls) and casts of allocator results are skipped |
| `decl_in_c` | `struct_repeated` 5 and `proto_conflict` 5: copies in several files, or prototypes that disagree; `struct` 3; `proto_shared` 1; `extern` 1; `enum` 1; `proto` 0 forward declaration of a function only this file uses |
| `magic_size` | `equals_size` 3 a literal loop bound equal to the array's declared size; `loop_bound` 2; `end_pointer` 2; `mem_size` 1 a literal `memset` or `memcpy` length |
| `untyped_angle` | `shift` 2 `(n << 4) >> 16` by hand; `literal` 2 a 16.16 constant against an angle; `decl` 1 an int named for an angle instead of `Angle` |

A comment within three lines saying a declaration is there on purpose marks it `[commented]` in the
listing. It still counts: repeating a declaration to hold a symbol count is still a repeat.

## How good it is

`selftest.py` checks 13 fixture expectations, including false positives in a string and a comment. To also run the 18 historical review examples, pass `--review-repo PATH` pointing to a separate local checkout that contains revisions `ef7e444` and `16f1d64`. The standalone project does not need that history.

False positives, hand-checked on a random sample of 100 scored findings at `b26a2b2`, 12 in all:

| Family | Sample | False | Mostly |
|---|---|---|---|
| `raw_offset` | 25 | 4 | `pNode + 1`, a header size, a named row pitch |
| `fake_array/high` | 18 | 0 | 11 of the 18 are one global, so this flatters it |
| `fake_array/low` | 7 | 5 | real impulse and corner vectors |
| `wrong_cast` | 25 | 2 | a downcast from Entity, a relocated file offset |
| `magic_size` | 12 | 0 | |
| `untyped_angle` | 13 | 1 | a one-byte wire angle |

The sample's other 3,000 findings are mostly `decl_in_c`, which are syntactic and not sampled. Misses
are not measured. It does not see through function-like macros, and it reads one `#if` branch only.
