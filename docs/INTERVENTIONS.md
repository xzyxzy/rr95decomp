# Build-time interventions

Visual C++ 4.0 can choose different registers or stack slots for the same function when the declarations above it change. To reproduce the original executable without filling `src/` with redundant declarations, the build keeps those differences in [`interventions/`](../interventions).

`build.bat` uses the [overlay tool](../tools/overlay/OVERLAY.C) to insert each record into a copy under `build/overlay/src/`. The compiler sees the insertions; `#line` preserves the original filename and line numbers. Files with no records compile directly from `src/`. **Edit the source or the JSON, never the generated copy.**

## Read a record

For example, [POOL-P2-1](../interventions/POOL.json) inserts one declaration before `#include <string.h>`. Removing it changes `GetPoolArenaEnabled`, even though the compiler's name count stays the same.

| Field | Meaning |
|---|---|
| `before` | An exact, unique line in the source. Insert immediately above it. |
| `kind` | `declarations` inserts declarations; `symbol-order` changes declaration order without adding to the count; `preprocessor` inserts directives; `filler` represents stand-in prototypes. |
| `cost` / `count` | Cost is the number of declarations or directives inserted. Count is the change in the compiler's internal numbering, not the number of lines. |
| `functions` | Functions that change if this record alone is omitted. A file-scope compile failure can instead name its diagnostic and source line. |
| `reason` | Why this declaration or directive is needed at this point. Keep the measured count and list of affected functions in their own fields. |

## Change a record

Prefer a natural declaration in the right header or source file. Remove the record if that still produces the target hash; don't replace it with unrelated filler. The [kept-line registry](kept-invented.json) records the exceptions still in `src/` and the evidence for each.

After [building](BUILD.md), run these from the repository root:

```bat
python tools\overlay\report.py
python tests\test_interventions.py
python .github\scripts\decomp_ci.py hash
python tools\status.py
```

The report shows the cost by record. The test leaves out one record at a time and checks the actual changed functions or diagnostics; the hash checks the final build with **all** records applied.
