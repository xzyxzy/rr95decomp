@echo off
rem Build the byte-match decompilation with the period-correct MSVC 4.0
rem toolchain (cl 10.00.5270 / link 3.00.5270 -- the linker version recorded in
rem ROADRASH.EXE's PE header).
rem
rem Toolchain locations, in precedence order:
rem   1. the MSVC400, MSVC200 and DXSDK environment variables
rem   2. toolchain.local.bat in this directory (gitignored), for example:
rem        set "MSVC400=C:\path\to\msvc400"
rem        set "MSVC200=C:\path\to\msvc200"
rem        set "DXSDK=C:\path\to\period-directx-sdk"
rem
rem DXSDK supplies the period DirectDraw/DirectSound interfaces and import libraries.
rem Its include/lib paths follow MSVC400 so SDK Windows headers never replace ours.
rem
rem MSVC200 is Visual C++ 2.0 (cl 9.00). It builds HUFFMAN.C and IMPLODE.C,
rem the PKWARE decoder and reconstructed encoder. See tools\filecheck\encoder.
rem
rem Do NOT call the toolchain's own bin\vcvars32.bat. It prepends D:\MSDEV and
rem bin\WINNT to PATH/INCLUDE/LIB, neither of which exists in the git
rem distribution, and it is named vcvars32.bat despite the README saying
rem vsvars32.bat.

setlocal

cd /d "%~dp0"

set "ENV_MSVC400=%MSVC400%"
set "ENV_MSVC200=%MSVC200%"
set "ENV_DXSDK=%DXSDK%"
if exist "%~dp0toolchain.local.bat" call "%~dp0toolchain.local.bat"
if defined ENV_MSVC400 set "MSVC400=%ENV_MSVC400%"
if defined ENV_MSVC200 set "MSVC200=%ENV_MSVC200%"
if defined ENV_DXSDK set "DXSDK=%ENV_DXSDK%"
if not "%MSVC400%"=="" goto have_toolchain

echo(
echo ERROR: MSVC 4.0 toolchain not found.
echo(
echo   Clone it:   git clone --depth 1 https://github.com/archaic-msvc/msvc400.git
echo   Then write  toolchain.local.bat  containing:
echo(
echo       set "MSVC400=C:\path\to\msvc400"
echo(
exit /b 1

:have_toolchain

if not exist "%MSVC400%\bin\cl.exe" (
    echo ERROR: no cl.exe under "%MSVC400%\bin" -- is MSVC400 pointing at the repo root?
    exit /b 1
)

if not "%MSVC200%"=="" goto have_msvc200

echo(
echo ERROR: Visual C++ 2.0 toolchain not found. HUFFMAN.C and IMPLODE.C require it.
echo(
echo   Clone it:   git clone --depth 1 https://github.com/archaic-msvc/msvc200.git
echo   Then add to  toolchain.local.bat :
echo(
echo       set "MSVC200=C:\path\to\msvc200"
echo(
exit /b 1

:have_msvc200

if not exist "%MSVC200%\bin\cl.exe" (
    echo ERROR: no cl.exe under "%MSVC200%\bin". Is MSVC200 pointing at the repo root?
    exit /b 1
)

if not "%DXSDK%"=="" goto have_dxsdk

echo(
echo ERROR: Period DirectDraw/DirectSound SDK not found.
echo(
echo   Set DXSDK to an SDK root containing the DDRAW and DSOUND headers and libraries.
echo   The DirectDraw SDK shipped with VC++ 4.2 has the required 0x13c-byte DDCAPS.
echo   Add its path to toolchain.local.bat, as described in docs\BUILD.md.
echo(
exit /b 1

:have_dxsdk

if not exist "%DXSDK%\include\ddraw.h" (
    echo ERROR: no include\ddraw.h under "%DXSDK%".
    exit /b 1
)
if not exist "%DXSDK%\lib\ddraw.lib" (
    echo ERROR: no lib\ddraw.lib under "%DXSDK%".
    exit /b 1
)
if not exist "%DXSDK%\include\dsound.h" (
    echo ERROR: no include\dsound.h under "%DXSDK%".
    exit /b 1
)
if not exist "%DXSDK%\lib\dsound.lib" (
    echo ERROR: no lib\dsound.lib under "%DXSDK%".
    exit /b 1
)

set "PATH=%MSVC400%\bin;%PATH%"
set "INCLUDE=%MSVC400%\include;%DXSDK%\include"
set "LIB=%MSVC400%\lib;%DXSDK%\lib"

if not exist build mkdir build
if not exist build\debug mkdir build\debug

rem The clock launcher is build infrastructure only, outside the game's link.
rem It supplies the two retail epochs to LINK/CVTRES without editing their files,
rem changing the host clock or stamping the completed executable.
nmake.exe -nologo -f tools\clock\clock.mak
if errorlevel 1 exit /b 1

rem The overlay tool is build infrastructure too. It writes the units that have
rem intervention records into build\overlay with their recorded insertions; see
rem docs\INTERVENTIONS.md. src itself is never written.
nmake.exe -nologo -f tools\overlay\overlay.mak
if errorlevel 1 exit /b 1

rem Upgrade an older, wall-clock-stamped build once. A normal incremental build
rem remains incremental after its timestamp fields match. An invalid partial
rem output also requests a fresh build; the checker never rewrites the file.
set "CLOCK_REBUILD="
for %%E in (build\ROADRASH.EXE build\debug\ROADRASH.EXE) do (
    if exist %%E (
        build\clock\clock.exe --check %%E
        if errorlevel 1 set "CLOCK_REBUILD=-a"
    )
)

build\clock\clock.exe nmake.exe -nologo -f Makefile %CLOCK_REBUILD% %*
if errorlevel 1 exit /b 1

rem Both links run under the clock: the shipping exe and its debug twin.
for %%E in (build\ROADRASH.EXE build\debug\ROADRASH.EXE) do (
    if exist %%E (
        build\clock\clock.exe --check %%E
        if errorlevel 1 (
            echo ERROR: %%E does not carry the retail timestamps.
            exit /b 1
        )
    )
)

rem The old PDB writer lowercases filenames; reccmp detection is case-sensitive.
rem Rename only a lowercase name: a rename fails while a concurrent driver reads the PDB.
for /f "delims=" %%P in ('dir /b build\debug\roadrash.pdb 2^>nul') do if "%%P"=="roadrash.pdb" (
    ren build\debug\roadrash.pdb ROADRASH.pdb
    if errorlevel 1 exit /b 1
)

rem The shipping link writes no PDB. One left beside it by an older single-link
rem build describes no current executable, so it is removed.
if exist build\ROADRASH.pdb del build\ROADRASH.pdb

rem The per-build reccmp config, copied from tools\reccmp-build.yml. reccmp tools
rem must be run from the directory holding it. They read the debug twin: its PDB
rem describes it, not the shipping exe. It is written only when it differs, so a
rem concurrent driver's build never sees it half written.
fc /b tools\reccmp-build.yml build\reccmp-build.yml >nul 2>&1 || (
    copy /y tools\reccmp-build.yml build\reccmp-build.yml >nul
    if errorlevel 1 exit /b 1
)

echo(
echo Built build\ROADRASH.EXE, the shipping exe, and its debug twin build\debug\ROADRASH.EXE
echo Compare with:  ..\.venv\Scripts\reccmp-reccmp.exe --target ROADRASH  (from build, with a local reference)
