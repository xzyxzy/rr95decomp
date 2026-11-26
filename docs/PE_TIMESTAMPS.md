# The two timestamps in `ROADRASH.EXE`

The shipping executable contains 26 timestamp fields but only two distinct times. LINK writes the file header; CVTRES writes the resource directories when it converts RC's `.res` file.

| Written by | Field | Count | Value | UTC (1996-08-23) |
|---|---|---:|---|---|
| LINK 3.00 | PE file header | 1 | `0x321dcbe7` | 15:19:03 |
| CVTRES 4.00 | Resource directories | 25 | `0x321dcbe4` | 15:19:00 |

Changing the `.res` file's modification time has no effect. Both period tools accept `/Brepro`, but it writes `0xffffffff`, not the retail time. Neither tool honors `SOURCE_DATE_EPOCH`.

## How the build reproduces them

[build.bat](../build.bat) runs NMAKE under a [clock helper](../tools/clock/CLOCK.C). It supplies the corresponding time only to the recognized LINK and CVTRES child processes. The tools write their own headers; the helper neither changes the system clock nor patches the tool files or the finished executable. It is not linked into the game.

## Verify

The build checks the timestamps of both the shipping executable and its debug twin. To repeat the read-only check on the shipping file, run this from the repository root:

```bat
build\clock\clock.exe --check build\ROADRASH.EXE
```

No retail copy is needed. A successful timestamp check verifies those fields only; use the [whole-file hash check](BUILD.md#build-and-check) to verify the entire executable.

With [your own retail executable configured](BUILD.md#optional-compare-functions-with-your-own-copy), [the timestamp probe](../tools/filecheck/timestamps.py) can also reproduce the RC, CVTRES and LINK experiments. It writes its results under `build/timestamps-*/results.json`.
