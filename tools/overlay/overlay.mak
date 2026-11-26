# Build infrastructure only; no dependency or object is added to ROADRASH.EXE.
# Invoked from build.bat after the period compiler environment is set.
build\overlay\overlay.exe: tools\overlay\OVERLAY.C tools\overlay\overlay.mak
	@if not exist build\overlay mkdir build\overlay
	cl.exe -nologo -W3 -O2 -G5 -MT -DWIN32 -Fobuild\overlay\OVERLAY.obj -Febuild\overlay\overlay.exe tools\overlay\OVERLAY.C
