# Conduit for OS/2 (OpenWatcom wmake). Builds:
#   CondSS.dll   the Doodle's Screen Saver module (copy into <DSSaver home>\Modules\)
#   conduit.exe  standalone PM test launcher
#   replcls.exe, modtest.exe  install/test helpers (guest/)
# Host: Linux (binl64) or OS/2. Needs WATCOM set and $(WATCOM)/binl64 (or binp) on PATH.
# OpenWatcom ships the OS/2 OpenGL headers (h/os2/GL/gl.h, pgl.h) and lib386/os2/opengl.lib.
#   wmake            build all         wmake clean   (clean uses rm: Linux host)
# CONDUIT_SEG: tube tessellation (core/geometry.c, default 16). 12 keeps the software
# renderer quicker on OS/2.

SEG = 12
CORE = ../core
OBJS_CORE = engine.obj geometry.obj scene.obj render_gl11.obj
INC = -i=$(%WATCOM)/h -i=$(%WATCOM)/h/os2
DEFS = -dCONDUIT_SEG=$(SEG)
# IBM's SoftRaster blends wrongly: with GL_SRC_ALPHA/GL_ONE_MINUS_SRC_ALPHA an opaque (alpha 1)
# fragment still adds the colour behind it, so every pipe looks see-through and washed out.
# render_gl11.c sets each item's colour with glColor4f; route that through cd_glColor4f
# (cdview.c), which turns blending on only for alpha < 1 (the fades). core/ is unchanged.
GLFIX = -dglColor4f=cd_glColor4f
CFLAGS = -bt=os2 -bm -5r -fp5 -fpi87 -ox -s -zq -wx

all: CondSS.dll conduit.exe replcls.exe modtest.exe .SYMBOLIC

engine.obj: $(CORE)/engine.c $(CORE)/conduit.h
	wcc386 $(CFLAGS) $(INC) $(DEFS) -bd -fo=$@ $(CORE)/engine.c
geometry.obj: $(CORE)/geometry.c $(CORE)/conduit.h
	wcc386 $(CFLAGS) $(INC) $(DEFS) -bd -fo=$@ $(CORE)/geometry.c
scene.obj: $(CORE)/scene.c $(CORE)/conduit.h
	wcc386 $(CFLAGS) $(INC) $(DEFS) -bd -fo=$@ $(CORE)/scene.c
render_gl11.obj: $(CORE)/render_gl11.c $(CORE)/render_gl11.h $(CORE)/conduit.h makefile
	wcc386 $(CFLAGS) $(INC) $(DEFS) $(GLFIX) -bd -fo=$@ $(CORE)/render_gl11.c

# The DLL objects are built with -bd (DLL runtime); the EXE gets its own copies of cdview.
cdview_d.obj: cdview.c cdview.h
	wcc386 $(CFLAGS) $(INC) $(DEFS) -bd -fo=$@ cdview.c
ssconduit.obj: ssconduit.c cdview.h cdconfig.h vendor/SSModule.h
	wcc386 $(CFLAGS) $(INC) $(DEFS) -bd -fo=$@ ssconduit.c
cdview.obj: cdview.c cdview.h
	wcc386 $(CFLAGS) $(INC) $(DEFS) -fo=$@ cdview.c
conduit_pm.obj: conduit_pm.c cdview.h
	wcc386 $(CFLAGS) $(INC) $(DEFS) -fo=$@ conduit_pm.c
engine_e.obj: $(CORE)/engine.c $(CORE)/conduit.h
	wcc386 $(CFLAGS) $(INC) $(DEFS) -fo=$@ $(CORE)/engine.c
geometry_e.obj: $(CORE)/geometry.c $(CORE)/conduit.h
	wcc386 $(CFLAGS) $(INC) $(DEFS) -fo=$@ $(CORE)/geometry.c
scene_e.obj: $(CORE)/scene.c $(CORE)/conduit.h
	wcc386 $(CFLAGS) $(INC) $(DEFS) -fo=$@ $(CORE)/scene.c
render_gl11_e.obj: $(CORE)/render_gl11.c $(CORE)/render_gl11.h $(CORE)/conduit.h makefile
	wcc386 $(CFLAGS) $(INC) $(DEFS) $(GLFIX) -fo=$@ $(CORE)/render_gl11.c

ssconduit.res: ssconduit.rc cdconfig.h
	wrc -q -r -bt=os2 $(INC) -fo=$@ ssconduit.rc

# wlink's OPTION RESOURCE does not bind into an OS/2 LX DLL here; wrc does (after linking).
CondSS.dll: ssconduit.obj cdview_d.obj $(OBJS_CORE) ssconduit.lnk ssconduit.res
	wlink @ssconduit.lnk
	wrc -q -bt=os2 ssconduit.res $@

conduit.exe: conduit_pm.obj cdview.obj engine_e.obj geometry_e.obj scene_e.obj render_gl11_e.obj conduit.lnk
	wlink @conduit.lnk

# Install helper: WinReplaceObjectClass WPDesktop -> WPSSDesktop (Warp 4.52 RexxUtil lacks it).
replcls.exe: guest/replcls.c
	wcl386 -bt=os2 -l=os2v2 -zq $(INC) -fe=$@ guest/replcls.c
# Module loader test (loads CondSS.dll like SSCore does).
modtest.exe: guest/modtest.c vendor/SSModule.h
	wcl386 -bt=os2 -l=os2v2_pm -zq $(INC) -fe=$@ guest/modtest.c

clean: .SYMBOLIC
	rm -f *.obj *.res *.dll *.exe *.map *.err
