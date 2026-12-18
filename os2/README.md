# Conduit for OS/2 Warp

Conduit as a module for **Doodle's Screen Saver** (DSSaver) on OS/2 Warp 4.52, plus a standalone
PM launcher. It uses the portable C core (`../core/`) and its OpenGL 1.0 renderer through **IBM
OpenGL 1.1 for OS/2** (1997, software renderer) and the PGL window binding. Built with
OpenWatcom 2.0. Verified on Warp 4.52 under QEMU/KVM (2026-12-17).

| File | What |
|---|---|
| `ssconduit.c` | DSSaver module: the six mandatory `SSModule_*` entry points plus Pause/Resume, and the settings dialog behind DSSaver's Configure button. Builds `CondSS.dll`. |
| `ssconduit.rc`, `cdconfig.h` | The dialog template (wrc, bound into `CondSS.dll` after linking) and its control IDs. |
| `conduit_pm.c` | `conduit.exe`, a plain PM window running the same view (test launcher, screenshots, frame rate). |
| `cdview.c/.h` | Shared: PGL visual/context, scene + GL renderer driving, `Conduit.cfg` read/write, frame-rate counter, the SoftRaster blend workaround (`cd_glColor4f`). |
| `makefile`, `ssconduit.lnk`, `conduit.lnk` | wmake + wlink directives (the `.lnk` is OpenWatcom's equivalent of a LINK386 `.def`). |
| `vendor/SSModule.h` | Doodle's module header, **LGPL-2.1**, unmodified (from `DSS_Black_2006-09-14.zip` on the Hobbes mirror). The rest of `os2/` is MIT. |
| `guest/replcls.c`, `guest/modtest.c` | Install/test helpers: `replcls` replaces the WPDesktop class with DSSaver's WPSSDesktop (Warp 4.52's RexxUtil has no `SysReplaceObjectClass`); `modtest` loads a module the way SSCore does and runs it full screen. |

## Build

Cross-built on Linux with OpenWatcom 2.0 (host tools in `binl64`; adjust `WATCOM` to your install):

```bash
cd os2
export WATCOM=/opt/watcom PATH=$WATCOM/binl64:$PATH
wmake            # -> CondSS.dll, conduit.exe, replcls.exe, modtest.exe
```

OpenWatcom ships everything needed: `h/os2/GL/gl.h`, `GL/pgl.h` and `lib386/os2/opengl.lib`
(its import ordinals match IBM's 1997 `OPENGL.DLL`; checked against the DLL's export table).
The core builds warning-free at `-wx` with no source changes. `SEG = 12` in the makefile sets
`-DCONDUIT_SEG=12` (tube tessellation; the core default is 16) to keep the software renderer
quicker.

⚠ OS/2 DLL module names are at most **8 characters**: a 9-character name (`SSConduit.dll`)
fails `DosLoadModule` with rc 123 and DSSaver silently leaves it out of the module list.

## Install (on a real OS/2 system)

1. IBM OpenGL 1.1 runtime: `OPENGL.DLL`, `GLPIPE.DLL`, `RASTER.DLL` into a LIBPATH directory.
   It needs a display in 256 colours or more, and a way to map the screen aperture (see below).
2. Doodle's Screen Saver 2.x installed.
3. Copy `CondSS.dll` into `<DSSaver home>\Modules\`. "Conduit" appears on the Desktop
   properties > Screen Saver > page 3 module list (preview, Start now).

**Settings.** DSSaver's **Configure** button opens the Conduit settings dialog
(`docs/img/os2_dssaver_config.png`): Rules NT 4.0 / Classic (NT 3.51), Joints Elbow / Ball /
Mixed / Cycle, Pipes Single / Multiple (greyed out under Classic, which grows one pipe at a
time), Speed 4–96 steps per second (spin button), Finish Enamel / Metal, OK / Cancel. OK writes
`<DSSaver home>\Conduit.cfg`; Cancel leaves it alone. The next preview or saving session reads
it. The file is plain `key=value` lines: `rules=nt4|classic`, `joints=elbow|ball|mixed|cycle`,
`multiple=0|1`, `speed=N`, `metal=0|1`, plus `log=1` (append a frame-rate + settings line per
session to `<home>\Conduit.log`). The dialog rewrites only its five keys in place and keeps
every other line (`log=`, `odds=`, comments); missing keys are appended. It writes
`Conduit.cfg.new` and renames it over the old file. The dialog has no hard-coded font (the
system default follows the locale) and plain ASCII English text.
No password dialog in v1 (`AskUserForPassword`, `ShowWrongPasswordNotification` return
NOTSUPPORTED; DSSaver then stops without asking).

`conduit.exe [-cfg FILE] [-classic] [-joints J] [-speed N] [-metal] [-single] [-full] [-size WxH] [-seconds S] [-log FILE]`
(Esc quits). It reads the same keys from `-cfg FILE`, or else from `Conduit.cfg` beside
`conduit.exe`; command-line options override the file. Debugging env vars: `CONDUIT_TRACE=file` (open/first-frame trace),
`CONDUIT_SINGLEBUF=1`, `CONDUIT_INDIRECT=1`, `CONDUIT_CLEARONLY=1`.

## How the module works

`SSModule_StartSaving` starts a saver thread and waits until it reports whether its window
exists. The thread owns a message queue, the window, the PGL context (double-buffered RGBA
with depth; single-buffered fallback) and a 20 ms PM timer that ticks the scene and draws.
Full screen: a `WS_TOPMOST`, system-modal window covering the desktop, pointer hidden.
Preview: a child window filling DSSaver's preview rectangle. `SSModule_StopSaving` posts
`WM_QUIT` to the thread's queue and `DosWaitThread`s; the thread destroys the context,
restores pointer/system-modal/focus and exits. Pause/Resume (DPMS) stop and restart drawing.
If OpenGL can't start, the module still blanks the screen (black window) rather than failing.

`SSModule_Configure` loads `Conduit.cfg`, runs `WinDlgBox` on the `DLG_CONFIG` template from
the DLL's own resources (module handle saved in `LibMain`), and saves on OK. ⚠ Its
`WM_INITDLG` sets the focus itself and returns TRUE: left to the dialog manager, the focus
goes to the first tab stop (the NT 4.0 auto radio button), and an OS/2 auto radio button that
gets the focus also gets checked, so a saved Classic silently reverted to NT 4.0.

### Rendering on IBM SoftRaster: no blending

IBM's software renderer has a working 24-bit depth buffer (the 16-bit visual has r5 g6 b5 a0),
but it blends as if `glBlendFunc(GL_ONE, GL_ONE)`: an opaque pipe drawn with
`GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA` still adds the colour behind it, and a half-transparent
one is not scaled either. `render_gl11.c` keeps blending on for its fades, so every pipe looked
see-through and washed out (the first `os2_dssaver_fullscreen.png`). `CONDUIT_DIAG=1` (with
`CONDUIT_TRACE=file`) prints the probe: near red over far green reads `ff0000` without blending
and `ffff00` with it. The makefile compiles `render_gl11.c` with `-dglColor4f=cd_glColor4f`
(core/ unchanged): `cd_glColor4f` in `cdview.c` turns blending off and draws fading items
through a polygon stipple whose density follows alpha (4x4 ordered dither, a screen door).

## Testing under QEMU

The stock Warp 4.52 install runs 640x480x**16 colours** VGA with no multimedia, so OpenGL can't
run there as installed. The test guest needed three changes (below): the **GENGRADD** display
driver at 640x480x65536 under QEMU `-vga cirrus`, **SSMDD.SYS** from MMPM/2, and the IBM
OpenGL 1.1 runtime plus DSSaver. With DSSaver set to module `CONDSS.DLL` and
`Use_Module_Wrapper = 1`, the saver starts after the idle timeout, or from Desktop properties >
Screen Saver > page 3 ("Start now").

⚠ Files copied from a CD keep the **read-only** attribute, so later copies over them fail with
SYS0005: run `attrib -r` after copying. While a preview or saving session is running,
`CondSS.dll` is in use (SYS0032): stop it first, or replace the DLL before PM starts (a
`CALL=` line in CONFIG.SYS).

### Why each guest change is needed

1. **Display:** under QEMU `-vga std`, GENGRADD's `GENPMI.DLL` faults at boot (c0000005 at
   `0002:00000404`) and PM never starts. Under **`-vga cirrus`** GENGRADD works (VBE from
   SeaBIOS's Cirrus BIOS). IBM's native Cirrus driver (`CL54X.DSC`) refuses the emulated
   CL-GD5446 ("the installed adapter does not support the selected display driver").
2. **Aperture:** `RASTER.DLL` asks the display driver for the frame buffer
   (`DevEscape 0x80E8`), then maps it through `\DEV\SMVDD01` (Warp 3 Software Motion Video) or
   the MMPM/2 SSM device driver. With neither loaded it carries on with a bogus pointer and traps
   on the first frame (SYS3175 in `RASTER.DLL 0001:00704a8d`, writing near `0xbbb3`).
   `SSMDD.SYS` alone fixes it; the rest of MMPM/2 is not needed.
3. **Colour depth:** 256 colours works but OpenGL rewrites the PM palette (the desktop turns
   magenta/cyan while it runs). 64K colours is clean.

## Measured (Warp 4.52 under QEMU/KVM, GENGRADD 640x480x65536, `CONDUIT_SEG=12`)

| Mode | Size | Frame rate |
|---|---|---|
| `conduit.exe` window, with blending (before the fix) | 480x360 | 16.4 fps over 40 s |
| `conduit.exe` window, no blending | 480x360 | 22.8 fps over 30 s |
| DSSaver preview | 171x136 | 20 fps (≈ the 20 ms timer as PM delivers it) |
| DSSaver full screen (Start now), with blending | 640x480 | 16.7 fps over 56 s |
| DSSaver full screen (Start now), no blending, defaults | 640x480 | 16.2 fps over 34 s |
| DSSaver full screen (idle timeout, fresh scripted guest), with blending | 640x480 | 17.2 fps over 57 s |
| DSSaver full screen, no blending, Classic / Ball / Metal / 48 steps/s | 640x480 | 19.2 fps over 28 s |
| 256 colours, `conduit.exe` | 480x360 | 20.6 fps over 25 s |

Screenshots (all after the blending fix except where noted): `docs/img/os2_standalone.png`
(`conduit.exe`), `os2_dssaver_preview.png` (Desktop properties preview),
`os2_dssaver_fullscreen.png` ("Start now", default settings), `os2_dssaver_classic_metal.png`
(after setting Classic / Ball / Metal / 48 in the dialog), `os2_dssaver_config.png` (the dialog,
Classic selected so Pipes is greyed out), `os2_dssaver_auto.png` (DSSaver starting Conduit by
itself after the 3-minute timeout).
