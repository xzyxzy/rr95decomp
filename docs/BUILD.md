# Build rr95decomp on Windows

Run the commands below in **Command Prompt**, from the directory containing `Makefile`. Building requires the period compilers and DirectX SDK, not a copy of the game. Python is only needed for the checks.

## Set up the toolchains

Keep the toolchains outside the checkout. These commands use `C:\Period Tools` and select the revisions used by CI:

```bat
git clone https://github.com/archaic-msvc/msvc400.git "C:\Period Tools\msvc400"
git -C "C:\Period Tools\msvc400" checkout --detach 97b4a530238f38b9320a21ca0cb98e4044df7916
git clone https://github.com/archaic-msvc/msvc200.git "C:\Period Tools\msvc200"
git -C "C:\Period Tools\msvc200" checkout --detach 6bf022c590fdea0526dc94975f3d91add444ac1a
git clone https://github.com/archaic-msvc/msvc420.git "C:\Period Tools\msvc420"
git -C "C:\Period Tools\msvc420" checkout --detach b42c244f0a83ba15ba2ffb62b0dc240d7b2dea50
```

Create `toolchain.local.bat` beside `build.bat`. In Command Prompt, quote the entire assignment, not just the path:

```bat
set "MSVC400=C:\Period Tools\msvc400"
set "MSVC200=C:\Period Tools\msvc200"
set "DXSDK=C:\Period Tools\msvc420"
```

VC++ 4.0 builds the game; VC++ 2.0 builds `HUFFMAN.C` and `IMPLODE.C`. Only the DirectDraw and DirectSound headers and import libraries come from the 4.2 SDK. The 4.0 installation must include `bin\mspdb40.dll` and `redist\msvcrt40.dll`. Do not run `vcvars32.bat`: the build sets its own paths. Environment variables with the same names override the local file.

## Build and check

```bat
.\build.bat
python .github\scripts\decomp_ci.py hash
python .github\scripts\decomp_ci.py links
```

`build\ROADRASH.EXE` is the shipping executable. `hash` reads **only your build** and the [pinned SHA-256](../reccmp-project.yml). A matching build is 541,184 bytes and hashes to `73d7f9744b5b1a9482b3909950cdf3fe34119fe13d023b031e9c6739a60f18a2`. No reference download, secret, or game installation is involved.

`build\debug\ROADRASH.EXE` and its PDB come from a second link of the same objects. `links` checks that only the changes needed for debug information distinguish the twin. A [build-time clock helper](PE_TIMESTAMPS.md) supplies the original timestamps to the linker and resource converter; it does not change your system clock. Run one build at a time. For a completely fresh build, remove the generated `build` directory and run `build.bat` again.

Run the regression tests that need no game files:

```bat
python .github\scripts\decomp_ci.py tests --needs none --jobs 1
```

## Optional: compare functions with your own copy

For an instruction diff or a retail-dependent test, use **your own** untouched `ROADRASH.EXE` from the September 1997 US re-release, stored outside this checkout. Install the pinned reccmp and its two patches in a fresh 64-bit Python 3.12 environment:

```bat
py -3.12 -m venv .venv
.venv\Scripts\python -m pip install "reccmp @ https://github.com/isledecomp/reccmp/archive/158e2ca4cd87eac4a538ba776e224af692bdeb4a.zip"
git apply --directory=.venv/Lib/site-packages reccmp-jumptables.patch
git apply --directory=.venv/Lib/site-packages reccmp-zdglobals.patch
```

The patches handle embedded jump tables and globals compiled without type records. Create a local `reccmp-user.yml` beside `reccmp-project.yml`:

```yaml
targets:
  ROADRASH:
    path: C:\Games\RoadRash\ROADRASH.EXE
```

Run reccmp **from `build`** so it finds the debug twin and its matching PDB:

```bat
cd build
set PYTHONIOENCODING=utf-8
..\.venv\Scripts\reccmp-reccmp.exe --target ROADRASH
cd ..
```

From the root, `.venv\Scripts\python .github\scripts\decomp_ci.py tests --needs retail` runs the retail-only tests. For `--needs all`, also set `RR95_GAME_DATA` to your installation containing `IMAGES`, `AUDIO\MUSIC`, and `AUDIO\EFFECTS`. The optional `verify` command additionally needs your own anniversary executable, selected by `RR95_ANNIVERSARY_EXE`.

Keep both executables, game data, and local configuration private. None is required by the [GitHub Actions workflow](../.github/workflows/decomp.yml), which rebuilds and checks the game without uploading binaries.
