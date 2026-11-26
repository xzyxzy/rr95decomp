# Build infrastructure only; no dependency or object is added to ROADRASH.EXE.
# Invoked from build.bat after the period compiler environment is set.
build\clock\clock.exe: tools\clock\CLOCK.C tools\clock\clock.mak
	@if not exist build\clock mkdir build\clock
	cl.exe -nologo -W3 -O2 -G5 -MT -DWIN32 -Fobuild\clock\CLOCK.obj -Febuild\clock\clock.exe tools\clock\CLOCK.C
