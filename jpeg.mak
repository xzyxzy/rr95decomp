# IJG 6 is present in the retail image and uses fastcall throughout, including callbacks.
JPEG_OBJS = $(OUTDIR)\jcomapi.obj $(OUTDIR)\jutils.obj $(OUTDIR)\jerror.obj $(OUTDIR)\jmemmgr.obj $(OUTDIR)\jmemnobs.obj $(OUTDIR)\jdapimin.obj $(OUTDIR)\jdapistd.obj $(OUTDIR)\jdtrans.obj $(OUTDIR)\jdatasrc.obj $(OUTDIR)\jdmaster.obj $(OUTDIR)\jdinput.obj $(OUTDIR)\jdmarker.obj $(OUTDIR)\jdhuff.obj $(OUTDIR)\jdphuff.obj $(OUTDIR)\jdmainct.obj $(OUTDIR)\jdcoefct.obj $(OUTDIR)\jdpostct.obj $(OUTDIR)\jddctmgr.obj $(OUTDIR)\jidctfst.obj $(OUTDIR)\jidctflt.obj $(OUTDIR)\jidctint.obj $(OUTDIR)\jidctred.obj $(OUTDIR)\jdsample.obj $(OUTDIR)\jdcolor.obj $(OUTDIR)\jquant1.obj $(OUTDIR)\jquant2.obj $(OUTDIR)\jdmerge.obj
JPEG_PCH_OBJS = $(OUTDIR)\jdapimin.obj $(OUTDIR)\jddctmgr.obj $(OUTDIR)\jdhuff.obj $(OUTDIR)\jdmarker.obj $(OUTDIR)\jdmerge.obj $(OUTDIR)\jdsample.obj

$(JPEG_OBJS): Makefile jpeg.mak src\jpeg\jconfig.h src\jpeg\jmorecfg.h src\jpeg\jpeglib.h src\jpeg\jpegint.h src\jpeg\jerror.h src\jpeg\jinclude.h

{src\jpeg}.c{$(OUTDIR)}.obj:
	cl.exe $(CFLAGS) -Gr $<

# Retail compiled these six decoder units against a header precompiled from another unit.
$(OUTDIR)\jcomapi.obj: src\jpeg\jcomapi.c
	cl.exe $(CFLAGS) -Gr -Yc"jpeglib.h" -Fp$(OUTDIR)\JPEG.pch src\jpeg\jcomapi.c

$(JPEG_PCH_OBJS): $(OUTDIR)\jcomapi.obj

$(OUTDIR)\jdapimin.obj: src\jpeg\jdapimin.c
	cl.exe $(CFLAGS) -Gr -Yu"jpeglib.h" -Fp$(OUTDIR)\JPEG.pch src\jpeg\jdapimin.c

$(OUTDIR)\jddctmgr.obj: src\jpeg\jddctmgr.c
	cl.exe $(CFLAGS) -Gr -Yu"jpeglib.h" -Fp$(OUTDIR)\JPEG.pch src\jpeg\jddctmgr.c

$(OUTDIR)\jdhuff.obj: src\jpeg\jdhuff.c
	cl.exe $(CFLAGS) -Gr -Yu"jpeglib.h" -Fp$(OUTDIR)\JPEG.pch src\jpeg\jdhuff.c

$(OUTDIR)\jdmarker.obj: src\jpeg\jdmarker.c
	cl.exe $(CFLAGS) -Gr -Yu"jpeglib.h" -Fp$(OUTDIR)\JPEG.pch src\jpeg\jdmarker.c

$(OUTDIR)\jdmerge.obj: src\jpeg\jdmerge.c
	cl.exe $(CFLAGS) -Gr -Yu"jpeglib.h" -Fp$(OUTDIR)\JPEG.pch src\jpeg\jdmerge.c

$(OUTDIR)\jdsample.obj: src\jpeg\jdsample.c
	cl.exe $(CFLAGS) -Gr -Yu"jpeglib.h" -Fp$(OUTDIR)\JPEG.pch src\jpeg\jdsample.c

$(OUTDIR)\JPEG.lib: $(JPEG_OBJS)
	lib.exe -nologo -out:$@ $(JPEG_OBJS)
