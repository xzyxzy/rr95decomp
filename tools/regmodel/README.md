# regmodel

Use regmodel when a small source change makes Visual C++ 4.0 pick a different register, stack slot, or instruction order. It observes the compiler's `c2.exe` back end while compiling **one source file**. It is a diagnostic tool, not part of the game build.

## Capture and replay

[Set up the toolchains and build](../../docs/BUILD.md) first. From the repository root in Windows Command Prompt:

```bat
python tools\regmodel\capture.py src\SAVELOAD.C CalculateChecksum
python tools\regmodel\model.py validate build\regmodel\SAVELOAD.regcap.json
python tools\regmodel\model.py nodes build\regmodel\SAVELOAD.regcap.json CalculateChecksum
```

`capture.py` builds its debugger in `build/regmodel/`, uses the unit's Makefile flags and applies its normal [interventions](../../docs/INTERVENTIONS.md). `validate` replays the captured allocation decisions and checks them against the compiler. `nodes` shows which values competed for registers. Neither a capture nor the debugger belongs in `src/`.

## Find a difference

For comparison to retail, [install the patched reccmp environment and configure your own executable](../../docs/BUILD.md#optional-compare-functions-with-your-own-copy). Then run:

```bat
.venv\Scripts\python tools\regmodel\model.py classify src\SAVELOAD.C CalculateChecksum
```

`classify` locates differences in code shape, register allocation, stack layout or scheduling. An exact function has no differences to classify. Use `model.py explain` to inspect one decision, `model.py replay` to try alternatives offline, or `capture.py --stages frame,sched,recy` for a more detailed trace. `capture.py --help` and `model.py --help` list the options.

A normal capture observes the compiler. Forcing options change its **live process** for an experiment; their output is not evidence of a matching production build. Confirm any proposed source change with ordinary `build.bat` and the shipping hash.
