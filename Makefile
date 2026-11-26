# Makefile for the ROADRASH.EXE byte-match decompilation.
#
# Driven by nmake 1.x from the MSVC 4.0 toolchain. Invoke through build.bat,
# which sets INCLUDE/LIB/PATH -- running nmake directly from a modern shell
# will pick up a modern cl.exe and produce codegen that matches nothing.

!IF "$(MSVC400)" == ""
!ERROR MSVC400 is not set. Run build.bat instead of nmake directly.
!ENDIF
!IF "$(MSVC200)" == ""
!ERROR MSVC200 is not set. HUFFMAN.C needs Visual C++ 2.0; run build.bat instead of nmake directly.
!ENDIF

OUTDIR = build

# Units with a record in interventions\ compile from build\overlay: the clean unit plus its
# recorded build-time insertions, with #line keeping src\UNIT.C as the file name and every line
# number. -Isrc finds the unit's headers where a direct compile finds them. OVERLAY_FLAGS=-n builds
# without the insertions, a non-matching mode for review; start it from an empty build folder.
# See docs\INTERVENTIONS.md.
OVERLAY = $(OUTDIR)\overlay\overlay.exe
OVERLAY_FLAGS =

# LINK 3.00 sorts equal-key import contributions with its CRT's qsort. The
# modern system MSVCRT40 forwarder permutes retail's IAT slots differently.
# Stage the unchanged period linker and DLLs together, not beside the game.
LINKER_FILES = $(OUTDIR)\linkbin\link.exe $(OUTDIR)\linkbin\mspdb40.dll $(OUTDIR)\linkbin\msvcrt40.dll

# -O2  the original is clearly optimized: frame-pointer omission, loop-invariant
#      hoisting of import thunks, byte-indexed switch tables.
# -G5  Pentium scheduling. Not cosmetic: it is what makes the compiler split a
#      read-modify-compare into a separate load and compare so the two can pair
#      in the U/V pipes, e.g. `mov eax,[esp+0x1c]` + `cmp eax,6` instead of the
#      shorter `cmp dword ptr [esp+0x1c],6`. Measured on WinMain: -G3 and -G4
#      both give 90.44%, -G5 gives 96.91%.
# -MT  static multithreaded CRT. The original's entry stub calls __mtinit and
#      its PDB module list shows build\intel\mt_obj\*.obj, both of which mean
#      LIBCMT. Without -MT, cl emits a LIBC defaultlib directive and the link
#      warns LNK4098.
# -Zi  emit a PDB. reccmp cannot run without one. It lives in build\debug with the
#      debug twin, whose link completes it; the shipping link reads none.
# -Gy  package functions individually so the linker keeps our ordering honest.
CFLAGS = -nologo -c -W3 -O2 -G5 -MT -Zi -Gy -DWIN32 -D_WINDOWS -Fo$(OUTDIR)\ -Fd$(OUTDIR)\debug\ROADRASH.pdb

# -INCREMENTAL:NO keeps the linker from routing calls through padding thunks,
# which would desynchronise every call site from the original.
# -OPT:REF drops library functions that nothing references. Under -DEBUG, LINK 3.00
# keeps them unless told otherwise; retail has no debug record, so its link ran the
# default reference pass. LIBCMT members, import thunks, six IJG functions and
# the reconstructed encoder, modem, compressor and error-name families lose code. The secondary-only modem
# timer is also pruned as ordinary C common storage, with no claimed retail address. The error-name
# routine's function-static buffer is ordinary .bss, which the reference pass keeps.
# -OPT:REF drops a communal that nothing references, so COMMON_KEEP names the src\common globals that only
# hold bytes retail leaves untouched.
COMMON_KEEP = -INCLUDE:_g_abUnused4b7ea8 -INCLUDE:_DAT_004c3e88 -INCLUDE:_g_abUnused4c4040 -INCLUDE:_g_adwJoyUnused -INCLUDE:_g_adwSpanUnused -INCLUDE:_g_abRaceUnused -INCLUDE:_g_abUnused4c802c -INCLUDE:_g_abUnused4c8040 -INCLUDE:_g_abUnused4c8068 -INCLUDE:_g_abUnused4c8070 -INCLUDE:_g_abUnused4c8080 -INCLUDE:_g_abUnused4c8090
LFLAGS = -nologo -OPT:REF -SUBSYSTEM:WINDOWS -INCREMENTAL:NO $(COMMON_KEEP)

# Only the debug twin's link adds these. See the two link rules below.
DEBUG_LFLAGS = -DEBUG -PDB:$(OUTDIR)\debug\ROADRASH.pdb

# winmm matches the retail timeSetEvent/timeKillEvent imports. comdlg32 follows gdi32
# in retail's descriptor order; its thunks now precede the runtime (see CRT_PULL).
LIBS = kernel32.lib user32.lib gdi32.lib comdlg32.lib $(OUTDIR)\DCL.lib advapi32.lib ddraw.lib dsound.lib winmm.lib msacm32.lib tapi32.lib comctl32.lib wsock32.lib $(OUTDIR)\AWEMAN.lib libcmt.lib

OBJS = $(OUTDIR)\MAF.obj $(OUTDIR)\DISPCEL.obj $(OUTDIR)\POOL.obj $(OUTDIR)\RENDERLIST.obj $(OUTDIR)\MUSICTHREAD.obj $(OUTDIR)\LOCLIB.obj $(OUTDIR)\SOUND.obj $(OUTDIR)\ASSETPATH.obj $(OUTDIR)\RANDOM.obj $(OUTDIR)\RACESTART.obj $(OUTDIR)\ERRORMSG.obj $(OUTDIR)\GAMEFREE.obj $(OUTDIR)\SAVELOAD.obj $(OUTDIR)\RSRC.obj $(OUTDIR)\DECOMPRESS.obj $(OUTDIR)\CDPATH.obj $(OUTDIR)\SERCLOSE.obj $(OUTDIR)\IMPLODE.obj $(OUTDIR)\HUFFMAN.obj $(OUTDIR)\VIDEO.obj $(OUTDIR)\SCREENIMAGE.obj $(OUTDIR)\RACENAME.obj $(OUTDIR)\INPUT.obj $(OUTDIR)\RACEREPLICATION.obj $(OUTDIR)\NETSOCK.obj $(OUTDIR)\NETSEND.obj $(OUTDIR)\NETACK.obj $(OUTDIR)\NETHANDSHAKE.obj $(OUTDIR)\CAMSCROLL.obj $(OUTDIR)\COURSE.obj $(OUTDIR)\RACERS.obj $(OUTDIR)\OBJLIST.obj $(OUTDIR)\OBJSCHED.obj $(OUTDIR)\RIVALAI.obj $(OUTDIR)\BIKERLOAD.obj $(OUTDIR)\RACEOWNERS.obj $(OUTDIR)\RACELOAD.obj $(OUTDIR)\OBJQUERY.obj $(OUTDIR)\TRAFFIC.obj $(OUTDIR)\TILESTATE.obj $(OUTDIR)\TAPIKEY.obj $(OUTDIR)\VIEWWIDTH.obj $(OUTDIR)\VERSIONSTR.obj $(OUTDIR)\COURSETABLES.obj $(BSS_OBJS) $(OUTDIR)\FONTNAMES.obj

# DialPhoneNumber @ 0x00410ba0 uses the following dialog table as its token-array end;
# TAPISESSION defines both, so that address does not depend on the code objects' order.
SESSION_OBJS = $(OUTDIR)\SESSION.obj $(OUTDIR)\MESSAGE.obj $(OUTDIR)\ROSTERUI.obj $(OUTDIR)\SERCREATE.obj $(OUTDIR)\SERDIRECTCREATE.obj $(OUTDIR)\SERIAL.obj $(OUTDIR)\SERIALIO.obj $(OUTDIR)\TAPISESSION.obj

# The secondary-image modem reconstruction is a real, unused library input.
# Keep the timer in C common storage; do not retain it through COMMON_KEEP.
MODEM_OBJS = $(OUTDIR)\SERIALMODEM.obj $(OUTDIR)\MODEMTICK.obj

POLYGON_OBJS = $(OUTDIR)\HUDDRAW.obj $(OUTDIR)\SKINBLIT.obj

TEXTURE_OBJS = $(OUTDIR)\TEXSPAN.obj $(OUTDIR)\TEXVIEW.obj

MENU_INPUT_OBJS = $(OUTDIR)\TEXTINPUT.obj

SCREEN_OBJS = $(OUTDIR)\MENUSCREENS.obj

ANIMATION_OBJS = $(OUTDIR)\ANIMLOOK.obj $(OUTDIR)\CARANIM.obj

DISPLAY_OBJS = $(OUTDIR)\COURSETREE.obj

TILE_STREAM_OBJS = $(OUTDIR)\PEDSTRN.obj


TRAFFIC_CONTROL_OBJS = $(OUTDIR)\TRAFFICLIGHT.obj

SPRITE_QUAD_OBJS = $(OUTDIR)\FIXMATH.obj $(OUTDIR)\SCENEPROJ.obj $(OUTDIR)\RACERVIS.obj

RACE_FORWARD_OBJS = $(OUTDIR)\RACEREPLICATION.obj


ACTOR_NET_OBJS = $(OUTDIR)\ACTORNET.obj

TRAFFIC_VIEW_OBJS = $(OUTDIR)\VIEWANGLE.obj $(OUTDIR)\BIKEPHYSICS.obj

TRAFFIC_MOTION_OBJS = $(OUTDIR)\TRAFFIC.obj

RACER_MOTION_OBJS = $(OUTDIR)\BIKEPHYSICS.obj

BIKE_IMPACT_OBJS = $(OUTDIR)\BIKEDAMAGE.obj $(OUTDIR)\BIKEPHYSICS.obj $(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\AISTATE.obj

AI_STEER_OBJS = $(OUTDIR)\BIKEPHYSICS.obj $(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\PLAYERINPUT.obj

ROOT_SUPPORT_OBJS = $(OUTDIR)\KEYSEQUENCES.obj $(OUTDIR)\CHEATS.obj $(OUTDIR)\HUD.obj $(OUTDIR)\HUDDRAW.obj $(OUTDIR)\RACEFADE.obj $(OUTDIR)\CODESTART.obj $(OUTDIR)\CODEEND.obj $(OUTDIR)\RACEINPUT.obj $(OUTDIR)\RACESOUND.obj $(OUTDIR)\MIDIMUSIC.obj $(OUTDIR)\ROADSURFACE.obj $(OUTDIR)\ROADSIDESPRITE.obj $(OUTDIR)\ROADEDGE.obj $(OUTDIR)\HILLBANDS.obj $(OUTDIR)\LEVELRENDER.obj $(OUTDIR)\RACEPAUSE.obj
FRAME_OBJS = $(OUTDIR)\COLLPAIR.obj $(OUTDIR)\OBJSCHED.obj $(OUTDIR)\GAMETICK.obj $(OUTDIR)\RACEREPLICATION.obj

# Retail's runtime starts at 0x00455d90, after the game, the IJG objects and its import
# thunks, and its LIBCMT members follow in the order retail's library search pulled them.
# The IJG objects are named here in retail's alphabetical order. All import libraries
# precede libcmt.lib. COMDLG32's two thunks follow GetCodeEnd @ 0x00455580; DCL.lib
# then places the unchanged decoder at 0x004555a0 before the remaining game imports.
# Native alignment recovers every decoder/import entry and retains the runtime base.
# LINK resolves -INCLUDE: symbols before any object's references, so CRT_PULL, one public
# symbol of each LIBCMT member in retail's order, loads each member's code where retail's is
# and its data in retail's order. The list stops at crt0msg.obj: the search then pulls the rest in
# retail's order by itself, starting with assert.obj (pulled by handler.obj's __assert, its code
# discarded), so its data sits right after crt0msg.obj's as in retail.
# _filelength and _access are the old names, resolved by OLDNAMES.lib after LIBCMT's first pass.
# KERNEL32's second pass therefore places the RtlUnwind thunk ahead of their two members.
JPEG_LINK_OBJS = $(OUTDIR)\jcomapi.obj $(OUTDIR)\jdapimin.obj $(OUTDIR)\jdapistd.obj $(OUTDIR)\jdatasrc.obj $(OUTDIR)\jdcoefct.obj $(OUTDIR)\jdcolor.obj $(OUTDIR)\jddctmgr.obj $(OUTDIR)\jdhuff.obj $(OUTDIR)\jdinput.obj $(OUTDIR)\jdmainct.obj $(OUTDIR)\jdmarker.obj $(OUTDIR)\jdmaster.obj $(OUTDIR)\jdmerge.obj $(OUTDIR)\jdpostct.obj $(OUTDIR)\jdsample.obj $(OUTDIR)\jerror.obj $(OUTDIR)\jidctflt.obj $(OUTDIR)\jidctfst.obj $(OUTDIR)\jidctint.obj $(OUTDIR)\jidctred.obj $(OUTDIR)\jmemmgr.obj $(OUTDIR)\jmemnobs.obj $(OUTDIR)\jquant1.obj $(OUTDIR)\jquant2.obj $(OUTDIR)\jutils.obj
CRT_PULL = -INCLUDE:_free -INCLUDE:_malloc -INCLUDE:_sprintf -INCLUDE:_srand -INCLUDE:__isctype \
	-INCLUDE:__pctype -INCLUDE:___mb_cur_max -INCLUDE:_exit -INCLUDE:_puts -INCLUDE:__fwrite_lk -INCLUDE:_strtol \
	-INCLUDE:__ftol -INCLUDE:__adj_fdiv_m32 -INCLUDE:__fltused -INCLUDE:_strcspn -INCLUDE:__strnicmp \
	-INCLUDE:_realloc -INCLUDE:__alldiv -INCLUDE:_strncmp -INCLUDE:_fclose -INCLUDE:__fsopen -INCLUDE:_strpbrk \
	-INCLUDE:_strrchr -INCLUDE:_fread -INCLUDE:_fprintf -INCLUDE:___initstdio -INCLUDE:_sscanf -INCLUDE:_getenv \
	-INCLUDE:_strerror -INCLUDE:_vsprintf -INCLUDE:_strchr -INCLUDE:_strncpy -INCLUDE:??2@YAPAXI@Z \
	-INCLUDE:??3@YAXPAX@Z -INCLUDE:__global_unwind2 \
	-INCLUDE:?_JumpToContinuation@@YGXPAXPAUEHRegistrationNode@@@Z -INCLUDE:_memmove -INCLUDE:_time \
	-INCLUDE:__beginthreadex -INCLUDE:_WinMainCRTStartup -INCLUDE:__heap_init -INCLUDE:__newmode \
	-INCLUDE:__callnewh -INCLUDE:__flsbuf -INCLUDE:__output -INCLUDE:__mtinit -INCLUDE:___crtGetStringTypeA \
	-INCLUDE:__mtinitlocks -INCLUDE:__stbuf -INCLUDE:__lseek -INCLUDE:__ioinit -INCLUDE:__dosmaperr \
	-INCLUDE:__write -INCLUDE:__fflush_lk -INCLUDE:_toupper -INCLUDE:__setdefaultprecision \
	-INCLUDE:__ms_p5_test_fdiv -INCLUDE:__cfltcvt_tab -INCLUDE:__forcdecpt -INCLUDE:_tolower \
	-INCLUDE:___lc_codepage -INCLUDE:__close -INCLUDE:__freebuf -INCLUDE:__openfile -INCLUDE:__getstream \
	-INCLUDE:__filbuf -INCLUDE:__read -INCLUDE:_calloc -INCLUDE:__fcloseall -INCLUDE:__input \
	-INCLUDE:__sys_errlist -INCLUDE:__mbsnbicoll -INCLUDE:___wtomb_environ -INCLUDE:___InternalCxxFrameHandler \
	-INCLUDE:__CallSettingFrame@12 -INCLUDE:___loctotime_t -INCLUDE:__XcptFilter -INCLUDE:__except_handler3 \
	-INCLUDE:__ismbblead -INCLUDE:__setenvp -INCLUDE:__setargv -INCLUDE:___crtGetEnvironmentStringsA \
	-INCLUDE:__setmbcp -INCLUDE:__FF_MSGBANNER

# RACERS holds the full initialized racer block after its functions, including
# the shared name IDs. Its path-literal COMDATs keep native four-byte alignment;
# BIKEMOVE keeps the shared racer count/pointers, cop-name and pacing state
# after that block, together with the two cop-name accessors.
RACE_LITERAL_OBJS = $(OUTDIR)\RACERS.obj

# Retail's first uninitialized block, 0x00479310..0x0049e678: data-only C++ units in src\bss whose .bss LINK
# lays out in this order, each unit's globals in name-hash order, with placeholders where retail leaves bytes
# untouched. One entry is not data-only: DDERRNAME is the C unit src\DDERRNAME.C, listed here because its
# routine's 32-byte static buffer is linked at the untouched bytes after RENDERLIST's block. LINK drops the
# routine itself. CHARPICKBSS also holds the preceding four-byte unidentified allocation;
# the other storage-only seams retain their measured name-order or alignment boundaries.
BSS_OBJS = $(OUTDIR)\NETLAYERBSS.obj $(OUTDIR)\NETLAYERBSS2.obj $(OUTDIR)\NETLAYERBSS3.obj $(OUTDIR)\NETLAYERBSS4.obj $(OUTDIR)\NETLAYERBSS5.obj $(OUTDIR)\NETLAYERBSS6.obj $(OUTDIR)\VIDEOBSS.obj $(OUTDIR)\MUSICTHREADBSS.obj $(OUTDIR)\RACERSBSS.obj $(OUTDIR)\BINDUIBSS.obj $(OUTDIR)\RENDERLISTBSS.obj $(OUTDIR)\DDERRNAME.obj $(OUTDIR)\TAPIINITBSS.obj $(OUTDIR)\LINELOOPBSS.obj $(OUTDIR)\PHONEEDITBSS.obj $(OUTDIR)\LINELOOPBSS2.obj $(OUTDIR)\POOLBSS.obj $(OUTDIR)\TEXTINPUTBSS.obj $(OUTDIR)\TEXTINPUTBSS2.obj $(OUTDIR)\RACESTARTBSS.obj $(OUTDIR)\ROSTERUIBSS.obj $(OUTDIR)\TEXVIEWBSS.obj $(OUTDIR)\RACENAMEBSS.obj $(OUTDIR)\SURFLOCKBSS.obj $(OUTDIR)\SCREENARTBSS.obj $(OUTDIR)\SCREENARTBSS2.obj $(OUTDIR)\BACKRESTBSS.obj $(OUTDIR)\ROOTWINDOWBSS.obj $(OUTDIR)\ROOTWINDOWBSS2.obj $(OUTDIR)\ROOTWINDOWBSS3.obj $(OUTDIR)\DIALDRAWBSS.obj $(OUTDIR)\ROOTWINDOWBSS4.obj $(OUTDIR)\ROOTWINDOWBSS5.obj $(OUTDIR)\SCREENFLOWBSS.obj $(OUTDIR)\CHARPICKBSS.obj $(OUTDIR)\UNUSED497060.obj $(OUTDIR)\SAVELOADBSS.obj $(OUTDIR)\LOCLIBBSS.obj $(OUTDIR)\NETMSGBSS.obj $(OUTDIR)\COPTRANSBSS.obj $(OUTDIR)\MIDIPLAYBSS.obj $(OUTDIR)\UNUSED497658.obj $(OUTDIR)\RACESOUNDBSS.obj $(OUTDIR)\AUDIOEVTBSS.obj $(OUTDIR)\OBJSCHEDBSS.obj $(OUTDIR)\NETPOLLBSS.obj $(OUTDIR)\NETBOOTBSS.obj $(OUTDIR)\NETHANDSHAKEBSS.obj $(OUTDIR)\NETSTAGEQUEUEBSS.obj $(OUTDIR)\NETSTAGEQUEUEBSS2.obj $(OUTDIR)\NETSTAGEQUEUEBSS3.obj $(OUTDIR)\NETSTAGEQUEUEBSS4.obj $(OUTDIR)\NETSTAGEQUEUEBSS5.obj $(OUTDIR)\NETSTAGEQUEUEBSS6.obj $(OUTDIR)\NETDIRTYBSS.obj $(OUTDIR)\NETRELAYBSS.obj $(OUTDIR)\NETSTAGEQUEUEBSS7.obj $(OUTDIR)\NETRELAYBSS2.obj $(OUTDIR)\COURSEBSS.obj $(OUTDIR)\NETSOCKBSS.obj $(OUTDIR)\NETSOCKBSS2.obj $(OUTDIR)\RACELOADBSS.obj $(OUTDIR)\ASSETPATHBSS.obj $(OUTDIR)\MESSAGEBSS.obj $(OUTDIR)\SKINBLITBSS.obj $(OUTDIR)\RESTROOMBSS.obj $(OUTDIR)\HUDBSS.obj $(OUTDIR)\COURSETREEBSS.obj $(OUTDIR)\GAMEFREEBSS.obj $(OUTDIR)\DDINITBSS.obj $(OUTDIR)\MAFBSS.obj $(OUTDIR)\MAFBSS2.obj $(OUTDIR)\MAFBSS3.obj $(OUTDIR)\HUDDRAWBSS.obj $(OUTDIR)\RACEINPUTBSS.obj $(OUTDIR)\DISPCELBSS.obj $(OUTDIR)\TRACKGRAPHBSS.obj

# Retail's second uninitialized block, 0x0049e810..0x004c80a8: data-only C units in src\common, each a run of
# retail-consecutive communals in name-hash order, with placeholders where retail leaves bytes untouched. Five
# audio holders and TRAFFICCOMMON5 also contain adjacent placeholder definitions with compatible hashes. LINK
# lays different objects' communals out in reverse link order, so this list runs from the block's end to its start.
COMMON_OBJS = $(OUTDIR)\RACESOUNDCOMMON2.obj $(OUTDIR)\RACESOUNDCOMMON.obj $(OUTDIR)\MUSICSTARTCOMMON.obj $(OUTDIR)\UNUSED4C8070.obj $(OUTDIR)\MUSICTHREADCOMMON.obj $(OUTDIR)\SOUNDCOMMON.obj $(OUTDIR)\UNUSED4C802C.obj $(OUTDIR)\HUDCOMMON3.obj $(OUTDIR)\RANDTRACKCOMMON.obj $(OUTDIR)\TEXVIEWCOMMON.obj $(OUTDIR)\NETQUEUEINCOMMON3.obj $(OUTDIR)\NETQUEUEINCOMMON2.obj $(OUTDIR)\NETQUEUEINCOMMON.obj $(OUTDIR)\CAMSCROLLCOMMON.obj $(OUTDIR)\MIDIPLAYCOMMON.obj $(OUTDIR)\OBJSCHEDCOMMON4.obj $(OUTDIR)\OBJSCHEDCOMMON3.obj $(OUTDIR)\OBJSCHEDCOMMON2.obj $(OUTDIR)\OBJSCHEDCOMMON.obj $(OUTDIR)\ROADBUCKETCOMMON2.obj $(OUTDIR)\ROADBUCKETCOMMON.obj $(OUTDIR)\NETGLOBALSCOMMON5.obj $(OUTDIR)\NETGLOBALSCOMMON4.obj $(OUTDIR)\NETGLOBALSCOMMON3.obj $(OUTDIR)\NETGLOBALSCOMMON2.obj $(OUTDIR)\NETGLOBALSCOMMON.obj $(OUTDIR)\PEDSTRNCOMMON.obj $(OUTDIR)\NETSOCKCOMMON.obj $(OUTDIR)\HUDCOMMON2.obj $(OUTDIR)\LEVELRENDERCOMMON3.obj $(OUTDIR)\LEVELRENDERCOMMON2.obj $(OUTDIR)\LEVELRENDERCOMMON.obj $(OUTDIR)\RACERVISCOMMON31.obj $(OUTDIR)\RACERVISCOMMON30.obj $(OUTDIR)\RACERVISCOMMON29.obj $(OUTDIR)\RACERVISCOMMON28.obj $(OUTDIR)\RACERVISCOMMON27.obj $(OUTDIR)\RACERVISCOMMON26.obj $(OUTDIR)\RACERVISCOMMON25.obj $(OUTDIR)\RACERVISCOMMON24.obj $(OUTDIR)\RACERVISCOMMON23.obj $(OUTDIR)\RACERVISCOMMON22.obj $(OUTDIR)\RACERVISCOMMON21.obj $(OUTDIR)\RACERVISCOMMON20.obj $(OUTDIR)\RACERVISCOMMON19.obj $(OUTDIR)\RACERVISCOMMON18.obj $(OUTDIR)\RACERVISCOMMON17.obj $(OUTDIR)\RACERVISCOMMON16.obj $(OUTDIR)\RACERVISCOMMON15.obj $(OUTDIR)\RACERVISCOMMON14.obj $(OUTDIR)\RACERVISCOMMON13.obj $(OUTDIR)\RACERVISCOMMON12.obj $(OUTDIR)\RACERVISCOMMON11.obj $(OUTDIR)\RACERVISCOMMON10.obj $(OUTDIR)\RACERVISCOMMON9.obj $(OUTDIR)\RACERVISCOMMON8.obj $(OUTDIR)\RACERVISCOMMON7.obj $(OUTDIR)\RACERVISCOMMON6.obj $(OUTDIR)\RACERVISCOMMON5.obj $(OUTDIR)\RACERVISCOMMON4.obj $(OUTDIR)\RACERVISCOMMON3.obj $(OUTDIR)\RACERVISCOMMON2.obj $(OUTDIR)\RACERVISCOMMON.obj $(OUTDIR)\CARANIMCOMMON.obj $(OUTDIR)\HUDCOMMON.obj $(OUTDIR)\BIKEMOVECOMMON.obj $(OUTDIR)\FRAMEPUBLISHCOMMON.obj $(OUTDIR)\GAMECONFIGCOMMON.obj $(OUTDIR)\MAFCOMMON.obj $(OUTDIR)\GAMETICKCOMMON.obj $(OUTDIR)\AIDRIVECOMMON.obj $(OUTDIR)\POLYFILLCOMMON.obj $(OUTDIR)\TRAFFICCOMMON5.obj $(OUTDIR)\TRAFFICCOMMON4.obj $(OUTDIR)\TRAFFICCOMMON3.obj $(OUTDIR)\TRAFFICCOMMON2.obj $(OUTDIR)\TRAFFICCOMMON.obj $(OUTDIR)\DRIVECTRLCOMMON.obj $(OUTDIR)\DISPCELCOMMON.obj $(OUTDIR)\REJOINEDGECOMMON.obj $(OUTDIR)\TILEBUILDCOMMON3.obj $(OUTDIR)\TILEBUILDCOMMON2.obj $(OUTDIR)\SEGRINGCOMMON.obj $(OUTDIR)\TILEBUILDCOMMON.obj

all: $(OUTDIR)\ROADRASH.EXE $(OUTDIR)\debug\ROADRASH.EXE

# COPY preserves source timestamps: a Makefile prerequisite here would keep
# these copies out of date and relink an otherwise unchanged executable.
$(OUTDIR)\linkbin\link.exe: "$(MSVC400)\bin\link.exe"
	@if not exist $(OUTDIR)\linkbin mkdir $(OUTDIR)\linkbin
	copy /Y "$(MSVC400)\bin\link.exe" "$@"

$(OUTDIR)\linkbin\mspdb40.dll: "$(MSVC400)\bin\mspdb40.dll"
	@if not exist $(OUTDIR)\linkbin mkdir $(OUTDIR)\linkbin
	copy /Y "$(MSVC400)\bin\mspdb40.dll" "$@"

$(OUTDIR)\linkbin\msvcrt40.dll: "$(MSVC400)\redist\msvcrt40.dll"
	@if not exist $(OUTDIR)\linkbin mkdir $(OUTDIR)\linkbin
	copy /Y "$(MSVC400)\redist\msvcrt40.dll" "$@"

RESTROOM_OBJS = $(OUTDIR)\RESTROOM.obj $(OUTDIR)\MIXERUI.obj $(OUTDIR)\DIALOGS.res
$(OUTDIR)\RESTROOM.obj: src\RESTROOM.C src\MENU.H src\RESTROOM.H src\SAVEGAME.H src\RACERSPEC.H src\SCREENFLOW.H src\MENUINPUT.H src\RESULT.H src\NETSESSION.H src\RACESELECT.H src\RACEINIT.H src\PHONEBOOK.H src\LOBBY.H src\JUKEBOX.H src\UIRENDER.H src\MUSICMSG.H src\GRAPHICSUI.H src\VIDEO.H Makefile interventions\RESTROOM.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\RESTROOM.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\RESTROOM.C

$(OUTDIR)\MIXERUI.obj: src\MIXERUI.C src\MIXERUI.H src\MENU.H Makefile interventions\MIXERUI.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\MIXERUI.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\MIXERUI.C


$(OUTDIR)\DIALOGS.res: src\DIALOGS.RC src\VERSION.RC src\MIXER.RC src\ROSTER.RC src\TAPI.RC src\MESSAGE.RC src\DIALUP.RC src\HOSTENTRY.RC src\STRINGS.RC src\ROADRASH.ICO Makefile
	rc.exe -r -fo $(OUTDIR)\DIALOGS.res src\DIALOGS.RC

$(OUTDIR)\SAVELOAD.obj: src\SAVELOAD.C src\RACESELECT.H src\SAVEGAME.H src\MENU.H src\RACERSPEC.H src\SOUNDLOAD.H src\NETSESSION.H src\PHONEFMT.H Makefile
	cl.exe $(CFLAGS) -Isrc src\SAVELOAD.C




$(OUTDIR)\TILESTATE.obj: src\TILESTATE.C src\DISPLIST.H src\EVENTREC.H src\LANEREC.H src\MAFSTREAM.H src\OBJPOOL.H src\RECORDS.H src\RENDERREC.H src\TILEBUILD.H src\TILECORE.H src\TILEFORK.H src\TILEGEOM.H src\TILENODE.H src\TILESTREAM.H src\TRACKREC.H Makefile interventions\TILESTATE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\TILESTATE.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\TILESTATE.C


$(OUTDIR)\TAPIKEY.obj: src\TAPIKEY.C src\TAPIUI.H src\PHONEFMT.H src\PHONEBOOK.H src\TAPIQUERY.H src\TAPIDIAL.H Makefile interventions\TAPIKEY.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\TAPIKEY.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\TAPIKEY.C


$(OUTDIR)\FONTNAMES.obj: src\FONTNAMES.C Makefile
	cl.exe $(CFLAGS) src\FONTNAMES.C





$(OUTDIR)\VIEWWIDTH.obj: src\VIEWWIDTH.C Makefile
	cl.exe $(CFLAGS) src\VIEWWIDTH.C

$(OUTDIR)\VERSIONSTR.obj: src\VERSIONSTR.C Makefile
	cl.exe $(CFLAGS) src\VERSIONSTR.C

$(OUTDIR)\COURSETABLES.obj: src\COURSETABLES.C src\ASSETTAB.H src\RENDERVIEW.H Makefile
	cl.exe $(CFLAGS) src\COURSETABLES.C

$(OUTDIR)\NETLAYERBSS.obj: src\bss\NETLAYERBSS.CPP src\NETFRAME.H src\NETXMIT.H src\NETSESSION.H Makefile
	cl.exe $(CFLAGS) src\bss\NETLAYERBSS.CPP

$(OUTDIR)\NETLAYERBSS2.obj: src\bss\NETLAYERBSS2.CPP src\NETFRAME.H src\NETXMIT.H src\NETSESSION.H Makefile
	cl.exe $(CFLAGS) src\bss\NETLAYERBSS2.CPP

$(OUTDIR)\NETLAYERBSS3.obj: src\bss\NETLAYERBSS3.CPP src\NETFRAME.H src\NETXMIT.H src\NETSESSION.H Makefile
	cl.exe $(CFLAGS) src\bss\NETLAYERBSS3.CPP

$(OUTDIR)\NETLAYERBSS4.obj: src\bss\NETLAYERBSS4.CPP src\NETFRAME.H src\NETXMIT.H src\NETSESSION.H Makefile
	cl.exe $(CFLAGS) src\bss\NETLAYERBSS4.CPP

$(OUTDIR)\NETLAYERBSS5.obj: src\bss\NETLAYERBSS5.CPP src\NETFRAME.H src\NETXMIT.H src\NETSESSION.H Makefile
	cl.exe $(CFLAGS) src\bss\NETLAYERBSS5.CPP

$(OUTDIR)\NETLAYERBSS6.obj: src\bss\NETLAYERBSS6.CPP src\NETFRAME.H src\NETXMIT.H src\NETSESSION.H src\VIDEO.H src\RENDERDD.H src\UIRENDER.H src\MUSICMSG.H src\MIXERUI.H src\SOUNDLOAD.H src\INPUT.H Makefile
	cl.exe $(CFLAGS) src\bss\NETLAYERBSS6.CPP

$(OUTDIR)\VIDEOBSS.obj: src\bss\VIDEOBSS.CPP src\VIDEO.H src\RENDERDD.H src\UIRENDER.H src\MUSICMSG.H src\MIXERUI.H src\SOUNDLOAD.H src\INPUT.H src\SESSIONROSTER.H src\PHONEBOOK.H Makefile
	cl.exe $(CFLAGS) src\bss\VIDEOBSS.CPP

$(OUTDIR)\MUSICTHREADBSS.obj: src\bss\MUSICTHREADBSS.CPP src\MUSICMSG.H Makefile
	cl.exe $(CFLAGS) src\bss\MUSICTHREADBSS.CPP

$(OUTDIR)\RACERSBSS.obj: src\bss\RACERSBSS.CPP src\RACEWIRE.H src\RACEINIT.H src\OBJPOOL.H src\RENDERVIEW.H src\RENDERNODE.H src\DYNFRAME.H src\CAMERAFRAME.H Makefile
	cl.exe $(CFLAGS) src\bss\RACERSBSS.CPP

$(OUTDIR)\BINDUIBSS.obj: src\bss\BINDUIBSS.CPP src\INPUT.H Makefile
	cl.exe $(CFLAGS) src\bss\BINDUIBSS.CPP

$(OUTDIR)\RENDERLISTBSS.obj: src\bss\RENDERLISTBSS.CPP src\TEXTURE.H src\RENDERPOOL.H src\RENDERREC.H src\SESSIONROSTER.H src\DYNFRAME.H src\POOLEDALLOC.H Makefile
	cl.exe $(CFLAGS) src\bss\RENDERLISTBSS.CPP

$(OUTDIR)\DDERRNAME.obj: src\DDERRNAME.C Makefile
	cl.exe $(CFLAGS) src\DDERRNAME.C

$(OUTDIR)\TAPIINITBSS.obj: src\bss\TAPIINITBSS.CPP src\TAPIUI.H Makefile
	cl.exe $(CFLAGS) src\bss\TAPIINITBSS.CPP

$(OUTDIR)\LINELOOPBSS.obj: src\bss\LINELOOPBSS.CPP src\TAPICALL.H src\TAPIDIAL.H src\PHONEBOOK.H src\TAPIUI.H Makefile
	cl.exe $(CFLAGS) src\bss\LINELOOPBSS.CPP

$(OUTDIR)\PHONEEDITBSS.obj: src\bss\PHONEEDITBSS.CPP src\TAPIUI.H src\PHONEBOOK.H Makefile
	cl.exe $(CFLAGS) src\bss\PHONEEDITBSS.CPP

$(OUTDIR)\LINELOOPBSS2.obj: src\bss\LINELOOPBSS2.CPP src\TAPIUI.H Makefile
	cl.exe $(CFLAGS) src\bss\LINELOOPBSS2.CPP

$(OUTDIR)\POOLBSS.obj: src\bss\POOLBSS.CPP src\SOUNDLOAD.H src\SOUND.H src\STREAMCTL.H src\TILESTREAM.H src\ARCHIVE.H Makefile
	cl.exe $(CFLAGS) src\bss\POOLBSS.CPP

$(OUTDIR)\TEXTINPUTBSS.obj: src\bss\TEXTINPUTBSS.CPP src\MENUINPUT.H src\LOBBY.H Makefile
	cl.exe $(CFLAGS) src\bss\TEXTINPUTBSS.CPP

$(OUTDIR)\TEXTINPUTBSS2.obj: src\bss\TEXTINPUTBSS2.CPP src\MENUINPUT.H src\LOBBY.H src\RACEFADE.H Makefile
	cl.exe $(CFLAGS) src\bss\TEXTINPUTBSS2.CPP

$(OUTDIR)\RACESTARTBSS.obj: src\bss\RACESTARTBSS.CPP src\RACEWIRE.H src\RACEFADE.H src\RACEINPUT.H src\RACERCONTROL.H src\TAPICALL.H src\MENUINPUT.H src\TILENODE.H src\HUDDRAW.H Makefile
	cl.exe $(CFLAGS) src\bss\RACESTARTBSS.CPP

$(OUTDIR)\ROSTERUIBSS.obj: src\bss\ROSTERUIBSS.CPP src\ROSTERUI.H src\TAPIDIAL.H Makefile
	cl.exe $(CFLAGS) src\bss\ROSTERUIBSS.CPP

$(OUTDIR)\TEXVIEWBSS.obj: src\bss\TEXVIEWBSS.CPP src\TEXTURE.H src\DYNFRAME.H Makefile
	cl.exe $(CFLAGS) src\bss\TEXVIEWBSS.CPP

$(OUTDIR)\RACENAMEBSS.obj: src\bss\RACENAMEBSS.CPP src\TEXTURE.H src\DYNFRAME.H src\MENU.H Makefile
	cl.exe $(CFLAGS) src\bss\RACENAMEBSS.CPP

$(OUTDIR)\SURFLOCKBSS.obj: src\bss\SURFLOCKBSS.CPP src\UIRENDER.H src\SCRATCH.H Makefile
	cl.exe $(CFLAGS) src\bss\SURFLOCKBSS.CPP

$(OUTDIR)\SCREENARTBSS.obj: src\bss\SCREENARTBSS.CPP src\SCREENFLOW.H src\MENUINPUT.H Makefile
	cl.exe $(CFLAGS) src\bss\SCREENARTBSS.CPP

$(OUTDIR)\SCREENARTBSS2.obj: src\bss\SCREENARTBSS2.CPP src\UIRENDER.H src\SCRATCH.H src\SCREENFLOW.H src\MENUINPUT.H Makefile
	cl.exe $(CFLAGS) src\bss\SCREENARTBSS2.CPP

$(OUTDIR)\BACKRESTBSS.obj: src\bss\BACKRESTBSS.CPP src\UIRENDER.H src\SCRATCH.H Makefile
	cl.exe $(CFLAGS) src\bss\BACKRESTBSS.CPP

$(OUTDIR)\ROOTWINDOWBSS.obj: src\bss\ROOTWINDOWBSS.CPP src\SCREENFLOW.H src\UIRENDER.H src\RACEFADE.H src\KEYCOMMAND.H src\SPLASH.H src\MENU.H src\SCREENSTATE.H Makefile
	cl.exe $(CFLAGS) src\bss\ROOTWINDOWBSS.CPP

$(OUTDIR)\ROOTWINDOWBSS2.obj: src\bss\ROOTWINDOWBSS2.CPP src\SCREENFLOW.H src\UIRENDER.H src\RACEFADE.H src\KEYCOMMAND.H src\SPLASH.H src\MENU.H src\MENUINPUT.H Makefile
	cl.exe $(CFLAGS) src\bss\ROOTWINDOWBSS2.CPP

$(OUTDIR)\ROOTWINDOWBSS3.obj: src\bss\ROOTWINDOWBSS3.CPP src\SCREENFLOW.H src\UIRENDER.H src\RACEFADE.H src\KEYCOMMAND.H src\SPLASH.H src\MENU.H src\SCREENSTATE.H src\MENUINPUT.H Makefile
	cl.exe $(CFLAGS) src\bss\ROOTWINDOWBSS3.CPP

$(OUTDIR)\DIALDRAWBSS.obj: src\bss\DIALDRAWBSS.CPP src\SCREENFLOW.H src\UIRENDER.H src\RACEFADE.H src\KEYCOMMAND.H src\SPLASH.H src\MENU.H src\SCREENSTATE.H Makefile
	cl.exe $(CFLAGS) src\bss\DIALDRAWBSS.CPP

$(OUTDIR)\ROOTWINDOWBSS4.obj: src\bss\ROOTWINDOWBSS4.CPP src\MENU.H src\UIRENDER.H Makefile
	cl.exe $(CFLAGS) src\bss\ROOTWINDOWBSS4.CPP

$(OUTDIR)\ROOTWINDOWBSS5.obj: src\bss\ROOTWINDOWBSS5.CPP src\SCREENFLOW.H src\UIRENDER.H src\RACEFADE.H src\KEYCOMMAND.H src\SPLASH.H src\MENU.H src\SCREENSTATE.H src\MENUINPUT.H Makefile
	cl.exe $(CFLAGS) src\bss\ROOTWINDOWBSS5.CPP

$(OUTDIR)\SCREENFLOWBSS.obj: src\bss\SCREENFLOWBSS.CPP src\MENU.H src\SPLASH.H src\MENUINPUT.H src\UIRENDER.H src\RESULT.H Makefile
	cl.exe $(CFLAGS) src\bss\SCREENFLOWBSS.CPP

$(OUTDIR)\CHARPICKBSS.obj: src\bss\CHARPICKBSS.CPP Makefile
	cl.exe $(CFLAGS) src\bss\CHARPICKBSS.CPP

$(OUTDIR)\UNUSED497060.obj: src\bss\UNUSED497060.CPP Makefile
	cl.exe $(CFLAGS) src\bss\UNUSED497060.CPP

$(OUTDIR)\SAVELOADBSS.obj: src\bss\SAVELOADBSS.CPP src\SAVEGAME.H src\SOUNDLOAD.H src\NETSESSION.H src\PHONEFMT.H Makefile
	cl.exe $(CFLAGS) src\bss\SAVELOADBSS.CPP

$(OUTDIR)\LOCLIBBSS.obj: src\bss\LOCLIBBSS.CPP src\PHONEFMT.H src\TILESTREAM.H src\SOUNDLOAD.H Makefile
	cl.exe $(CFLAGS) src\bss\LOCLIBBSS.CPP

$(OUTDIR)\NETMSGBSS.obj: src\bss\NETMSGBSS.CPP src\NETSESSION.H src\SESSIONMSG.H src\RACEWIRE.H src\RACERFLOW.H src\MENU.H src\CHATSTATE.H src\MENUINPUT.H src\LOBBY.H src\PHONEBOOK.H Makefile
	cl.exe $(CFLAGS) src\bss\NETMSGBSS.CPP

$(OUTDIR)\COPTRANSBSS.obj: src\bss\COPTRANSBSS.CPP src\SERIAL.H src\PENDINGCOP.H Makefile
	cl.exe $(CFLAGS) src\bss\COPTRANSBSS.CPP

$(OUTDIR)\MIDIPLAYBSS.obj: src\bss\MIDIPLAYBSS.CPP src\MIDI.H src\SOUND.H src\MIDIASSET.H src\MIDIPLAY.H Makefile
	cl.exe $(CFLAGS) src\bss\MIDIPLAYBSS.CPP

$(OUTDIR)\UNUSED497658.obj: src\bss\UNUSED497658.CPP Makefile
	cl.exe $(CFLAGS) src\bss\UNUSED497658.CPP

$(OUTDIR)\RACESOUNDBSS.obj: src\bss\RACESOUNDBSS.CPP src\MIXERUI.H src\STREAMCTL.H src\CAMERAFRAME.H src\GAMEEVENT.H src\MIDIASSET.H src\SOUNDLOAD.H src\SAVEGAME.H Makefile
	cl.exe $(CFLAGS) src\bss\RACESOUNDBSS.CPP

$(OUTDIR)\AUDIOEVTBSS.obj: src\bss\AUDIOEVTBSS.CPP src\GAMEEVENT.H Makefile
	cl.exe $(CFLAGS) src\bss\AUDIOEVTBSS.CPP

$(OUTDIR)\OBJSCHEDBSS.obj: src\bss\OBJSCHEDBSS.CPP src\STREAMCTL.H src\CAMERAFRAME.H src\GAMEEVENT.H src\MIDIASSET.H src\SOUNDLOAD.H src\MIXERUI.H src\SAVEGAME.H src\OBJPOOL.H src\RENDERREC.H src\RACECOLL.H Makefile
	cl.exe $(CFLAGS) src\bss\OBJSCHEDBSS.CPP

$(OUTDIR)\NETPOLLBSS.obj: src\bss\NETPOLLBSS.CPP src\NETFRAME.H src\NETXMIT.H src\NETSESSION.H src\SESSIONROSTER.H Makefile
	cl.exe $(CFLAGS) src\bss\NETPOLLBSS.CPP

$(OUTDIR)\NETBOOTBSS.obj: src\bss\NETBOOTBSS.CPP src\NETFRAME.H src\NETSESSION.H Makefile
	cl.exe $(CFLAGS) src\bss\NETBOOTBSS.CPP

$(OUTDIR)\NETHANDSHAKEBSS.obj: src\bss\NETHANDSHAKEBSS.CPP src\NETFRAME.H src\NETXMIT.H src\NETSESSION.H src\HELLOFRAME.H Makefile
	cl.exe $(CFLAGS) src\bss\NETHANDSHAKEBSS.CPP

$(OUTDIR)\NETSTAGEQUEUEBSS.obj: src\bss\NETSTAGEQUEUEBSS.CPP src\NETSTAGE.H src\RACEWIRE.H src\RACESYNC.H src\NETOWN.H Makefile
	cl.exe $(CFLAGS) src\bss\NETSTAGEQUEUEBSS.CPP

$(OUTDIR)\NETSTAGEQUEUEBSS2.obj: src\bss\NETSTAGEQUEUEBSS2.CPP src\NETSTAGE.H src\RACEWIRE.H src\RACESYNC.H src\NETOWN.H src\BIKECONTROL.H src\NETSTATEIN.H src\RACEFORWARD.H src\TRAFFICBUILD.H src\NETPUBLISH.H Makefile
	cl.exe $(CFLAGS) src\bss\NETSTAGEQUEUEBSS2.CPP

$(OUTDIR)\NETSTAGEQUEUEBSS3.obj: src\bss\NETSTAGEQUEUEBSS3.CPP src\NETSTAGE.H src\RACEWIRE.H src\RACESYNC.H src\NETOWN.H Makefile
	cl.exe $(CFLAGS) src\bss\NETSTAGEQUEUEBSS3.CPP

$(OUTDIR)\NETSTAGEQUEUEBSS4.obj: src\bss\NETSTAGEQUEUEBSS4.CPP src\NETSTAGE.H src\RACEWIRE.H src\RACESYNC.H src\NETOWN.H Makefile
	cl.exe $(CFLAGS) src\bss\NETSTAGEQUEUEBSS4.CPP

$(OUTDIR)\NETSTAGEQUEUEBSS5.obj: src\bss\NETSTAGEQUEUEBSS5.CPP src\NETSTAGE.H src\RACEWIRE.H src\RACESYNC.H src\NETOWN.H Makefile
	cl.exe $(CFLAGS) src\bss\NETSTAGEQUEUEBSS5.CPP

$(OUTDIR)\NETSTAGEQUEUEBSS6.obj: src\bss\NETSTAGEQUEUEBSS6.CPP src\NETSTAGE.H src\RACEWIRE.H src\RACESYNC.H src\NETOWN.H Makefile
	cl.exe $(CFLAGS) src\bss\NETSTAGEQUEUEBSS6.CPP

$(OUTDIR)\NETDIRTYBSS.obj: src\bss\NETDIRTYBSS.CPP src\NETSTAGE.H Makefile
	cl.exe $(CFLAGS) src\bss\NETDIRTYBSS.CPP

$(OUTDIR)\NETRELAYBSS.obj: src\bss\NETRELAYBSS.CPP src\NETSTAGE.H src\RACEWIRE.H src\RACESYNC.H src\NETOWN.H Makefile
	cl.exe $(CFLAGS) src\bss\NETRELAYBSS.CPP

$(OUTDIR)\NETSTAGEQUEUEBSS7.obj: src\bss\NETSTAGEQUEUEBSS7.CPP src\NETSTAGE.H src\RACEWIRE.H src\RACESYNC.H src\NETOWN.H Makefile
	cl.exe $(CFLAGS) src\bss\NETSTAGEQUEUEBSS7.CPP

$(OUTDIR)\NETRELAYBSS2.obj: src\bss\NETRELAYBSS2.CPP src\NETSTAGE.H src\RACEWIRE.H src\RACESYNC.H Makefile
	cl.exe $(CFLAGS) src\bss\NETRELAYBSS2.CPP

$(OUTDIR)\COURSEBSS.obj: src\bss\COURSEBSS.CPP src\MENU.H src\ASSETTAB.H src\RENDERREC.H src\RENDERVIEW.H Makefile
	cl.exe $(CFLAGS) src\bss\COURSEBSS.CPP

$(OUTDIR)\NETSOCKBSS.obj: src\bss\NETSOCKBSS.CPP src\NETSESSION.H src\NETXMIT.H src\ROSTERUI.H Makefile
	cl.exe $(CFLAGS) src\bss\NETSOCKBSS.CPP

$(OUTDIR)\NETSOCKBSS2.obj: src\bss\NETSOCKBSS2.CPP src\NETSESSION.H src\NETXMIT.H src\ROSTERUI.H Makefile
	cl.exe $(CFLAGS) src\bss\NETSOCKBSS2.CPP

$(OUTDIR)\RACELOADBSS.obj: src\bss\RACELOADBSS.CPP src\RACEWIRE.H src\RACEFADE.H src\RACEINPUT.H src\RACERCONTROL.H src\TAPICALL.H src\MENUINPUT.H src\TILENODE.H src\HUDDRAW.H src\PHONEBOOK.H src\LOBBY.H Makefile
	cl.exe $(CFLAGS) src\bss\RACELOADBSS.CPP

$(OUTDIR)\ASSETPATHBSS.obj: src\bss\ASSETPATHBSS.CPP Makefile
	cl.exe $(CFLAGS) src\bss\ASSETPATHBSS.CPP

$(OUTDIR)\MESSAGEBSS.obj: src\bss\MESSAGEBSS.CPP src\PHONEBOOK.H src\LOBBY.H Makefile
	cl.exe $(CFLAGS) src\bss\MESSAGEBSS.CPP

$(OUTDIR)\SKINBLITBSS.obj: src\bss\SKINBLITBSS.CPP src\SKINBLIT.H src\POOLEDALLOC.H src\RENDERREC.H src\RESULT.H src\DYNFRAME.H Makefile
	cl.exe $(CFLAGS) src\bss\SKINBLITBSS.CPP

$(OUTDIR)\RESTROOMBSS.obj: src\bss\RESTROOMBSS.CPP src\RESTROOM.H src\PHONEBOOK.H src\RESULT.H src\JUKEBOX.H src\LOBBY.H src\UIRENDER.H src\MUSICMSG.H src\GRAPHICSUI.H src\VIDEO.H src\SAVEGAME.H src\SCREENFLOW.H Makefile
	cl.exe $(CFLAGS) src\bss\RESTROOMBSS.CPP

$(OUTDIR)\HUDBSS.obj: src\bss\HUDBSS.CPP src\RESTROOM.H src\PHONEBOOK.H src\RESULT.H src\JUKEBOX.H src\LOBBY.H src\UIRENDER.H src\MUSICMSG.H src\GRAPHICSUI.H src\VIDEO.H src\HUDDRAW.H src\HUDSTATE.H src\MENU.H src\SAVEGAME.H src\NETSESSION.H Makefile
	cl.exe $(CFLAGS) src\bss\HUDBSS.CPP

$(OUTDIR)\COURSETREEBSS.obj: src\bss\COURSETREEBSS.CPP src\DISPLIST.H src\TRACKREC.H Makefile
	cl.exe $(CFLAGS) src\bss\COURSETREEBSS.CPP

$(OUTDIR)\GAMEFREEBSS.obj: src\bss\GAMEFREEBSS.CPP src\MENU.H src\SAVEGAME.H src\RENDERDD.H src\UIRENDER.H src\RACEFADE.H Makefile
	cl.exe $(CFLAGS) src\bss\GAMEFREEBSS.CPP

$(OUTDIR)\DDINITBSS.obj: src\bss\DDINITBSS.CPP src\MENUINPUT.H src\RENDERDD.H Makefile
	cl.exe $(CFLAGS) src\bss\DDINITBSS.CPP

$(OUTDIR)\MAFBSS.obj: src\bss\MAFBSS.CPP src\MAFSTREAM.H src\DYNFRAME.H src\POOLEDALLOC.H src\ANIMREC.H src\RENDERNODE.H src\MAFREQ.H src\TRACKREC.H src\RENDERREC.H Makefile
	cl.exe $(CFLAGS) src\bss\MAFBSS.CPP

$(OUTDIR)\MAFBSS2.obj: src\bss\MAFBSS2.CPP src\MAFSTREAM.H src\DYNFRAME.H src\POOLEDALLOC.H src\ANIMREC.H src\RENDERNODE.H src\MAFREQ.H src\TRACKREC.H src\RENDERREC.H Makefile
	cl.exe $(CFLAGS) src\bss\MAFBSS2.CPP

$(OUTDIR)\MAFBSS3.obj: src\bss\MAFBSS3.CPP src\MAFSTREAM.H src\DYNFRAME.H src\POOLEDALLOC.H src\ANIMREC.H src\RENDERNODE.H src\MAFREQ.H src\TRACKREC.H src\RENDERREC.H Makefile
	cl.exe $(CFLAGS) src\bss\MAFBSS3.CPP

$(OUTDIR)\HUDDRAWBSS.obj: src\bss\HUDDRAWBSS.CPP src\UIRENDER.H src\HUDDRAW.H src\OBJPOOL.H Makefile
	cl.exe $(CFLAGS) src\bss\HUDDRAWBSS.CPP

$(OUTDIR)\RACEINPUTBSS.obj: src\bss\RACEINPUTBSS.CPP src\RACEINPUT.H Makefile
	cl.exe $(CFLAGS) src\bss\RACEINPUTBSS.CPP

$(OUTDIR)\DISPCELBSS.obj: src\bss\DISPCELBSS.CPP src\RENDERREC.H src\RENDERPOOL.H src\POOLNODE.H src\DYNFRAME.H Makefile
	cl.exe $(CFLAGS) src\bss\DISPCELBSS.CPP

$(OUTDIR)\TRACKGRAPHBSS.obj: src\bss\TRACKGRAPHBSS.CPP src\TILEFORK.H src\TILECORE.H Makefile
	cl.exe $(CFLAGS) src\bss\TRACKGRAPHBSS.CPP

$(OUTDIR)\TILEBUILDCOMMON.obj: src\common\TILEBUILDCOMMON.C src\TILECORE.H src\TILEFORK.H src\TILEGEOM.H src\MAFSTREAM.H src\TILEBUILD.H Makefile
	cl.exe $(CFLAGS) src\common\TILEBUILDCOMMON.C

$(OUTDIR)\SEGRINGCOMMON.obj: src\common\SEGRINGCOMMON.C src\TILEBUILD.H Makefile
	cl.exe $(CFLAGS) src\common\SEGRINGCOMMON.C

$(OUTDIR)\TILEBUILDCOMMON2.obj: src\common\TILEBUILDCOMMON2.C src\TRAFFICCONTROL.H src\TILEBUILD.H Makefile
	cl.exe $(CFLAGS) src\common\TILEBUILDCOMMON2.C

$(OUTDIR)\TILEBUILDCOMMON3.obj: src\common\TILEBUILDCOMMON3.C src\TILECORE.H src\TILEFORK.H src\TILEGEOM.H src\MAFSTREAM.H src\TRAFFICCONTROL.H src\RACEWIRE.H src\TILENODE.H src\RENDERREC.H src\TRAFFICBUILD.H src\CAMERAFRAME.H Makefile
	cl.exe $(CFLAGS) src\common\TILEBUILDCOMMON3.C

$(OUTDIR)\REJOINEDGECOMMON.obj: src\common\REJOINEDGECOMMON.C src\OBJPOOL.H src\RENDERREC.H src\RENDERPOOL.H src\POOLNODE.H src\DYNFRAME.H Makefile
	cl.exe $(CFLAGS) src\common\REJOINEDGECOMMON.C

$(OUTDIR)\DISPCELCOMMON.obj: src\common\DISPCELCOMMON.C src\RENDERREC.H src\RENDERPOOL.H src\POOLNODE.H src\DYNFRAME.H Makefile
	cl.exe $(CFLAGS) src\common\DISPCELCOMMON.C

$(OUTDIR)\DRIVECTRLCOMMON.obj: src\common\DRIVECTRLCOMMON.C src\RENDERREC.H src\RENDERPOOL.H src\POOLNODE.H src\DYNFRAME.H src\RACEINPUT.H Makefile
	cl.exe $(CFLAGS) src\common\DRIVECTRLCOMMON.C

$(OUTDIR)\TRAFFICCOMMON.obj: src\common\TRAFFICCOMMON.C src\RACEWIRE.H src\OBJPOOL.H src\TRAFFICART.H src\TRAFFICCONTROL.H src\ACTORNET.H src\LIGHTBUILD.H src\GAMEEVENT.H src\TRAFFICBUILD.H src\TRAFFICVIEW.H src\NEARBYNET.H Makefile
	cl.exe $(CFLAGS) src\common\TRAFFICCOMMON.C

$(OUTDIR)\TRAFFICCOMMON2.obj: src\common\TRAFFICCOMMON2.C src\RACEWIRE.H src\OBJPOOL.H src\TRAFFICART.H src\TRAFFICCONTROL.H src\ACTORNET.H src\LIGHTBUILD.H src\GAMEEVENT.H src\TRAFFICBUILD.H src\TRAFFICVIEW.H src\NEARBYNET.H Makefile
	cl.exe $(CFLAGS) src\common\TRAFFICCOMMON2.C

$(OUTDIR)\TRAFFICCOMMON3.obj: src\common\TRAFFICCOMMON3.C src\RACEWIRE.H src\OBJPOOL.H src\TRAFFICART.H src\TRAFFICCONTROL.H src\ACTORNET.H src\LIGHTBUILD.H src\GAMEEVENT.H src\TRAFFICBUILD.H src\TRAFFICVIEW.H src\NEARBYNET.H Makefile
	cl.exe $(CFLAGS) src\common\TRAFFICCOMMON3.C

$(OUTDIR)\TRAFFICCOMMON4.obj: src\common\TRAFFICCOMMON4.C src\RACEWIRE.H src\OBJPOOL.H src\TRAFFICART.H src\TRAFFICCONTROL.H src\ACTORNET.H src\LIGHTBUILD.H src\GAMEEVENT.H src\TRAFFICBUILD.H src\TRAFFICVIEW.H src\NEARBYNET.H Makefile
	cl.exe $(CFLAGS) src\common\TRAFFICCOMMON4.C

$(OUTDIR)\TRAFFICCOMMON5.obj: src\common\TRAFFICCOMMON5.C src\RACEWIRE.H src\OBJPOOL.H src\TRAFFICART.H src\TRAFFICCONTROL.H src\ACTORNET.H src\LIGHTBUILD.H src\GAMEEVENT.H src\TRAFFICBUILD.H src\TRAFFICVIEW.H src\NEARBYNET.H Makefile
	cl.exe $(CFLAGS) src\common\TRAFFICCOMMON5.C


$(OUTDIR)\POLYFILLCOMMON.obj: src\common\POLYFILLCOMMON.C src\POLYGON.H Makefile
	cl.exe $(CFLAGS) src\common\POLYFILLCOMMON.C

$(OUTDIR)\AIDRIVECOMMON.obj: src\common\AIDRIVECOMMON.C src\POLYGON.H src\RENDERDD.H src\UIRENDER.H src\RACEFADE.H src\RACEWIRE.H src\RACERFLOW.H src\NETXMIT.H src\BIKEIMPACT.H src\ATTACKANIM.H src\SAVEGAME.H src\RACERSPEC.H src\RACERMOUNT.H src\GAMEEVENT.H src\ANIMCHAN.H src\TRAFFICVIEW.H src\CAMERAFRAME.H src\AISTEER.H Makefile
	cl.exe $(CFLAGS) src\common\AIDRIVECOMMON.C

$(OUTDIR)\GAMETICKCOMMON.obj: src\common\GAMETICKCOMMON.C src\CAMERAFRAME.H src\RACEINIT.H src\TILEBUILD.H Makefile
	cl.exe $(CFLAGS) src\common\GAMETICKCOMMON.C

$(OUTDIR)\MAFCOMMON.obj: src\common\MAFCOMMON.C src\CAMERAFRAME.H src\RACEINIT.H src\TILEBUILD.H src\MAFSTREAM.H src\DYNFRAME.H src\POOLEDALLOC.H src\ANIMREC.H src\RENDERNODE.H src\MAFREQ.H src\TRACKREC.H src\RENDERREC.H Makefile
	cl.exe $(CFLAGS) src\common\MAFCOMMON.C

$(OUTDIR)\GAMECONFIGCOMMON.obj: src\common\GAMECONFIGCOMMON.C src\MENUINPUT.H src\RENDERDD.H Makefile
	cl.exe $(CFLAGS) src\common\GAMECONFIGCOMMON.C

$(OUTDIR)\FRAMEPUBLISHCOMMON.obj: src\common\FRAMEPUBLISHCOMMON.C src\MENUINPUT.H src\RENDERDD.H src\NETSESSION.H src\SESSIONMSG.H src\MENU.H src\SAVEGAME.H Makefile
	cl.exe $(CFLAGS) src\common\FRAMEPUBLISHCOMMON.C

$(OUTDIR)\BIKEMOVECOMMON.obj: src\common\BIKEMOVECOMMON.C src\MENU.H src\SAVEGAME.H src\RACEWIRE.H src\RACEFADE.H src\RACEINPUT.H src\RACERCONTROL.H src\TAPICALL.H src\MENUINPUT.H src\TILENODE.H src\HUDDRAW.H Makefile
	cl.exe $(CFLAGS) src\common\BIKEMOVECOMMON.C

$(OUTDIR)\HUDCOMMON.obj: src\common\HUDCOMMON.C src\TRAFFICART.H src\MENU.H src\TRAFFICBUILD.H src\TRAFFICVIEW.H src\RECORDS.H Makefile
	cl.exe $(CFLAGS) src\common\HUDCOMMON.C

$(OUTDIR)\CARANIMCOMMON.obj: src\common\CARANIMCOMMON.C src\TRAFFICART.H src\MENU.H src\TRAFFICBUILD.H src\TRAFFICVIEW.H src\RECORDS.H Makefile
	cl.exe $(CFLAGS) src\common\CARANIMCOMMON.C

$(OUTDIR)\RACERVISCOMMON.obj: src\common\RACERVISCOMMON.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON.C

$(OUTDIR)\RACERVISCOMMON2.obj: src\common\RACERVISCOMMON2.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON2.C

$(OUTDIR)\RACERVISCOMMON3.obj: src\common\RACERVISCOMMON3.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON3.C

$(OUTDIR)\RACERVISCOMMON4.obj: src\common\RACERVISCOMMON4.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON4.C

$(OUTDIR)\RACERVISCOMMON5.obj: src\common\RACERVISCOMMON5.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON5.C

$(OUTDIR)\RACERVISCOMMON6.obj: src\common\RACERVISCOMMON6.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON6.C

$(OUTDIR)\RACERVISCOMMON7.obj: src\common\RACERVISCOMMON7.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON7.C

$(OUTDIR)\RACERVISCOMMON8.obj: src\common\RACERVISCOMMON8.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON8.C

$(OUTDIR)\RACERVISCOMMON9.obj: src\common\RACERVISCOMMON9.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON9.C

$(OUTDIR)\RACERVISCOMMON10.obj: src\common\RACERVISCOMMON10.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON10.C

$(OUTDIR)\RACERVISCOMMON11.obj: src\common\RACERVISCOMMON11.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON11.C

$(OUTDIR)\RACERVISCOMMON12.obj: src\common\RACERVISCOMMON12.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON12.C

$(OUTDIR)\RACERVISCOMMON13.obj: src\common\RACERVISCOMMON13.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON13.C

$(OUTDIR)\RACERVISCOMMON14.obj: src\common\RACERVISCOMMON14.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON14.C

$(OUTDIR)\RACERVISCOMMON15.obj: src\common\RACERVISCOMMON15.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON15.C

$(OUTDIR)\RACERVISCOMMON16.obj: src\common\RACERVISCOMMON16.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON16.C

$(OUTDIR)\RACERVISCOMMON17.obj: src\common\RACERVISCOMMON17.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON17.C

$(OUTDIR)\RACERVISCOMMON18.obj: src\common\RACERVISCOMMON18.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON18.C

$(OUTDIR)\RACERVISCOMMON19.obj: src\common\RACERVISCOMMON19.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON19.C

$(OUTDIR)\RACERVISCOMMON20.obj: src\common\RACERVISCOMMON20.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON20.C

$(OUTDIR)\RACERVISCOMMON21.obj: src\common\RACERVISCOMMON21.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON21.C

$(OUTDIR)\RACERVISCOMMON22.obj: src\common\RACERVISCOMMON22.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON22.C

$(OUTDIR)\RACERVISCOMMON23.obj: src\common\RACERVISCOMMON23.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON23.C

$(OUTDIR)\RACERVISCOMMON24.obj: src\common\RACERVISCOMMON24.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON24.C

$(OUTDIR)\RACERVISCOMMON25.obj: src\common\RACERVISCOMMON25.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON25.C

$(OUTDIR)\RACERVISCOMMON26.obj: src\common\RACERVISCOMMON26.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON26.C

$(OUTDIR)\RACERVISCOMMON27.obj: src\common\RACERVISCOMMON27.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON27.C

$(OUTDIR)\RACERVISCOMMON28.obj: src\common\RACERVISCOMMON28.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON28.C

$(OUTDIR)\RACERVISCOMMON29.obj: src\common\RACERVISCOMMON29.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON29.C

$(OUTDIR)\RACERVISCOMMON30.obj: src\common\RACERVISCOMMON30.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON30.C

$(OUTDIR)\RACERVISCOMMON31.obj: src\common\RACERVISCOMMON31.C src\RACERVIS.H src\ANIMLOOK.H src\RACEWIRE.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H src\SCREENFLOW.H src\UIRENDER.H src\RACEFADE.H src\KEYCOMMAND.H src\SPLASH.H Makefile
	cl.exe $(CFLAGS) src\common\RACERVISCOMMON31.C

$(OUTDIR)\LEVELRENDERCOMMON.obj: src\common\LEVELRENDERCOMMON.C src\RENDERVIEW.H src\CAMERAFRAME.H src\CRT.H src\HAZARDANIM.H src\DYNFRAME.H src\ANIMREC.H src\SPRITESTATE.H Makefile
	cl.exe $(CFLAGS) src\common\LEVELRENDERCOMMON.C

$(OUTDIR)\LEVELRENDERCOMMON2.obj: src\common\LEVELRENDERCOMMON2.C src\RENDERVIEW.H src\CAMERAFRAME.H src\CRT.H Makefile
	cl.exe $(CFLAGS) src\common\LEVELRENDERCOMMON2.C

$(OUTDIR)\LEVELRENDERCOMMON3.obj: src\common\LEVELRENDERCOMMON3.C src\RACEWIRE.H src\RACEFADE.H src\RACEINPUT.H src\RACERCONTROL.H src\TAPICALL.H src\MENUINPUT.H src\TILENODE.H src\HUDDRAW.H src\RENDERVIEW.H Makefile
	cl.exe $(CFLAGS) src\common\LEVELRENDERCOMMON3.C

$(OUTDIR)\HUDCOMMON2.obj: src\common\HUDCOMMON2.C src\RACEWIRE.H src\RACEFADE.H src\RACEINPUT.H src\RACERCONTROL.H src\TAPICALL.H src\MENUINPUT.H src\TILENODE.H src\HUDDRAW.H Makefile
	cl.exe $(CFLAGS) src\common\HUDCOMMON2.C

$(OUTDIR)\NETSOCKCOMMON.obj: src\common\NETSOCKCOMMON.C src\NETSESSION.H src\SESSIONMSG.H Makefile
	cl.exe $(CFLAGS) src\common\NETSOCKCOMMON.C

$(OUTDIR)\PEDSTRNCOMMON.obj: src\common\PEDSTRNCOMMON.C src\RACEWIRE.H src\OBJPOOL.H src\TRAFFICART.H src\TRAFFICCONTROL.H src\ACTORNET.H src\LIGHTBUILD.H src\GAMEEVENT.H src\TRAFFICBUILD.H src\TRAFFICVIEW.H src\NEARBYNET.H src\NETSTAGE.H Makefile
	cl.exe $(CFLAGS) src\common\PEDSTRNCOMMON.C

$(OUTDIR)\NETGLOBALSCOMMON.obj: src\common\NETGLOBALSCOMMON.C src\NETSTAGE.H Makefile
	cl.exe $(CFLAGS) src\common\NETGLOBALSCOMMON.C

$(OUTDIR)\NETGLOBALSCOMMON2.obj: src\common\NETGLOBALSCOMMON2.C src\NETSTAGE.H Makefile
	cl.exe $(CFLAGS) src\common\NETGLOBALSCOMMON2.C

$(OUTDIR)\NETGLOBALSCOMMON3.obj: src\common\NETGLOBALSCOMMON3.C src\NETSTAGE.H Makefile
	cl.exe $(CFLAGS) src\common\NETGLOBALSCOMMON3.C

$(OUTDIR)\NETGLOBALSCOMMON4.obj: src\common\NETGLOBALSCOMMON4.C src\NETSTAGE.H Makefile
	cl.exe $(CFLAGS) src\common\NETGLOBALSCOMMON4.C

$(OUTDIR)\NETGLOBALSCOMMON5.obj: src\common\NETGLOBALSCOMMON5.C src\NETSTAGE.H Makefile
	cl.exe $(CFLAGS) src\common\NETGLOBALSCOMMON5.C

$(OUTDIR)\ROADBUCKETCOMMON.obj: src\common\ROADBUCKETCOMMON.C src\ASSETTAB.H src\RENDERREC.H src\RENDERVIEW.H Makefile
	cl.exe $(CFLAGS) src\common\ROADBUCKETCOMMON.C

$(OUTDIR)\ROADBUCKETCOMMON2.obj: src\common\ROADBUCKETCOMMON2.C src\ASSETTAB.H src\RENDERREC.H src\RENDERVIEW.H src\RECORDS.H Makefile
	cl.exe $(CFLAGS) src\common\ROADBUCKETCOMMON2.C

$(OUTDIR)\OBJSCHEDCOMMON.obj: src\common\OBJSCHEDCOMMON.C src\OBJPOOL.H src\RACERFLOW.H src\RACECOLL.H src\CAMERAFRAME.H src\RENDERVIEW.H src\TILENODE.H src\RACETRIPLE.H Makefile
	cl.exe $(CFLAGS) src\common\OBJSCHEDCOMMON.C

$(OUTDIR)\OBJSCHEDCOMMON2.obj: src\common\OBJSCHEDCOMMON2.C src\OBJPOOL.H src\RACERFLOW.H src\RACECOLL.H src\CAMERAFRAME.H src\RENDERVIEW.H src\TILENODE.H src\RACETRIPLE.H Makefile
	cl.exe $(CFLAGS) src\common\OBJSCHEDCOMMON2.C

$(OUTDIR)\OBJSCHEDCOMMON3.obj: src\common\OBJSCHEDCOMMON3.C src\OBJPOOL.H src\RACERFLOW.H src\RACECOLL.H src\CAMERAFRAME.H src\RENDERVIEW.H src\TILENODE.H src\RACETRIPLE.H Makefile
	cl.exe $(CFLAGS) src\common\OBJSCHEDCOMMON3.C

$(OUTDIR)\OBJSCHEDCOMMON4.obj: src\common\OBJSCHEDCOMMON4.C Makefile
	cl.exe $(CFLAGS) src\common\OBJSCHEDCOMMON4.C

$(OUTDIR)\MIDIPLAYCOMMON.obj: src\common\MIDIPLAYCOMMON.C src\SOUND.H Makefile
	cl.exe $(CFLAGS) src\common\MIDIPLAYCOMMON.C

$(OUTDIR)\CAMSCROLLCOMMON.obj: src\common\CAMSCROLLCOMMON.C src\BIKECONTROL.H src\RACESYNC.H src\NETSTATEIN.H src\NETOWN.H src\RACEFORWARD.H src\TRAFFICBUILD.H src\NETPUBLISH.H src\RACEWIRE.H Makefile
	cl.exe $(CFLAGS) src\common\CAMSCROLLCOMMON.C

$(OUTDIR)\NETQUEUEINCOMMON.obj: src\common\NETQUEUEINCOMMON.C src\BIKECONTROL.H src\RACESYNC.H src\NETSTATEIN.H src\NETOWN.H src\RACEFORWARD.H src\TRAFFICBUILD.H src\NETPUBLISH.H src\RACEWIRE.H Makefile
	cl.exe $(CFLAGS) src\common\NETQUEUEINCOMMON.C

$(OUTDIR)\NETQUEUEINCOMMON2.obj: src\common\NETQUEUEINCOMMON2.C src\RACEWIRE.H src\RACERFLOW.H src\NETXMIT.H src\BIKECONTROL.H src\RACESYNC.H src\NETSTATEIN.H src\NETOWN.H src\RACEFORWARD.H src\TRAFFICBUILD.H src\NETPUBLISH.H Makefile
	cl.exe $(CFLAGS) src\common\NETQUEUEINCOMMON2.C

$(OUTDIR)\NETQUEUEINCOMMON3.obj: src\common\NETQUEUEINCOMMON3.C src\RACESYNC.H src\ROSTERUI.H src\TEXTURE.H Makefile
	cl.exe $(CFLAGS) src\common\NETQUEUEINCOMMON3.C

$(OUTDIR)\TEXVIEWCOMMON.obj: src\common\TEXVIEWCOMMON.C src\TEXTURE.H src\RACERSPEC.H src\RENDERVIEW.H src\RENDERNODE.H Makefile
	cl.exe $(CFLAGS) src\common\TEXVIEWCOMMON.C

$(OUTDIR)\RANDTRACKCOMMON.obj: src\common\RANDTRACKCOMMON.C src\RACERSPEC.H src\TILESTREAM.H Makefile
	cl.exe $(CFLAGS) src\common\RANDTRACKCOMMON.C

$(OUTDIR)\HUDCOMMON3.obj: src\common\HUDCOMMON3.C src\RACEWIRE.H src\RACERFLOW.H src\NETXMIT.H src\MUSICMSG.H src\KEYCOMMAND.H src\ACTORNET.H Makefile
	cl.exe $(CFLAGS) src\common\HUDCOMMON3.C

$(OUTDIR)\UNUSED4C802C.obj: src\common\UNUSED4C802C.C Makefile
	cl.exe $(CFLAGS) src\common\UNUSED4C802C.C

$(OUTDIR)\SOUNDCOMMON.obj: src\common\SOUNDCOMMON.C src\SOUNDLOAD.H src\SOUND.H src\STREAMCTL.H Makefile
	cl.exe $(CFLAGS) src\common\SOUNDCOMMON.C

$(OUTDIR)\MUSICTHREADCOMMON.obj: src\common\MUSICTHREADCOMMON.C src\SOUNDLOAD.H src\SOUND.H src\STREAMCTL.H Makefile
	cl.exe $(CFLAGS) src\common\MUSICTHREADCOMMON.C

$(OUTDIR)\UNUSED4C8070.obj: src\common\UNUSED4C8070.C Makefile
	cl.exe $(CFLAGS) src\common\UNUSED4C8070.C

$(OUTDIR)\MUSICSTARTCOMMON.obj: src\common\MUSICSTARTCOMMON.C src\MUSICMSG.H src\MENUINPUT.H Makefile
	cl.exe $(CFLAGS) src\common\MUSICSTARTCOMMON.C

$(OUTDIR)\RACESOUNDCOMMON.obj: src\common\RACESOUNDCOMMON.C src\SOUNDLOAD.H src\SOUND.H src\STREAMCTL.H Makefile
	cl.exe $(CFLAGS) src\common\RACESOUNDCOMMON.C

$(OUTDIR)\RACESOUNDCOMMON2.obj: src\common\RACESOUNDCOMMON2.C src\SOUNDLOAD.H src\SOUND.H src\STREAMCTL.H Makefile
	cl.exe $(CFLAGS) src\common\RACESOUNDCOMMON2.C


$(OUTDIR)\SOUND.obj: src\SOUND.C src\SOUNDLOAD.H src\SOUND.H "$(DXSDK)\include\DSOUND.H" Makefile interventions\SOUND.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\SOUND.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\SOUND.C

$(OUTDIR)\ROADEDGE.obj: src\ROADEDGE.C src\RENDERVIEW.H src\RENDERNODE.H src\CAMERAFRAME.H Makefile interventions\ROADEDGE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\ROADEDGE.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\ROADEDGE.C

$(OUTDIR)\HILLBANDS.obj: src\HILLBANDS.C src\RENDERVIEW.H src\CAMERAFRAME.H Makefile interventions\HILLBANDS.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\HILLBANDS.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\HILLBANDS.C

$(OUTDIR)\LEVELRENDER.obj: src\LEVELRENDER.C src\DEPTHTAB.H src\RENDERVIEW.H src\RENDERREC.H src\CAMERAFRAME.H src\CRT.H Makefile interventions\LEVELRENDER.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\LEVELRENDER.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\LEVELRENDER.C

$(OUTDIR)\ROADSURFACE.obj: src\ROADSURFACE.C src\RENDERVIEW.H src\RENDERNODE.H src\DYNFRAME.H src\CAMERAFRAME.H Makefile interventions\ROADSURFACE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\ROADSURFACE.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\ROADSURFACE.C

$(OUTDIR)\HUD.obj: src\HUD.C src\HUDDRAW.H src\UIRENDER.H src\RENDERDD.H src\HUDSTATE.H src\RACEWIRE.H src\SESSIONROSTER.H Makefile interventions\HUD.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\HUD.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\HUD.C

$(OUTDIR)\HUDDRAW.obj: src\HUDDRAW.C src\UIRENDER.H src\RENDERDD.H src\HUDDRAW.H src\POLYGON.H src\SPRITEQUAD.H src\TEXTURE.H src\SKINBLIT.H src\DYNFRAME.H Makefile interventions\HUDDRAW.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\HUDDRAW.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\HUDDRAW.C

$(OUTDIR)\PLAYERINPUT.obj: src\PLAYERINPUT.C src\RACERFLOW.H src\RACERLIFE.H src\RACERMOUNT.H src\RACERCONTACT.H src\RACERVIS.H src\BIKEIMPACT.H src\AISTEER.H src\ANIMCHAN.H src\GAMEEVENT.H Makefile
	cl.exe $(CFLAGS) src\PLAYERINPUT.C

$(OUTDIR)\RACESTART.obj: src\RACESTART.C src\RACESELECT.H src\NETXMIT.H src\SESSIONROSTER.H src\SCREENFLOW.H src\SCREENSTATE.H src\MENUINPUT.H src\BIKEIMPACT.H src\RACEWIRE.H src\RACEFADE.H Makefile
	cl.exe $(CFLAGS) -Isrc src\RACESTART.C

$(OUTDIR)\SCENEPROJ.obj: src\SCENEPROJ.C src\ANIMREC.H src\HAZARDANIM.H src\ANIMLOOK.H src\ANIMCHAN.H src\RENDERVIEW.H src\CAMERAFRAME.H Makefile interventions\SCENEPROJ.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\SCENEPROJ.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\SCENEPROJ.C

$(OUTDIR)\VIEWANGLE.obj $(OUTDIR)\GAMETICK.obj $(OUTDIR)\TRAFFIC.obj $(OUTDIR)\PEDSTRN.obj: src\CAMERAFRAME.H

$(OUTDIR)\GAMETICK.obj: src\GAMETICK.C src\RACEWIRE.H src\SESSIONROSTER.H src\CAMERAFRAME.H Makefile interventions\GAMETICK.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\GAMETICK.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\GAMETICK.C





$(OUTDIR)\COLLPAIR.obj: src\COLLPAIR.C src\RACECOLL.H src\RACEMOVE.H src\OBJPOOL.H src\RECORDS.H src\RENDERREC.H Makefile interventions\COLLPAIR.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\COLLPAIR.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\COLLPAIR.C


!include jpeg.mak

$(OUTDIR)\RACEPAUSE.obj: src\RACEPAUSE.C src\RACEFADE.H src\SOUND.H src\MIDIPLAY.H Makefile
	cl.exe $(CFLAGS) src\RACEPAUSE.C


$(OUTDIR)\MAF.obj: src\MAF.C src\MAFSTREAM.H src\RENDERREC.H src\RENDERVIEW.H Makefile interventions\MAF.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\MAF.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\MAF.C

$(OUTDIR)\ROADSIDESPRITE.obj: src\ROADSIDESPRITE.C src\RENDERREC.H src\RENDERVIEW.H src\RENDERNODE.H Makefile
	cl.exe $(CFLAGS) src\ROADSIDESPRITE.C

# MIDI selection, streams, parser, AWE banks and native song tables.
$(OUTDIR)\MIDIMUSIC.obj: src\MIDIMUSIC.C src\MIDI.H src\MIDIPLAY.H src\MIDIASSET.H src\ASSETFILE.H src\SOUND.H src\MIXERUI.H src\SAVEGAME.H src\MENUINPUT.H src\PHONEFMT.H Makefile interventions\MIDIMUSIC.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\MIDIMUSIC.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\MIDIMUSIC.C


$(OUTDIR)\RACESOUND.obj: src\RACESOUND.C src\STREAMCTL.H src\SOUND.H src\RECORDS.H src\CAMERAFRAME.H src\GAMEEVENT.H src\MIDIASSET.H src\MIDIPLAY.H src\SOUNDLOAD.H src\MIXERUI.H src\SAVEGAME.H src\MENU.H src\RACERSPEC.H Makefile interventions\RACESOUND.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\RACESOUND.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\RACESOUND.C


$(OUTDIR)\RACEINPUT.obj: src\RACEINPUT.C src\RACEINPUT.H Makefile
	cl.exe $(CFLAGS) src\RACEINPUT.C

$(OUTDIR)\RACEFADE.obj: src\RACEFADE.C src\RACEFADE.H Makefile
	cl.exe $(CFLAGS) src\RACEFADE.C


$(OUTDIR)\POOL.obj: src\POOL.C src\POOLEDALLOC.H src\TILESTREAM.H Makefile interventions\POOL.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\POOL.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\POOL.C

$(OUTDIR)\CHEATS.obj: src\CHEATS.C src\KEYCOMMAND.H src\RACEWIRE.H src\RECORDS.H src\SESSIONROSTER.H src\ACTORNET.H src\RACESELECT.H Makefile interventions\CHEATS.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\CHEATS.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\CHEATS.C



$(OUTDIR)\PEDSTRN.obj: src\PEDSTRN.C src\TRAFFICVIEW.H src\SPRITEQUAD.H src\HAZARDANIM.H src\ANIMLOOK.H src\ANIMCHAN.H src\RACERFLOW.H src\RACERCONTROL.H src\RACEWIRE.H src\OBJPOOL.H src\TRAFFICCONTROL.H src\RACEMOVE.H src\GAMEEVENT.H Makefile interventions\PEDSTRN.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\PEDSTRN.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\PEDSTRN.C


$(OUTDIR)\BIKEMOVE.obj: src\BIKEMOVE.C src\RACERFLOW.H src\RACERLIFE.H src\RACERCONTROL.H src\BIKECONTROL.H src\AISTEER.H src\RACEMOVE.H src\RACERMOUNT.H src\RACERCONTACT.H src\RACERVIS.H src\RACEINIT.H src\RACESYNC.H src\ACTORNET.H src\BIKEIMPACT.H src\RACEWIRE.H src\SESSIONROSTER.H src\RECORDS.H src\DAMAGEPACKET.H src\ATTACKANIM.H src\SAVEGAME.H src\MENU.H src\RACERSPEC.H src\NETSTATEIN.H src\NETPUBLISH.H src\GAMEEVENT.H src\ANIMCHAN.H src\TRAFFICVIEW.H src\SPRITEQUAD.H src\RENDERREC.H src\CAMERAFRAME.H src\PENDINGCOP.H src\TRAFFICCONTROL.H src\ACTORPACK.H src\OBJPOOL.H src\TILENODE.H src\BIKEBOX.H src\TILECORE.H src\SPECDATA.H Makefile interventions\BIKEMOVE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\BIKEMOVE.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\BIKEMOVE.C


$(OUTDIR)\RACERVIS.obj: src\RACERVIS.C src\ANIMREC.H src\RACERVIS.H src\RACEWIRE.H src\SESSIONROSTER.H src\ANIMLOOK.H src\ANIMCHAN.H src\TRAFFICVIEW.H src\SPRITEQUAD.H src\RACERCONTROL.H src\SKINBLIT.H src\ANIMIDS.H src\TRAFFICART.H Makefile interventions\RACERVIS.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\RACERVIS.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\RACERVIS.C

$(AI_STEER_OBJS): src\AISTEER.H src\RACERCONTROL.H src\RACEWIRE.H src\SESSIONROSTER.H Makefile


$(OUTDIR)\TRAFFICLIGHT.obj: src\TRAFFICLIGHT.C src\LIGHTBUILD.H src\TRAFFICCONTROL.H src\OBJPOOL.H src\EVENTREC.H src\RECORDS.H src\RENDERREC.H src\TRAFFICVIEW.H src\SPRITEQUAD.H src\ACTORNET.H src\ACTORPACK.H Makefile interventions\TRAFFICLIGHT.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\TRAFFICLIGHT.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\TRAFFICLIGHT.C

$(OUTDIR)\AISTATE.obj: src\AISTATE.C src\BIKEIMPACT.H src\RACEWIRE.H src\SESSIONROSTER.H src\RECORDS.H src\DAMAGEPACKET.H src\ATTACKANIM.H src\SAVEGAME.H src\MENU.H src\RACERSPEC.H src\RACERMOUNT.H src\BIKECONTROL.H src\NETSTATEIN.H src\NETPUBLISH.H src\GAMEEVENT.H src\ANIMCHAN.H src\RACERFLOW.H src\TRAFFICVIEW.H src\SPRITEQUAD.H src\RENDERREC.H src\CAMERAFRAME.H src\AISTEER.H src\RACERCONTROL.H src\TRAFFICCONTROL.H Makefile interventions\AISTATE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\AISTATE.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\AISTATE.C

$(BIKE_IMPACT_OBJS): src\BIKEIMPACT.H src\RACEWIRE.H src\SESSIONROSTER.H Makefile

$(OUTDIR)\BIKEDAMAGE.obj: src\BIKEDAMAGE.C src\ANIMCHAN.H src\RACERCONTACT.H src\BIKEIMPACT.H src\RACEMOVE.H src\GAMEEVENT.H src\BIKECONTROL.H src\NETSTATEIN.H src\RACERCONTROL.H src\BIKEBOX.H Makefile interventions\BIKEDAMAGE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\BIKEDAMAGE.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\BIKEDAMAGE.C


$(OUTDIR)\BIKEPHYSICS.obj: src\BIKEPHYSICS.C src\TRAFFICVIEW.H src\TRAFFICCONTROL.H src\BIKEIMPACT.H src\GAMEEVENT.H src\RENDERREC.H src\RACERCONTROL.H src\NETSTATEIN.H src\SPRITEQUAD.H src\RACERFLOW.H src\RACEMOVE.H src\RACEWIRE.H src\SESSIONROSTER.H src\ANIMCHAN.H src\ANIMLOOK.H src\ANIMREC.H Makefile interventions\BIKEPHYSICS.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\BIKEPHYSICS.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\BIKEPHYSICS.C

$(RACER_MOTION_OBJS): src\RACEMOVE.H src\RACEWIRE.H src\SESSIONROSTER.H Makefile

$(TRAFFIC_MOTION_OBJS): src\TRAFFICCONTROL.H Makefile

$(TRAFFIC_VIEW_OBJS): src\TRAFFICVIEW.H src\SPRITEQUAD.H src\ANIMLOOK.H src\GAMEEVENT.H src\RACEWIRE.H src\SESSIONROSTER.H Makefile

$(OUTDIR)\VIEWANGLE.obj: src\VIEWANGLE.C Makefile
	cl.exe $(CFLAGS) src\VIEWANGLE.C

$(ACTOR_NET_OBJS): src\ACTORNET.H src\ACTORPACK.H src\GAMEEVENT.H src\OBJPOOL.H src\RACEWIRE.H src\SESSIONROSTER.H Makefile

$(OUTDIR)\ACTORNET.obj: src\ACTORNET.C Makefile
	cl.exe $(CFLAGS) src\ACTORNET.C


$(OUTDIR)\RACEREPLICATION.obj: src\RACEREPLICATION.C src\RACEWIRE.H src\SESSIONROSTER.H src\NETOWN.H src\NETPUBLISH.H src\RACERFLOW.H src\NETSTAGE.H src\TILENODE.H src\RENDERREC.H src\AISTEER.H src\RACERCONTROL.H src\BIKEIMPACT.H src\BIKECONTROL.H src\DAMAGEPACKET.H src\NETSTATEIN.H src\ANIMCHAN.H src\RACESYNC.H src\ACTORPACK.H src\NEARBYNET.H src\RACEFORWARD.H src\TRAFFICBUILD.H src\RACEINPUTPKT.H src\RACEINIT.H Makefile interventions\RACEREPLICATION.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\RACEREPLICATION.C
	cl.exe $(CFLAGS:-Zi=-Zd) -Isrc $(OUTDIR)\overlay\src\RACEREPLICATION.C



$(RACE_FORWARD_OBJS): src\RACEFORWARD.H src\RACEWIRE.H src\SESSIONROSTER.H Makefile

$(SPRITE_QUAD_OBJS): src\SPRITEQUAD.H Makefile

$(OUTDIR)\FIXMATH.obj: src\FIXMATH.C src\BIKECONTROL.H src\SPRITEQUAD.H src\TRAFFICVIEW.H src\TILEGEOM.H src\SINTAB.H Makefile
	cl.exe $(CFLAGS) src\FIXMATH.C

$(TRAFFIC_CONTROL_OBJS): src\TRAFFICCONTROL.H Makefile

$(TILE_STREAM_OBJS): src\TILESTREAM.H Makefile

$(DISPLAY_OBJS): src\DISPLIST.H Makefile

$(OUTDIR)\COURSETREE.obj: src\COURSETREE.C src\DISPLIST.H src\TILENODE.H src\RENDERREC.H src\EVENTREC.H src\LANEREC.H Makefile interventions\COURSETREE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\COURSETREE.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\COURSETREE.C

$(ANIMATION_OBJS): src\ANIMLOOK.H src\ANIMCHAN.H src\TRAFFICART.H Makefile

$(OUTDIR)\ANIMLOOK.obj: src\ANIMLOOK.C interventions\ANIMLOOK.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\ANIMLOOK.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\ANIMLOOK.C

$(OUTDIR)\CARANIM.obj: src\CARANIM.C src\RACESELECT.H src\MENU.H src\TRAFFICBUILD.H src\ACTORNET.H src\OBJPOOL.H src\ACTORPACK.H src\TRAFFICVIEW.H src\SPRITEQUAD.H src\RECORDS.H Makefile interventions\CARANIM.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\CARANIM.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\CARANIM.C

$(SCREEN_OBJS): src\MENU.H src\MENUINPUT.H src\SCREENSTATE.H src\SCREENFLOW.H Makefile


$(OUTDIR)\MENUSCREENS.obj: src\MENUSCREENS.C src\INPUT.H src\FRONTEND.H src\LOBBY.H src\SAVEGAME.H src\RESULT.H src\RACERSPEC.H src\SCREENFLOW.H src\MENUINPUT.H src\SCREENSTATE.H src\MENU.H src\RACESELECT.H src\RACEINIT.H src\UIRENDER.H src\RENDERDD.H src\RECORDS.H src\RIDERSTATUS.H src\TAPIDIAL.H src\NETSESSION.H src\CHATSTATE.H src\RACEFADE.H src\KEYCOMMAND.H src\SPLASH.H src\MUSICMSG.H Makefile interventions\MENUSCREENS.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\MENUSCREENS.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\MENUSCREENS.C

$(OUTDIR)\LOCLIB.obj: src\LOCLIB.C src\MENU.H src\MENUINPUT.H src\SCREENSTATE.H src\SCREENFLOW.H Makefile interventions\LOCLIB.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\LOCLIB.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\LOCLIB.C

$(OUTDIR)\RACENAME.obj: src\RACENAME.C src\MENU.H src\MENUINPUT.H src\SCREENSTATE.H src\SCREENFLOW.H src\HUDSTATE.H src\RACEWIRE.H src\SESSIONROSTER.H Makefile
	cl.exe $(CFLAGS) src\RACENAME.C

$(MENU_INPUT_OBJS): src\MENUINPUT.H src\MENU.H src\CHATSTATE.H Makefile

$(OUTDIR)\TEXTINPUT.obj: src\TEXTINPUT.C Makefile
	cl.exe $(CFLAGS) -Isrc src\TEXTINPUT.C




$(OUTDIR)\TEXSPAN.obj: src\TEXSPAN.C src\TEXTURE.H src\POLYGON.H Makefile
	cl.exe $(CFLAGS) src\TEXSPAN.C

$(OUTDIR)\TEXVIEW.obj: src\TEXVIEW.C src\TEXTURE.H src\TEXTAB.H src\POLYGON.H Makefile interventions\TEXVIEW.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\TEXVIEW.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\TEXVIEW.C


$(OUTDIR)\SKINBLIT.obj: src\SKINBLIT.C src\SKINBLIT.H src\SKINTAB.H Makefile interventions\SKINBLIT.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\SKINBLIT.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\SKINBLIT.C



$(OUTDIR)\NETSOCK.obj: src\NETSOCK.C src\NETSESSION.H src\NETXMIT.H src\SESSIONROSTER.H src\ROSTERUI.H Makefile interventions\NETSOCK.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\NETSOCK.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\NETSOCK.C

$(OUTDIR)\MESSAGE.obj: src\MESSAGE.C Makefile interventions\MESSAGE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\MESSAGE.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\MESSAGE.C

$(OUTDIR)\ROSTERUI.obj: src\ROSTERUI.C src\ROSTERUI.H src\NETSESSION.H Makefile interventions\ROSTERUI.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\ROSTERUI.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\ROSTERUI.C







$(OUTDIR)\SESSION.obj: src\SESSION.C src\NETSESSION.H src\MENU.H src\LOBBY.H src\ROSTERUI.H src\CHATSTATE.H src\SCREENFLOW.H src\MENUINPUT.H src\FRONTEND.H src\SAVEGAME.H src\RACEWIRE.H src\SESSIONROSTER.H src\RACERFLOW.H src\UIRENDER.H src\RACEFORWARD.H src\SCREENSTATE.H src\RESULT.H src\NETOWN.H src\RACERLIFE.H src\RACEINIT.H Makefile interventions\SESSION.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\SESSION.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\SESSION.C








# Full variable debug information fuses CalculateSendOffset's final load/add.
# Keep line records here; this unit defines no data requiring its own type records.
$(OUTDIR)\NETACK.obj: src\NETACK.C src\NETFRAME.H src\NETXMIT.H src\SESSIONROSTER.H src\SERIAL.H src\NETSESSION.H Makefile interventions\NETACK.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\NETACK.C
	cl.exe $(CFLAGS:-Zi=-Zd) -Isrc $(OUTDIR)\overlay\src\NETACK.C


$(OUTDIR)\NETHANDSHAKE.obj: src\NETHANDSHAKE.C src\NETSESSION.H src\HELLOFRAME.H src\NETXMIT.H src\SESSIONROSTER.H src\NETFRAME.H Makefile
	cl.exe $(CFLAGS) src\NETHANDSHAKE.C









$(OUTDIR)\NETSEND.obj: src\NETSEND.CPP src\NETSESSION.H src\NETXMIT.H src\SESSIONROSTER.H src\SERIAL.H src\NETFRAME.H Makefile
	cl.exe $(CFLAGS) -Isrc src\NETSEND.CPP






# One native-order input owner retains the controls, maps, presets and labels.
$(OUTDIR)\INPUT.obj: src\INPUT.C src\INPUT.H src\MENU.H src\KEYMAP.H Makefile
	cl.exe $(CFLAGS) src\INPUT.C


$(OUTDIR)\SCREENIMAGE.obj: src\SCREENIMAGE.C src\MENUINPUT.H src\MENU.H src\CHATSTATE.H src\SCREENSTATE.H src\SCREENFLOW.H src\UIRENDER.H src\RENDERDD.H src\SCRATCH.H src\jpeg\jconfig.h src\jpeg\jmorecfg.h src\jpeg\jpeglib.h src\HUDDRAW.H src\RACEFADE.H Makefile interventions\SCREENIMAGE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\SCREENIMAGE.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\SCREENIMAGE.C














$(OUTDIR)\BIKERLOAD.obj: src\BIKERLOAD.C src\DYNFRAME.H src\POOLEDALLOC.H src\MIPIMAGE.H Makefile interventions\BIKERLOAD.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\BIKERLOAD.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\BIKERLOAD.C

$(OUTDIR)\CAMSCROLL.obj: src\CAMSCROLL.C src\RACEWIRE.H src\SESSIONROSTER.H src\RACEMOVE.H src\TILEFORK.H src\TILESTREAM.H Makefile interventions\CAMSCROLL.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\CAMSCROLL.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\CAMSCROLL.C

$(OUTDIR)\COURSE.obj: src\COURSE.C src\RACESELECT.H src\ASSETTAB.H src\RENDERREC.H src\RENDERVIEW.H Makefile interventions\COURSE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\COURSE.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\COURSE.C

$(OUTDIR)\RACERS.obj: src\RACERS.C src\RACESELECT.H src\RECORDS.H src\ANIMCHAN.H src\ASSETTAB.H src\OBJPOOL.H src\RACEWIRE.H src\SESSIONROSTER.H src\RACEINIT.H src\RENDERREC.H src\SAVEGAME.H src\MENU.H src\RACERFLOW.H src\RACERLIFE.H src\RACERCONTACT.H src\RACERVIS.H src\AISTEER.H src\RACERCONTROL.H src\OPPONENTDATA.H Makefile interventions\RACERS.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\RACERS.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\RACERS.C

$(OUTDIR)\OBJLIST.obj: src\OBJLIST.C src\OBJPOOL.H Makefile
	cl.exe $(CFLAGS) -Isrc src\OBJLIST.C

$(OUTDIR)\OBJSCHED.obj: src\OBJSCHED.C src\RACERFLOW.H src\RACEWIRE.H src\SESSIONROSTER.H src\RECORDS.H src\OBJPOOL.H src\RACECOLL.H src\CAMERAFRAME.H src\RENDERVIEW.H src\RENDERREC.H Makefile interventions\OBJSCHED.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\OBJSCHED.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\OBJSCHED.C


$(OUTDIR)\MUSICTHREAD.obj: src\MUSICTHREAD.C src\MUSICMSG.H "$(DXSDK)\include\DSOUND.H" Makefile interventions\MUSICTHREAD.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\MUSICTHREAD.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\MUSICTHREAD.C

$(OUTDIR)\RIVALAI.obj: src\RIVALAI.C src\SAVEGAME.H Makefile interventions\RIVALAI.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\RIVALAI.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\RIVALAI.C


$(OUTDIR)\RACEOWNERS.obj: src\RACEOWNERS.C src\RACEWIRE.H src\SESSIONROSTER.H src\RACEINIT.H src\RACERLIFE.H src\NETOWN.H src\AISTEER.H src\RACERCONTROL.H src\RACESYNC.H src\TRAFFICCONTROL.H src\PENDINGCOP.H src\RACERFLOW.H src\DAMAGEPACKET.H src\NETSTATEIN.H src\ANIMCHAN.H src\NETSESSION.H src\SAVEGAME.H src\TILECORE.H src\INPUT.H src\BIKEIMPACT.H src\BIKECONTROL.H src\NETSTAGE.H src\RACEFORWARD.H src\RACEINPUTPKT.H Makefile interventions\RACEOWNERS.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\RACEOWNERS.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\RACEOWNERS.C


$(OUTDIR)\RACELOAD.obj: src\RACELOAD.C src\RACEWIRE.H src\SESSIONROSTER.H src\RACEFADE.H src\RACEINPUT.H src\RACERCONTROL.H src\TAPICALL.H src\MENUINPUT.H src\TILENODE.H src\HUDDRAW.H Makefile interventions\RACELOAD.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\RACELOAD.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\RACELOAD.C

$(OUTDIR)\OBJQUERY.obj: src\OBJQUERY.C src\TRAFFICCONTROL.H src\RECORDS.H src\RENDERREC.H src\TILEGEOM.H Makefile interventions\OBJQUERY.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\OBJQUERY.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\OBJQUERY.C

$(OUTDIR)\TRAFFIC.obj: src\TRAFFIC.C src\RACEWIRE.H src\SESSIONROSTER.H src\OBJPOOL.H src\TRAFFICART.H src\ANIMLOOK.H src\ANIMCHAN.H src\TRAFFICCONTROL.H src\ACTORNET.H src\ACTORPACK.H src\LIGHTBUILD.H src\EVENTREC.H src\GAMEEVENT.H src\TRAFFICBUILD.H src\TRAFFICVIEW.H src\SPRITEQUAD.H src\NEARBYNET.H Makefile interventions\TRAFFIC.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\TRAFFIC.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\TRAFFIC.C

$(OUTDIR)\AWEMAN.lib: src\AWEMAN.DEF Makefile
	lib.exe -nologo -machine:ix86 -def:src\AWEMAN.DEF -out:$(OUTDIR)\AWEMAN.lib

# Link 3.00 faults with @response input; an inline batch also avoids NMAKE's direct-command limit.
# One line holding every object overflows some cmd.exe implementations (Wine's), so the LINK variable,
# which link.exe reads ahead of its command line, carries the first objects.
# JPEG.lib is not linked: it is a prerequisite so that the default build makes it for test_jpeg.
# The link's order: objects holding game functions by their first retail address, JPEG included, and objects
# holding only data by where retail keeps that data.
# CODESTART precedes game code; GAMETICK ends with page touching; CODEEND precedes PKWARE.
# MIXERUI's fixed tables precede its pooled strings, recovering 0x00463030..0x0046340f.
# CHEATS retains the encoded sequences, gang strings, nitro/name tables and
# dispatch records at 0x00463460..0x004636eb, with all nine functions in native order.
# GAMEFREE holds ReadVideoSettings without its mixer/chat readers; they link with their
# own code neighbors instead of pulling the later settings function forward.
# BIKEMOVE's cop spawner follows its rejoin and world-edge functions. RACEOWNERS'
# release/announcement tail follows its snapshots; CAMSCROLL starts with the fork-command reset.
# RACEFADE ends with the racer index. jutils owns the four JPEG helpers;
# SAVELOAD starts with the checksum before its two file-I/O functions.
# MENUSCREENS keeps RestroomGoHome after the dialog-cursor helpers; RESTROOM keeps the
# save-dialog and popup callbacks in native order.
# MENUSCREENS' bike-title lookup precedes its dialog code, and its IsRaceActive follows
# its SetControlFont; SESSION keeps the roster-name lookup between its text and
# registry helpers.
# Its 0x40-byte dialog dispatcher follows the gate at 0x0042fc00, not
# HandleDialogCommand @ 0x00423200 ahead of the window/JPEG block.
# NETSEND's transmit code begins at 0x0043b6e0; RACEREPLICATION's dirty-state code ends with
# HandleRacerIdByte @ 0x0043c7d0. Its frame publisher keeps ApplyRacerDamage @ 0x0043cbb0
# between its two position consumers.
# RACEREPLICATION's pace and input senders precede its command taker at
# 0x00440340/0x004403a0, outside RACEOWNERS and SESSION's early roster gates,
# without changing their bodies.
# NETHANDSHAKE's hello-frame helpers belong at 0x0043c380/0x0043c3e0 after
# ROADSURFACE, not after NETSEND's timer code. RACEREPLICATION's rider-distance stub follows its
# damage sender at 0x0043ca90, not the ready-flag setter. It keeps the handover
# setter/getter/publisher at 0x0043c960..0x0043c980 and the rider pass before its slot
# helper at 0x0043e0e0.
# RACERS' four native template records follow RACERS's pool pointers,
# without pulling the player-input function forward from 0x00434660.
# Its rider-stat table follows the final template at 0x00463c78; its 0x400-byte shared
# image is not owned by the later SwitchScreen code. RACERS' identity map
# follows it at 0x00464078, ahead of its AI start grids.
# IMPLODE is the final initialized game-data owner; DCL.lib supplies the
# decoder tables next, keeping their shared data block intact.
# widths and race-loop state remain displaced, but keep their existing contiguous
# block before the polygon clipper's data, not after the tile pool. HUDDRAW owns its mask and first
# corner map again; the resulting native alignment recovers the late lookup tables
# and VERSIONSTR without adding storage or changing the earlier native data runs.
# MENUSCREENS keeps the existing results controls ahead of its Schmooze/result state
# rather than after it, and owns the current-screen storage; GAMEFREE holds
# the cursor byte. MENUSCREENS' pooled Badloc literal replaces LOCLIB's named
# copy, preserving the native JPEG/locale boundary after the menu-data recovery.
# The per-subsystem lists above carry header dependencies.
# NETACK's event prefix ends at ExpandAckSequence @ 0x004010e0; ExpandReceiveSequence
# follows at 0x00401120, then its packet code. The NETLAYERBSS objects hold all of
# its storage.
# TAPISESSION's answer setup follows its line initialization and setters at 0x00410a40. Later in TAPISESSION
# the three dialog helpers precede the phonebook getter @ 0x00411c50 and
# NetworkDialogProc @ 0x00411c60.
# The data-only telephony/phonebook objects retain all storage.
# TAPISESSION's flags, phonebook layout and text follow its state block, so the readers'
# TAPI diagnostic names and modem command follow in code order, and TAPIKEY's TAPI
# key follows NetworkDialogProc's Answer literal; TAPIKEY's line-device and phone-number literals sit at retail.
# Its phonebook code begins at 0x00412e00, and the Redial literal follows those literals;
# the unit ends with PhonebookDialogProc @ 0x00413700 and PopulateCountryList @ 0x004139e0.
# COLLPAIR's scan @ 0x004368f0 precedes ResolveCollision @ 0x00436a40 and the roadside/hazard
# handlers at 0x004373f0.
# NITRO's boost code begins at 0x0040b0e0 after its lean integrator; BIKEPHYSICS' simulation
# begins at 0x0043a580 after its vertical step. AISTATE retains the nitro tuning image.
# BIKEMOVE's dispatch table precedes RIVALAI's speed percentages and attack
# lookups. Their native 0x004659b0..0x00465a24 image leaves
# the following nitro/run-length tables in place without moving any code.
# BIKEMOVE's pace deadline follows the cop-name index at retail. BIKEMOVE names
# retail's zero word at 0x004659a8, so the rider animation map, racer spec
# template and dispatch table reach retail while RIVALAI's table stays at
# 0x004659b0. MUSICTHREAD's 128-entry curve starts at 0x004636f0, so its mixer
# flag, other flags and strings sit at retail. With the zero word at 0x00475364,
# RACERS' pointers, templates and rider-stat table follow them at retail.
# BIKEMOVE owns both complete live records.
# The six-point arch outline and ROADEDGE's portal segment share ROADSIDESPRITE with
# ROADSIDESPRITE's run lengths, so DECOMPRESS's literals end where retail keeps
# alignment before INPUT's controls, bindings and all six maps. TAPI's independent
# words return to TAPISESSION's state and flags; its text follows the phonebook image.
# Existing state storage replaces the former inter-map allocations. The two
# inlined roster errors remove excess alignment. All functions keep their order.
# INPUT retains the presets, named Controls registry value and all eight labels
# in the same allocation; DAT_00466610 remains outside the final map.
# VIEWWIDTH's view words follow INPUT at retail. RENDERLIST follows VIEWWIDTH and
# holds the quad helpers, render-list code and race-loop/sentinel allocation;
# its three DWORDs precede its pooled biker paths at their native addresses.
# FONTNAMES follows LOCLIB: retail keeps the font file names and the quick-chat
# value name after LOCLIB's font-error literals, which cl 10 would emit after a
# block of LOCLIB's own, so LOCLIB's locale data ends with its header format.
# SESSION, the chat and lobby unit, holds the whole block from the lobby
# words to the modem tick word at retail; its newline and hello-frame literals
# then follow the block as retail's first two. RACEOWNERS defines both cop
# flags, which follow SESSION's message format at retail in the
# slot the lobby words left; BIKEMOVE's first word is the zero word
# DAT_004642d0.
# SERIAL owns the serial unit's whole initialized image, so its strings, tables
# and CRC table follow CAMSCROLL's fork command index in retail order. BIKEPHYSICS's rough-steering table and
# the image word after it follow its surface tables at retail.
# MENUSCREENS keeps screen/result data ahead of the character-picker debug formats;
# its dialog-drawing glyph and marker literals then sit ahead of the pooled formats.
# The traffic-light data and the menu tables follow retail's order: TRAFFICLIGHT's
# kind flags, set template and own light template, the
# track lengths and MENUSCREENS's prices, cash, controls, screen descriptors and
# Schmooze/result state. MENUSCREENS owns that whole eight-byte-aligned block,
# starting with the splash scroll step and track lengths at retail.
# SCREENIMAGE's pixel-format flag follows HILLBANDS ahead of its own literals, so
# its result, screen and scene art paths and screenshot literals sit at retail.
# TRAFFICLIGHT's light pools, pole shape and lamp slots follow SCREENIMAGE at
# retail, ahead of the kind flags. TAPIKEY pools the
# seven registry value names after Redial; SOUND and POOL own their words ahead of
# their literals, RSRC the archive list, RACEFADE the racer index and
# RACESTART the mini-dash byte ahead of its horizon table, so everything from the
# names through the table, RACESTART's function literals, ROSTERUI's geometry
# and first value names sits at retail. TEXVIEW's 8-aligned reciprocal
# table sits four bytes early, so RACENAME and HILLBANDS follow at retail. These
# units' own placements remain unresolved, and none claims its gap's identity.
LINK_OBJS_A = $(OUTDIR)\CODESTART.obj $(OUTDIR)\NETACK.obj $(OUTDIR)\MIXERUI.obj $(OUTDIR)\VIDEO.obj $(OUTDIR)\KEYSEQUENCES.obj $(OUTDIR)\CHEATS.obj $(OUTDIR)\MUSICTHREAD.obj $(OUTDIR)\BIKEDAMAGE.obj $(OUTDIR)\RACERS.obj $(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\RIVALAI.obj $(OUTDIR)\AISTATE.obj $(OUTDIR)\ANIMLOOK.obj $(OUTDIR)\ROADSIDESPRITE.obj $(OUTDIR)\ROADEDGE.obj $(OUTDIR)\DECOMPRESS.obj $(OUTDIR)\INPUT.obj $(OUTDIR)\VIEWWIDTH.obj $(OUTDIR)\RENDERLIST.obj $(OUTDIR)\TAPISESSION.obj $(OUTDIR)\TAPIKEY.obj $(OUTDIR)\VIEWANGLE.obj $(OUTDIR)\SOUND.obj $(OUTDIR)\POOL.obj $(OUTDIR)\RSRC.obj $(OUTDIR)\TEXTINPUT.obj $(OUTDIR)\RACEFADE.obj $(OUTDIR)\RACESTART.obj $(OUTDIR)\ROSTERUI.obj $(OUTDIR)\TEXVIEW.obj $(OUTDIR)\TEXSPAN.obj $(OUTDIR)\RACENAME.obj $(OUTDIR)\HILLBANDS.obj $(OUTDIR)\SCREENIMAGE.obj $(OUTDIR)\TRAFFICLIGHT.obj $(OUTDIR)\MENUSCREENS.obj $(OUTDIR)\jcomapi.obj $(OUTDIR)\jdapimin.obj $(OUTDIR)\jdapistd.obj $(OUTDIR)\jdatasrc.obj $(OUTDIR)\jdcoefct.obj $(OUTDIR)\jdcolor.obj $(OUTDIR)\jddctmgr.obj $(OUTDIR)\jdhuff.obj $(OUTDIR)\jdinput.obj $(OUTDIR)\jdmainct.obj $(OUTDIR)\jdmarker.obj $(OUTDIR)\jdmaster.obj $(OUTDIR)\jdmerge.obj $(OUTDIR)\jdpostct.obj $(OUTDIR)\jdsample.obj $(OUTDIR)\jerror.obj $(OUTDIR)\jidctflt.obj $(OUTDIR)\jidctfst.obj $(OUTDIR)\jidctint.obj $(OUTDIR)\jidctred.obj $(OUTDIR)\jmemmgr.obj $(OUTDIR)\jmemnobs.obj $(OUTDIR)\jquant1.obj $(OUTDIR)\jquant2.obj $(OUTDIR)\jutils.obj $(OUTDIR)\SAVELOAD.obj $(OUTDIR)\LOCLIB.obj $(OUTDIR)\FONTNAMES.obj $(OUTDIR)\SESSION.obj $(OUTDIR)\RACEOWNERS.obj $(OUTDIR)\CAMSCROLL.obj $(OUTDIR)\BIKERLOAD.obj $(OUTDIR)\SERIAL.obj $(OUTDIR)\SERIALIO.obj $(OUTDIR)\SERCREATE.obj $(OUTDIR)\SERDIRECTCREATE.obj $(OUTDIR)\SERCLOSE.obj $(OUTDIR)\MIDIMUSIC.obj $(OUTDIR)\PLAYERINPUT.obj $(OUTDIR)\RACESOUND.obj $(OUTDIR)\COLLPAIR.obj $(OUTDIR)\OBJSCHED.obj $(OUTDIR)\OBJLIST.obj $(OUTDIR)\BIKEPHYSICS.obj $(OUTDIR)\NETSEND.obj $(OUTDIR)\ROADSURFACE.obj $(OUTDIR)\NETHANDSHAKE.obj $(OUTDIR)\RACEREPLICATION.obj
# TILESTATE holds the initialized tile/fork block, then the tile-stream code in retail order: the path and
# scenery procedures straddle the hazard placement @ 0x004520d0, and the shoulder getter @ 0x00452b00
# follows shoulder creation.
# The ring setup @ 0x00454240 follows, then its tile-seam pair @ 0x004546d0 and ReconcileForkProfiles
# @ 0x00454890; the placement template ahead of TILESTATE's code serves the setup.
# PEDSTRN's crossing queries begin at 0x004414a0 after its actor update; TILESTATE's strip seek begins at
# 0x00453ae0 after its strip advance. PEDSTRN and TILESTATE's strip channels retain their data.
# COURSETABLES precedes COURSE; COURSE's named Global array precedes its own
# directory and extension literals at retail, ahead of NETSOCK's five
# words, its broadcast and IPX format literals, RACELOAD's font names and
# ASSETPATH's rooted format.
# GAMEFREE's application state ends with the intro latch, text DLL path and configuration
# image, all in retail order before WinMain's dot
# word, so the dot word and the pooled names from GAMEFREE's splash through its window classes
# occupy 0x004754d0..0x004755e7, ahead of CDPATH's root template, MAF's loader
# thread id and request-ring state at 0x004755e8..0x0047561b.
# MAF opens with its two lock helpers.
# Late data follows TRAFFIC, FIXMATH (trig and log tables), RACEINPUT,
# DISPCEL (ready byte) and TILESTATE, preserving 0x00475760..0x00476ceb.
LINK_OBJS_B = $(OUTDIR)\PEDSTRN.obj $(OUTDIR)\ACTORNET.obj $(OUTDIR)\RANDOM.obj $(OUTDIR)\COURSETABLES.obj $(OUTDIR)\COURSE.obj $(OUTDIR)\NETSOCK.obj $(OUTDIR)\RACELOAD.obj $(OUTDIR)\ERRORMSG.obj $(OUTDIR)\RACEPAUSE.obj $(OUTDIR)\ASSETPATH.obj $(OUTDIR)\MESSAGE.obj $(OUTDIR)\SKINBLIT.obj $(OUTDIR)\LEVELRENDER.obj $(OUTDIR)\RESTROOM.obj $(OUTDIR)\RACERVIS.obj $(OUTDIR)\CARANIM.obj $(OUTDIR)\HUD.obj $(OUTDIR)\COURSETREE.obj $(OUTDIR)\GAMEFREE.obj $(OUTDIR)\CDPATH.obj $(OUTDIR)\OBJQUERY.obj $(OUTDIR)\MAF.obj $(OUTDIR)\GAMETICK.obj $(OUTDIR)\SCENEPROJ.obj $(OUTDIR)\HUDDRAW.obj $(OUTDIR)\DIALOGS.res $(OUTDIR)\TRAFFIC.obj $(OUTDIR)\FIXMATH.obj $(OUTDIR)\RACEINPUT.obj $(OUTDIR)\DISPCEL.obj $(OUTDIR)\TILESTATE.obj $(OUTDIR)\CODEEND.obj $(OUTDIR)\VERSIONSTR.obj $(OUTDIR)\IMPLODE.obj $(BSS_OBJS) $(COMMON_OBJS) $(MODEM_OBJS)

# Two links of the same objects. ROADRASH.EXE ships: like retail it has no debug record. debug\ROADRASH.EXE
# is its debug twin, linked only for the PDB that reccmp and the symbol tools read. The twin's debug directory
# leads its .rdata, so the twin's .rdata contents, and the fixups that point at them, sit later than the
# shipping exe's; never read the twin's PDB against ROADRASH.EXE. tests\test_plain_link.py checks the pair.
LINK_INPUTS = $(LINKER_FILES) $(MODEM_OBJS) $(RACE_LITERAL_OBJS) $(COMMON_OBJS) $(OBJS) $(SESSION_OBJS) $(POLYGON_OBJS) $(TEXTURE_OBJS) $(MENU_INPUT_OBJS) $(SCREEN_OBJS) $(ANIMATION_OBJS) $(DISPLAY_OBJS) $(TILE_STREAM_OBJS) $(TRAFFIC_CONTROL_OBJS) $(SPRITE_QUAD_OBJS) $(RACE_FORWARD_OBJS) $(RACE_OWNER_OBJS) $(ACTOR_NET_OBJS) $(TRAFFIC_VIEW_OBJS) $(TRAFFIC_MOTION_OBJS) $(RACER_MOTION_OBJS) $(BIKE_IMPACT_OBJS) $(AI_STEER_OBJS) $(ROOT_SUPPORT_OBJS) $(FRAME_OBJS) $(RESTROOM_OBJS) $(JPEG_LINK_OBJS) $(OUTDIR)\JPEG.lib $(OUTDIR)\DCL.lib $(OUTDIR)\AWEMAN.lib "$(DXSDK)\lib\DSOUND.LIB" Makefile

$(OUTDIR)\ROADRASH.EXE: $(LINK_INPUTS)
	cmd.exe /c <<$(OUTDIR)\link.bat
@set "PATH=%CD%\$(OUTDIR)\linkbin;%PATH%"
@set LINK=$(LINK_OBJS_A)
@link.exe $(LFLAGS) $(CRT_PULL) -OUT:$@ $(LINK_OBJS_B) $(LIBS)
<<

$(OUTDIR)\debug\ROADRASH.EXE: $(LINK_INPUTS)
	cmd.exe /c <<$(OUTDIR)\debug\link.bat
@set "PATH=%CD%\$(OUTDIR)\linkbin;%PATH%"
@set LINK=$(LINK_OBJS_A)
@link.exe $(LFLAGS) $(DEBUG_LFLAGS) $(CRT_PULL) -OUT:$@ $(LINK_OBJS_B) $(LIBS)
<<

# All objects depend on Makefile: CFLAGS lives here, and without this a flag
# change recompiles nothing and you measure the previous build's codegen while
# believing you changed it. That mistake cost a bogus measurement once already.






$(OUTDIR)\DISPCEL.obj: src\DISPCEL.C src\RENDERREC.H src\RENDERPOOL.H src\POOLNODE.H Makefile interventions\DISPCEL.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\DISPCEL.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\DISPCEL.C





$(OUTDIR)\RENDERLIST.obj: src\RENDERLIST.C src\TEXTURE.H src\RENDERPOOL.H src\RENDERREC.H src\SESSIONROSTER.H src\DYNFRAME.H src\POOLEDALLOC.H src\POOLNODE.H Makefile
	cl.exe $(CFLAGS) src\RENDERLIST.C













$(OUTDIR)\ASSETPATH.obj: src\ASSETPATH.C Makefile
	cl.exe $(CFLAGS) src\ASSETPATH.C





$(OUTDIR)\RANDOM.obj: src\RANDOM.C src\MENU.H Makefile
	cl.exe $(CFLAGS) src\RANDOM.C





$(OUTDIR)\ERRORMSG.obj: src\ERRORMSG.C Makefile
	cl.exe $(CFLAGS) src\ERRORMSG.C



$(OUTDIR)\GAMEFREE.obj: src\GAMEFREE.C src\MENUINPUT.H src\RENDERDD.H src\PHONEFMT.H src\UIRENDER.H src\RACEFADE.H src\RACESYNC.H src\CHATSTATE.H Makefile interventions\GAMEFREE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\GAMEFREE.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\GAMEFREE.C




# Preserve LoadIndexedArchive's separate load/OR/store at the ownership-bit update.
$(OUTDIR)\RSRC.obj: src\RSRC.C src\ARCHIVE.H src\POOLEDALLOC.H Makefile interventions\RSRC.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\RSRC.C
	cl.exe $(CFLAGS:-Zi=-Zd) -Isrc $(OUTDIR)\overlay\src\RSRC.C



$(OUTDIR)\DECOMPRESS.obj: src\DECOMPRESS.C src\DECODECTX.H src\INPUT.H src\MENU.H Makefile interventions\DECOMPRESS.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\DECOMPRESS.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\DECOMPRESS.C






$(OUTDIR)\CDPATH.obj: src\CDPATH.C Makefile
	cl.exe $(CFLAGS) src\CDPATH.C







$(OUTDIR)\SERIAL.obj: src\SERIAL.CPP src\SERIAL.H src\NETFRAME.H src\NETXMIT.H src\SESSIONROSTER.H Makefile
	cl.exe $(CFLAGS) src\SERIAL.CPP

$(OUTDIR)\SERIALIO.obj: src\SERIALIO.CPP src\SERIAL.H src\NETFRAME.H src\NETXMIT.H src\SESSIONROSTER.H Makefile
	cl.exe $(CFLAGS) src\SERIALIO.CPP


$(OUTDIR)\TAPISESSION.obj: src\TAPISESSION.C src\TAPIDIAL.H src\TAPICALL.H src\TAPIUI.H src\PHONEFMT.H src\PHONEBOOK.H src\TAPIQUERY.H Makefile interventions\TAPISESSION.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\TAPISESSION.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\TAPISESSION.C



$(OUTDIR)\SERCREATE.obj: src\SERCREATE.CPP src\SERIAL.H src\NETXMIT.H src\SESSIONROSTER.H Makefile
	cl.exe $(CFLAGS) -GX src\SERCREATE.CPP

$(OUTDIR)\SERDIRECTCREATE.obj: src\SERDIRECTCREATE.CPP src\SERIAL.H Makefile interventions\SERDIRECTCREATE.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\SERDIRECTCREATE.CPP
	cl.exe $(CFLAGS) -Isrc -GX $(OUTDIR)\overlay\src\SERDIRECTCREATE.CPP



$(OUTDIR)\SERIALMODEM.obj: src\SERIALMODEM.CPP src\SERIAL.H Makefile
	cl.exe $(CFLAGS) src\SERIALMODEM.CPP

$(OUTDIR)\MODEMTICK.obj: src\common\MODEMTICK.C Makefile
	cl.exe $(CFLAGS) src\common\MODEMTICK.C

$(OUTDIR)\SERCLOSE.obj: src\SERCLOSE.CPP Makefile
	cl.exe $(CFLAGS) src\SERCLOSE.CPP







# IMPLODE.C and HUFFMAN.C use the PKWARE library's Visual C++ 2.0 compiler
# (cl 9.00), not the game's compiler. The reconstructed encoder matches the
# secondary DCL image and preserves the current retail data owner; its counted
# DIR32 inputs contribute to LINK's relocation reservation before reference pruning.
# -X drops the MSVC 4.0 INCLUDE path. Keep the verified -O2/-G3 context; the
# compiler's headers under -MT are part of the declaration count. -Z7 keeps debug
# records in each object, so cl 9.00 never opens the game's program database.
# VC2 passes the path to each compiler pass unquoted. Relative pass names work
# even when both the toolchain and the checkout live under directories with spaces.
DCL_BIN = $(OUTDIR)\vc2
DCL_TOOLS = $(DCL_BIN)\c1.exe $(DCL_BIN)\c2.exe $(DCL_BIN)\c1.err $(DCL_BIN)\c23.err $(DCL_BIN)\dbi.dll
DCL_CC = call "$(MSVC200)\bin\cl.exe" -B1$(DCL_BIN)\c1.exe -B2$(DCL_BIN)\c2.exe
DCL_CFLAGS = -nologo -c -W3 -O2 -G3 -MT -Z7 -Gy -DWIN32 -D_WINDOWS -X -I"$(MSVC200)\include"

$(DCL_BIN)\c1.exe: "$(MSVC200)\bin\c1.exe"
$(DCL_BIN)\c2.exe: "$(MSVC200)\bin\c2.exe"
$(DCL_BIN)\c1.err: "$(MSVC200)\bin\c1.err"
$(DCL_BIN)\c23.err: "$(MSVC200)\bin\c23.err"
$(DCL_BIN)\dbi.dll: "$(MSVC200)\bin\dbi.dll"
$(DCL_TOOLS):
	@if not exist $(DCL_BIN) mkdir $(DCL_BIN)
	copy /Y "$(MSVC200)\bin\$(@F)" "$@"

$(OUTDIR)\IMPLODE.obj: src\IMPLODE.C Makefile $(DCL_TOOLS)
	$(DCL_CC) $(DCL_CFLAGS) -Fo$(OUTDIR)\ src\IMPLODE.C

$(OUTDIR)\HUFFMAN.obj: src\HUFFMAN.C src\CRCTABLE.H src\HUFFTAB.H Makefile $(DCL_TOOLS)
	$(DCL_CC) $(DCL_CFLAGS) -Fo$(OUTDIR)\ src\HUFFMAN.C

# Keep the unchanged VC2 decoder object in its native third-party library.
# COMDLG32 loads its two thunks before DCL, then the remaining imports.
$(OUTDIR)\DCL.lib: $(OUTDIR)\HUFFMAN.obj Makefile
	lib.exe -nologo -out:$(OUTDIR)\DCL.lib $(OUTDIR)\HUFFMAN.obj




$(OUTDIR)\VIDEO.obj: src\VIDEO.C src\VIDEO.H src\RENDERDD.H src\MUSICMSG.H src\MENUINPUT.H Makefile interventions\VIDEO.json $(OVERLAY)
	$(OVERLAY) $(OVERLAY_FLAGS) src\VIDEO.C
	cl.exe $(CFLAGS) -Isrc $(OUTDIR)\overlay\src\VIDEO.C





$(OUTDIR)\CODESTART.obj: src\CODESTART.C Makefile
	cl.exe $(CFLAGS) src\CODESTART.C

$(OUTDIR)\CODEEND.obj: src\CODEEND.C Makefile
	cl.exe $(CFLAGS) src\CODEEND.C


$(OUTDIR)\KEYSEQUENCES.obj: src\KEYSEQUENCES.C Makefile
	cl.exe $(CFLAGS) src\KEYSEQUENCES.C


# These interfaces also reach consumers through other headers. Keep their
# transitive prerequisites explicit so an incremental build cannot use stale objects.
$(OUTDIR)\COLLPAIR.obj \
$(OUTDIR)\ERRORMSG.obj $(OUTDIR)\FIXMATH.obj $(OUTDIR)\CHEATS.obj \
$(OUTDIR)\MENUSCREENS.obj $(OUTDIR)\MESSAGE.obj $(OUTDIR)\PEDSTRN.obj \
$(OUTDIR)\RACEINPUT.obj $(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\GAMEFREE.obj \
$(OUTDIR)\RESTROOM.obj $(OUTDIR)\ROSTERUI.obj $(OUTDIR)\SAVELOAD.obj \
$(OUTDIR)\TEXTINPUT.obj: src\SESSIONROSTER.H

$(OUTDIR)\CAMSCROLL.obj \
$(OUTDIR)\RACEOWNERS.obj $(OUTDIR)\ERRORMSG.obj $(OUTDIR)\GAMETICK.obj \
$(OUTDIR)\MENUSCREENS.obj $(OUTDIR)\MESSAGE.obj $(OUTDIR)\RACENAME.obj \
$(OUTDIR)\RACERS.obj $(OUTDIR)\GAMEFREE.obj $(OUTDIR)\RESTROOM.obj \
$(OUTDIR)\ROSTERUI.obj $(OUTDIR)\SAVELOAD.obj $(OUTDIR)\SESSION.obj \
$(OUTDIR)\TEXTINPUT.obj: src\NETXMIT.H

$(OUTDIR)\SCREENIMAGE.obj $(OUTDIR)\CAMSCROLL.obj \
$(OUTDIR)\RACEOWNERS.obj $(OUTDIR)\ERRORMSG.obj $(OUTDIR)\GAMEFREE.obj \
$(OUTDIR)\GAMETICK.obj $(OUTDIR)\MESSAGE.obj $(OUTDIR)\MIDIMUSIC.obj \
$(OUTDIR)\NETACK.obj $(OUTDIR)\NETHANDSHAKE.obj $(OUTDIR)\NETSOCK.obj \
$(OUTDIR)\NETSEND.obj $(OUTDIR)\PLAYERINPUT.obj $(OUTDIR)\RACEINPUT.obj $(OUTDIR)\RACELOAD.obj \
$(OUTDIR)\RACEPAUSE.obj $(OUTDIR)\RACESTART.obj $(OUTDIR)\RIVALAI.obj \
$(OUTDIR)\ROSTERUI.obj $(OUTDIR)\SKINBLIT.obj $(OUTDIR)\TAPISESSION.obj \
$(OUTDIR)\VIDEO.obj: src\MENU.H

# Menu dispatch also reaches these clients through FRONTEND.H, LOBBY.H and SCREENFLOW.H.
$(OUTDIR)\ERRORMSG.obj $(OUTDIR)\GAMEFREE.obj $(OUTDIR)\GAMETICK.obj $(OUTDIR)\MENUSCREENS.obj \
$(OUTDIR)\MESSAGE.obj $(OUTDIR)\MIDIMUSIC.obj $(OUTDIR)\RACELOAD.obj $(OUTDIR)\RACEOWNERS.obj \
$(OUTDIR)\RACEPAUSE.obj $(OUTDIR)\RACERS.obj $(OUTDIR)\RACESTART.obj $(OUTDIR)\RESTROOM.obj \
$(OUTDIR)\SCREENIMAGE.obj $(OUTDIR)\SESSION.obj $(OUTDIR)\TAPISESSION.obj $(OUTDIR)\TEXTINPUT.obj \
$(OUTDIR)\VIDEO.obj: src\MENUINPUT.H

# Actor packet receivers also reach common and BSS definition holders.
$(OUTDIR)\ACTORNET.obj $(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\CARANIM.obj $(OUTDIR)\CHEATS.obj \
$(OUTDIR)\GAMETICK.obj $(OUTDIR)\RACEREPLICATION.obj $(OUTDIR)\TRAFFIC.obj $(OUTDIR)\TRAFFICLIGHT.obj \
$(OUTDIR)\NETSTAGEQUEUEBSS2.obj $(OUTDIR)\CAMSCROLLCOMMON.obj $(OUTDIR)\CARANIMCOMMON.obj \
$(OUTDIR)\HUDCOMMON.obj $(OUTDIR)\HUDCOMMON3.obj $(OUTDIR)\NETQUEUEINCOMMON.obj \
$(OUTDIR)\NETQUEUEINCOMMON2.obj $(OUTDIR)\PEDSTRNCOMMON.obj $(OUTDIR)\TILEBUILDCOMMON3.obj \
$(OUTDIR)\TRAFFICCOMMON.obj $(OUTDIR)\TRAFFICCOMMON2.obj $(OUTDIR)\TRAFFICCOMMON3.obj \
$(OUTDIR)\TRAFFICCOMMON4.obj $(OUTDIR)\TRAFFICCOMMON5.obj: src\ACTORNET.H

# Track lookup shares the racer-flow interface with these transitive clients.
$(OUTDIR)\AISTATE.obj $(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\BIKEPHYSICS.obj $(OUTDIR)\OBJSCHED.obj \
$(OUTDIR)\PEDSTRN.obj $(OUTDIR)\PLAYERINPUT.obj $(OUTDIR)\RACEOWNERS.obj $(OUTDIR)\RACEREPLICATION.obj \
$(OUTDIR)\RACERS.obj $(OUTDIR)\SESSION.obj $(OUTDIR)\NETMSGBSS.obj $(OUTDIR)\AIDRIVECOMMON.obj \
$(OUTDIR)\HUDCOMMON3.obj $(OUTDIR)\NETQUEUEINCOMMON2.obj $(OUTDIR)\OBJSCHEDCOMMON.obj \
$(OUTDIR)\OBJSCHEDCOMMON2.obj $(OUTDIR)\OBJSCHEDCOMMON3.obj: src\RACERFLOW.H

$(OUTDIR)\ERRORMSG.obj $(OUTDIR)\GAMETICK.obj $(OUTDIR)\MESSAGE.obj \
$(OUTDIR)\RESTROOM.obj $(OUTDIR)\TEXTINPUT.obj: src\SCREENFLOW.H

# Tile/core declarations also reach the common and BSS definition holders.
$(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\GAMETICK.obj $(OUTDIR)\OBJLIST.obj $(OUTDIR)\RACEOWNERS.obj \
$(OUTDIR)\SESSION.obj $(OUTDIR)\TILESTATE.obj $(OUTDIR)\TRACKGRAPHBSS.obj $(OUTDIR)\GAMETICKCOMMON.obj \
$(OUTDIR)\MAFCOMMON.obj $(OUTDIR)\SEGRINGCOMMON.obj $(OUTDIR)\TILEBUILDCOMMON.obj $(OUTDIR)\TILEBUILDCOMMON2.obj \
$(OUTDIR)\TILEBUILDCOMMON3.obj: src\TILECORE.H

# Course-display declarations reach these direct and transitive clients.
$(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\COURSETREE.obj $(OUTDIR)\GAMETICK.obj $(OUTDIR)\OBJLIST.obj \
$(OUTDIR)\RACEOWNERS.obj $(OUTDIR)\SESSION.obj $(OUTDIR)\TILESTATE.obj $(OUTDIR)\COURSETREEBSS.obj \
$(OUTDIR)\TRACKGRAPHBSS.obj $(OUTDIR)\GAMETICKCOMMON.obj $(OUTDIR)\MAFCOMMON.obj $(OUTDIR)\SEGRINGCOMMON.obj \
$(OUTDIR)\TILEBUILDCOMMON.obj $(OUTDIR)\TILEBUILDCOMMON2.obj $(OUTDIR)\TILEBUILDCOMMON3.obj: src\DISPLIST.H

# Sprite/quad declarations also reach the common definition holders.
$(OUTDIR)\AISTATE.obj $(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\BIKEPHYSICS.obj $(OUTDIR)\CARANIM.obj \
$(OUTDIR)\FIXMATH.obj $(OUTDIR)\HUDDRAW.obj $(OUTDIR)\PEDSTRN.obj $(OUTDIR)\PLAYERINPUT.obj \
$(OUTDIR)\RACERS.obj $(OUTDIR)\RACERVIS.obj $(OUTDIR)\TRAFFIC.obj $(OUTDIR)\TRAFFICLIGHT.obj \
$(OUTDIR)\VIEWANGLE.obj $(OUTDIR)\AIDRIVECOMMON.obj $(OUTDIR)\CARANIMCOMMON.obj $(OUTDIR)\HUDCOMMON.obj \
$(OUTDIR)\PEDSTRNCOMMON.obj $(OUTDIR)\RACERVISCOMMON.obj $(OUTDIR)\RACERVISCOMMON10.obj $(OUTDIR)\RACERVISCOMMON11.obj \
$(OUTDIR)\RACERVISCOMMON12.obj $(OUTDIR)\RACERVISCOMMON13.obj $(OUTDIR)\RACERVISCOMMON14.obj $(OUTDIR)\RACERVISCOMMON15.obj \
$(OUTDIR)\RACERVISCOMMON16.obj $(OUTDIR)\RACERVISCOMMON17.obj $(OUTDIR)\RACERVISCOMMON18.obj $(OUTDIR)\RACERVISCOMMON19.obj \
$(OUTDIR)\RACERVISCOMMON2.obj $(OUTDIR)\RACERVISCOMMON20.obj $(OUTDIR)\RACERVISCOMMON21.obj $(OUTDIR)\RACERVISCOMMON22.obj \
$(OUTDIR)\RACERVISCOMMON23.obj $(OUTDIR)\RACERVISCOMMON24.obj $(OUTDIR)\RACERVISCOMMON25.obj $(OUTDIR)\RACERVISCOMMON26.obj \
$(OUTDIR)\RACERVISCOMMON27.obj $(OUTDIR)\RACERVISCOMMON28.obj $(OUTDIR)\RACERVISCOMMON29.obj $(OUTDIR)\RACERVISCOMMON3.obj \
$(OUTDIR)\RACERVISCOMMON30.obj $(OUTDIR)\RACERVISCOMMON31.obj $(OUTDIR)\RACERVISCOMMON4.obj $(OUTDIR)\RACERVISCOMMON5.obj \
$(OUTDIR)\RACERVISCOMMON6.obj $(OUTDIR)\RACERVISCOMMON7.obj $(OUTDIR)\RACERVISCOMMON8.obj $(OUTDIR)\RACERVISCOMMON9.obj \
$(OUTDIR)\TRAFFICCOMMON.obj $(OUTDIR)\TRAFFICCOMMON2.obj $(OUTDIR)\TRAFFICCOMMON3.obj $(OUTDIR)\TRAFFICCOMMON4.obj \
$(OUTDIR)\TRAFFICCOMMON5.obj: src\SPRITEQUAD.H

# Render-view declarations also reach common and BSS definition holders.
$(OUTDIR)\COURSE.obj $(OUTDIR)\COURSETABLES.obj $(OUTDIR)\HILLBANDS.obj $(OUTDIR)\LEVELRENDER.obj \
$(OUTDIR)\OBJSCHED.obj $(OUTDIR)\ROADEDGE.obj $(OUTDIR)\ROADSIDESPRITE.obj $(OUTDIR)\ROADSURFACE.obj \
$(OUTDIR)\SCENEPROJ.obj $(OUTDIR)\COURSEBSS.obj $(OUTDIR)\RACERSBSS.obj $(OUTDIR)\LEVELRENDERCOMMON.obj \
$(OUTDIR)\LEVELRENDERCOMMON2.obj $(OUTDIR)\LEVELRENDERCOMMON3.obj $(OUTDIR)\OBJSCHEDCOMMON.obj $(OUTDIR)\OBJSCHEDCOMMON2.obj \
$(OUTDIR)\OBJSCHEDCOMMON3.obj $(OUTDIR)\ROADBUCKETCOMMON.obj $(OUTDIR)\ROADBUCKETCOMMON2.obj $(OUTDIR)\TEXVIEWCOMMON.obj: src\RENDERVIEW.H

$(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\RACERS.obj: src\BIKEIMPACT.H

# The shared network interface is also reached through ROSTERUI.H and LOBBY.H.
$(OUTDIR)\CAMSCROLL.obj $(OUTDIR)\ERRORMSG.obj $(OUTDIR)\GAMEFREE.obj $(OUTDIR)\GAMETICK.obj \
$(OUTDIR)\MENUSCREENS.obj $(OUTDIR)\MESSAGE.obj $(OUTDIR)\NETACK.obj $(OUTDIR)\NETHANDSHAKE.obj \
$(OUTDIR)\NETSEND.obj $(OUTDIR)\NETSOCK.obj $(OUTDIR)\RACENAME.obj $(OUTDIR)\RACEOWNERS.obj \
$(OUTDIR)\RACERS.obj $(OUTDIR)\RACESTART.obj $(OUTDIR)\RESTROOM.obj $(OUTDIR)\ROSTERUI.obj \
$(OUTDIR)\SAVELOAD.obj $(OUTDIR)\SESSION.obj $(OUTDIR)\TEXTINPUT.obj: src\NETSESSION.H

# Complete direct and transitive clients of TRAFFICCONTROL.H.
$(OUTDIR)\AISTATE.obj $(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\OBJQUERY.obj $(OUTDIR)\PEDSTRN.obj \
$(OUTDIR)\TRAFFIC.obj $(OUTDIR)\TRAFFICLIGHT.obj $(OUTDIR)\PEDSTRNCOMMON.obj $(OUTDIR)\TILEBUILDCOMMON2.obj \
$(OUTDIR)\TILEBUILDCOMMON3.obj $(OUTDIR)\TRAFFICCOMMON.obj $(OUTDIR)\TRAFFICCOMMON2.obj $(OUTDIR)\TRAFFICCOMMON3.obj \
$(OUTDIR)\TRAFFICCOMMON4.obj $(OUTDIR)\TRAFFICCOMMON5.obj: src\TRAFFICCONTROL.H

# Complete direct and transitive clients of TRAFFICVIEW.H.
$(OUTDIR)\AISTATE.obj $(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\BIKEPHYSICS.obj $(OUTDIR)\CARANIM.obj \
$(OUTDIR)\FIXMATH.obj $(OUTDIR)\PEDSTRN.obj $(OUTDIR)\PLAYERINPUT.obj $(OUTDIR)\RACERS.obj \
$(OUTDIR)\RACERVIS.obj $(OUTDIR)\TRAFFIC.obj $(OUTDIR)\TRAFFICLIGHT.obj $(OUTDIR)\VIEWANGLE.obj \
$(OUTDIR)\AIDRIVECOMMON.obj $(OUTDIR)\CARANIMCOMMON.obj $(OUTDIR)\HUDCOMMON.obj $(OUTDIR)\PEDSTRNCOMMON.obj \
$(OUTDIR)\RACERVISCOMMON.obj $(OUTDIR)\RACERVISCOMMON10.obj $(OUTDIR)\RACERVISCOMMON11.obj $(OUTDIR)\RACERVISCOMMON12.obj \
$(OUTDIR)\RACERVISCOMMON13.obj $(OUTDIR)\RACERVISCOMMON14.obj $(OUTDIR)\RACERVISCOMMON15.obj $(OUTDIR)\RACERVISCOMMON16.obj \
$(OUTDIR)\RACERVISCOMMON17.obj $(OUTDIR)\RACERVISCOMMON18.obj $(OUTDIR)\RACERVISCOMMON19.obj $(OUTDIR)\RACERVISCOMMON2.obj \
$(OUTDIR)\RACERVISCOMMON20.obj $(OUTDIR)\RACERVISCOMMON21.obj $(OUTDIR)\RACERVISCOMMON22.obj $(OUTDIR)\RACERVISCOMMON23.obj \
$(OUTDIR)\RACERVISCOMMON24.obj $(OUTDIR)\RACERVISCOMMON25.obj $(OUTDIR)\RACERVISCOMMON26.obj $(OUTDIR)\RACERVISCOMMON27.obj \
$(OUTDIR)\RACERVISCOMMON28.obj $(OUTDIR)\RACERVISCOMMON29.obj $(OUTDIR)\RACERVISCOMMON3.obj $(OUTDIR)\RACERVISCOMMON30.obj \
$(OUTDIR)\RACERVISCOMMON31.obj $(OUTDIR)\RACERVISCOMMON4.obj $(OUTDIR)\RACERVISCOMMON5.obj $(OUTDIR)\RACERVISCOMMON6.obj \
$(OUTDIR)\RACERVISCOMMON7.obj $(OUTDIR)\RACERVISCOMMON8.obj $(OUTDIR)\RACERVISCOMMON9.obj $(OUTDIR)\TRAFFICCOMMON.obj \
$(OUTDIR)\TRAFFICCOMMON2.obj $(OUTDIR)\TRAFFICCOMMON3.obj $(OUTDIR)\TRAFFICCOMMON4.obj $(OUTDIR)\TRAFFICCOMMON5.obj: src\TRAFFICVIEW.H

# Complete direct and transitive clients of OBJPOOL.H.
$(OUTDIR)\ACTORNET.obj $(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\CARANIM.obj $(OUTDIR)\CHEATS.obj \
$(OUTDIR)\COLLPAIR.obj $(OUTDIR)\GAMETICK.obj $(OUTDIR)\OBJLIST.obj $(OUTDIR)\OBJSCHED.obj \
$(OUTDIR)\PEDSTRN.obj $(OUTDIR)\RACEOWNERS.obj $(OUTDIR)\RACEREPLICATION.obj $(OUTDIR)\RACERS.obj \
$(OUTDIR)\SESSION.obj $(OUTDIR)\TILESTATE.obj $(OUTDIR)\TRAFFIC.obj $(OUTDIR)\TRAFFICLIGHT.obj \
$(OUTDIR)\HUDDRAWBSS.obj $(OUTDIR)\NETSTAGEQUEUEBSS2.obj $(OUTDIR)\OBJSCHEDBSS.obj $(OUTDIR)\RACERSBSS.obj \
$(OUTDIR)\TRACKGRAPHBSS.obj $(OUTDIR)\CAMSCROLLCOMMON.obj $(OUTDIR)\CARANIMCOMMON.obj $(OUTDIR)\GAMETICKCOMMON.obj \
$(OUTDIR)\HUDCOMMON.obj $(OUTDIR)\HUDCOMMON3.obj $(OUTDIR)\MAFCOMMON.obj $(OUTDIR)\NETQUEUEINCOMMON.obj \
$(OUTDIR)\NETQUEUEINCOMMON2.obj $(OUTDIR)\OBJSCHEDCOMMON.obj $(OUTDIR)\OBJSCHEDCOMMON2.obj $(OUTDIR)\OBJSCHEDCOMMON3.obj \
$(OUTDIR)\PEDSTRNCOMMON.obj $(OUTDIR)\REJOINEDGECOMMON.obj $(OUTDIR)\SEGRINGCOMMON.obj $(OUTDIR)\TILEBUILDCOMMON.obj \
$(OUTDIR)\TILEBUILDCOMMON2.obj $(OUTDIR)\TILEBUILDCOMMON3.obj $(OUTDIR)\TRAFFICCOMMON.obj $(OUTDIR)\TRAFFICCOMMON2.obj \
$(OUTDIR)\TRAFFICCOMMON3.obj $(OUTDIR)\TRAFFICCOMMON4.obj $(OUTDIR)\TRAFFICCOMMON5.obj: src\OBJPOOL.H

# Complete direct and transitive clients of RACEMOVE.H.
$(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\BIKEPHYSICS.obj $(OUTDIR)\CAMSCROLL.obj $(OUTDIR)\COLLPAIR.obj \
$(OUTDIR)\PEDSTRN.obj: src\RACEMOVE.H

# Complete direct and transitive clients of BIKECONTROL.H.
$(OUTDIR)\AISTATE.obj $(OUTDIR)\BIKEDAMAGE.obj $(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\FIXMATH.obj \
$(OUTDIR)\PLAYERINPUT.obj $(OUTDIR)\RACEOWNERS.obj $(OUTDIR)\RACEREPLICATION.obj $(OUTDIR)\NETSTAGEQUEUEBSS2.obj \
$(OUTDIR)\AIDRIVECOMMON.obj $(OUTDIR)\CAMSCROLLCOMMON.obj $(OUTDIR)\NETQUEUEINCOMMON.obj $(OUTDIR)\NETQUEUEINCOMMON2.obj: src\BIKECONTROL.H

# Complete direct and transitive clients of RACEFORWARD.H.
$(OUTDIR)\RACEOWNERS.obj $(OUTDIR)\RACEREPLICATION.obj $(OUTDIR)\SESSION.obj $(OUTDIR)\NETDIRTYBSS.obj \
$(OUTDIR)\NETRELAYBSS.obj $(OUTDIR)\NETRELAYBSS2.obj $(OUTDIR)\NETSTAGEQUEUEBSS.obj $(OUTDIR)\NETSTAGEQUEUEBSS2.obj \
$(OUTDIR)\NETSTAGEQUEUEBSS3.obj $(OUTDIR)\NETSTAGEQUEUEBSS4.obj $(OUTDIR)\NETSTAGEQUEUEBSS5.obj $(OUTDIR)\NETSTAGEQUEUEBSS6.obj \
$(OUTDIR)\NETSTAGEQUEUEBSS7.obj $(OUTDIR)\CAMSCROLLCOMMON.obj $(OUTDIR)\NETGLOBALSCOMMON.obj $(OUTDIR)\NETGLOBALSCOMMON2.obj \
$(OUTDIR)\NETGLOBALSCOMMON3.obj $(OUTDIR)\NETGLOBALSCOMMON4.obj $(OUTDIR)\NETGLOBALSCOMMON5.obj $(OUTDIR)\NETQUEUEINCOMMON.obj \
$(OUTDIR)\NETQUEUEINCOMMON2.obj $(OUTDIR)\PEDSTRNCOMMON.obj: src\RACEFORWARD.H

# Complete direct and transitive clients of TILESTREAM.H.
$(OUTDIR)\BIKEMOVE.obj $(OUTDIR)\GAMETICK.obj $(OUTDIR)\LOCLIB.obj $(OUTDIR)\OBJLIST.obj \
$(OUTDIR)\POOL.obj $(OUTDIR)\RACEOWNERS.obj $(OUTDIR)\ROADSIDESPRITE.obj $(OUTDIR)\SESSION.obj \
$(OUTDIR)\TILESTATE.obj $(OUTDIR)\LOCLIBBSS.obj $(OUTDIR)\POOLBSS.obj $(OUTDIR)\TRACKGRAPHBSS.obj \
$(OUTDIR)\GAMETICKCOMMON.obj $(OUTDIR)\MAFCOMMON.obj $(OUTDIR)\RANDTRACKCOMMON.obj $(OUTDIR)\SEGRINGCOMMON.obj \
$(OUTDIR)\TILEBUILDCOMMON.obj $(OUTDIR)\TILEBUILDCOMMON2.obj $(OUTDIR)\TILEBUILDCOMMON3.obj: src\TILESTREAM.H

# Complete direct and transitive clients of TILEGEOM.H.
$(OUTDIR)\FIXMATH.obj $(OUTDIR)\GAMETICK.obj $(OUTDIR)\OBJQUERY.obj $(OUTDIR)\TILESTATE.obj \
$(OUTDIR)\GAMETICKCOMMON.obj $(OUTDIR)\MAFCOMMON.obj $(OUTDIR)\SEGRINGCOMMON.obj $(OUTDIR)\TILEBUILDCOMMON.obj \
$(OUTDIR)\TILEBUILDCOMMON2.obj $(OUTDIR)\TILEBUILDCOMMON3.obj: src\TILEGEOM.H

# Complete direct and transitive clients of VIDEO.H.
$(OUTDIR)\RESTROOM.obj $(OUTDIR)\VIDEO.obj $(OUTDIR)\HUDBSS.obj $(OUTDIR)\NETLAYERBSS6.obj \
$(OUTDIR)\RESTROOMBSS.obj $(OUTDIR)\VIDEOBSS.obj: src\VIDEO.H

# Complete direct and transitive clients of POLYGON.H.
$(OUTDIR)\HUDDRAW.obj $(OUTDIR)\RENDERLIST.obj $(OUTDIR)\TEXSPAN.obj $(OUTDIR)\TEXVIEW.obj \
$(OUTDIR)\RACENAMEBSS.obj $(OUTDIR)\RENDERLISTBSS.obj $(OUTDIR)\TEXVIEWBSS.obj $(OUTDIR)\AIDRIVECOMMON.obj \
$(OUTDIR)\NETQUEUEINCOMMON3.obj $(OUTDIR)\POLYFILLCOMMON.obj $(OUTDIR)\TEXVIEWCOMMON.obj: src\POLYGON.H

# Complete direct and transitive clients of HUDDRAW.H.
$(OUTDIR)\HUD.obj $(OUTDIR)\HUDDRAW.obj $(OUTDIR)\RACELOAD.obj $(OUTDIR)\RACESTART.obj \
$(OUTDIR)\SCREENIMAGE.obj $(OUTDIR)\HUDBSS.obj $(OUTDIR)\HUDDRAWBSS.obj $(OUTDIR)\RACELOADBSS.obj \
$(OUTDIR)\RACESTARTBSS.obj $(OUTDIR)\BIKEMOVECOMMON.obj $(OUTDIR)\HUDCOMMON2.obj $(OUTDIR)\LEVELRENDERCOMMON3.obj: src\HUDDRAW.H

# Complete direct and transitive clients of SKINBLIT.H.
$(OUTDIR)\HUDDRAW.obj $(OUTDIR)\RACERVIS.obj $(OUTDIR)\SKINBLIT.obj $(OUTDIR)\SKINBLITBSS.obj \
$(OUTDIR)\RACERVISCOMMON.obj $(OUTDIR)\RACERVISCOMMON10.obj $(OUTDIR)\RACERVISCOMMON11.obj $(OUTDIR)\RACERVISCOMMON12.obj \
$(OUTDIR)\RACERVISCOMMON13.obj $(OUTDIR)\RACERVISCOMMON14.obj $(OUTDIR)\RACERVISCOMMON15.obj $(OUTDIR)\RACERVISCOMMON16.obj \
$(OUTDIR)\RACERVISCOMMON17.obj $(OUTDIR)\RACERVISCOMMON18.obj $(OUTDIR)\RACERVISCOMMON19.obj $(OUTDIR)\RACERVISCOMMON2.obj \
$(OUTDIR)\RACERVISCOMMON20.obj $(OUTDIR)\RACERVISCOMMON21.obj $(OUTDIR)\RACERVISCOMMON22.obj $(OUTDIR)\RACERVISCOMMON23.obj \
$(OUTDIR)\RACERVISCOMMON24.obj $(OUTDIR)\RACERVISCOMMON25.obj $(OUTDIR)\RACERVISCOMMON26.obj $(OUTDIR)\RACERVISCOMMON27.obj \
$(OUTDIR)\RACERVISCOMMON28.obj $(OUTDIR)\RACERVISCOMMON29.obj $(OUTDIR)\RACERVISCOMMON3.obj $(OUTDIR)\RACERVISCOMMON30.obj \
$(OUTDIR)\RACERVISCOMMON31.obj $(OUTDIR)\RACERVISCOMMON4.obj $(OUTDIR)\RACERVISCOMMON5.obj $(OUTDIR)\RACERVISCOMMON6.obj \
$(OUTDIR)\RACERVISCOMMON7.obj $(OUTDIR)\RACERVISCOMMON8.obj $(OUTDIR)\RACERVISCOMMON9.obj: src\SKINBLIT.H

clean:
	-@if exist $(OUTDIR)\MIXER.res del $(OUTDIR)\MIXER.res
	-@if exist $(OUTDIR)\*.obj del $(OUTDIR)\*.obj
	-@if exist $(OUTDIR)\ROADRASH.EXE del $(OUTDIR)\ROADRASH.EXE
	-@if exist $(OUTDIR)\ROADRASH.pdb del $(OUTDIR)\ROADRASH.pdb
	-@if exist $(OUTDIR)\debug\ROADRASH.EXE del $(OUTDIR)\debug\ROADRASH.EXE
	-@if exist $(OUTDIR)\debug\ROADRASH.pdb del $(OUTDIR)\debug\ROADRASH.pdb
	-@if exist $(OUTDIR)\ROADRASH.ilk del $(OUTDIR)\ROADRASH.ilk
	-@if exist $(OUTDIR)\linkbin\link.exe del $(OUTDIR)\linkbin\link.exe
	-@if exist $(OUTDIR)\linkbin\mspdb40.dll del $(OUTDIR)\linkbin\mspdb40.dll
	-@if exist $(OUTDIR)\linkbin\msvcrt40.dll del $(OUTDIR)\linkbin\msvcrt40.dll
	-@if exist $(DCL_BIN) del /Q $(DCL_TOOLS)
	-@if exist $(OUTDIR)\overlay\src rmdir /s /q $(OUTDIR)\overlay\src
