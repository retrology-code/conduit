# 3D Pipes across Windows releases, 1994–2025

*Surveyed 2026-12-17 from the Windows install media in the Retrology archive. Each
`sspipes.scr` was extracted from its install image, then read with
`tools/pe_survey.py` (headers, imports, resources, debug symbols) and `llvm-objdump`. Addresses are
virtual addresses at the image base `0x01000000`. No Microsoft code is reproduced here.*

## Where it is, and where it isn't

| Release (archived build) | File | Size | Built (PE stamp) | Linker | FileVersion | Renderer | Teapot | Notes |
|---|---|---|---|---|---|---|---|---|
| NT 3.1 (511.1) | — | | | | | | | No OpenGL in NT 3.1, so no Pipes |
| **NT 3.5** (807), Workstation = Server | `I386/SSPIPES.SC_` (+ ALPHA, MIPS, `.DBG` for all three) | 59,488 | 1994-09-02 | 2.50 | 3.50 | OpenGL 1.0 + GLU | ✅ | **The first Pipes.** Plain C |
| **NT 3.51** (1057.1) | I386, ALPHA, MIPS, **PPC** (+ `.DBG`) | 59,424 | 1995-05-11 | 2.60 | 3.51 | OpenGL + GLU | ✅ | Same program, polished (below). First PowerPC build |
| **NT 4.0** (1381) | I386, ALPHA, MIPS, PPC (+ `.DBG`) | 163,600 | 1996-07-17 | 3.10 | 4.00 | OpenGL 1.1 + GLU | ✅ | **Rewritten in C++.** Multiple pipes, Flex, 8 textures |
| **Windows 95 OSR2** (4.00.1111) | `WIN95/WIN95_17.CAB` → `sspipes.scr` | 168,304 | 1996-07-11 | 3.10 | 4.00 | OpenGL 1.1 | ✅ | **Pipes' first consumer release.** A separate compile of the NT 4.0 code, 6 days earlier. Same dialog, strings and teapot roll; `.text` 91.7 KB vs NT 4.0's 83.2 KB |
| **Windows 98** (1998) | `win98/WIN98_46.CAB` | 161,040 | 1997-10-21 | 5.10 | 5.00.1679.1 | OpenGL 1.1 | ✅ | Recompiled with Visual C++ 5 |
| **Windows 98 SE** (2222) | `win98/WIN98_52.CAB` | 161,040 | 1997-10-21 | 5.10 | 5.00.1679.1 | OpenGL 1.1 | ✅ | **The same compile as 98.** All 513 differing bytes are in the import table and checksum: it was re-bound to 98 SE's DLLs |
| **Windows ME** (3000) | `win9x/WIN_19.CAB` | 161,040 | 1997-10-21 | 5.10 | 5.00.1679.1 | OpenGL 1.1 | ✅ | Same compile again, re-bound to ME's DLLs |
| **Windows 2000** (2195) | `I386/SSPIPES.SC_` | 102,160 | 1999-09-25 | 5.12 | 5.00.2134.1 | OpenGL 1.1 | ✅ | Recompiled against the shared C runtime (`MSVCRT.dll`), so `.text` shrinks to 52.9 KB. Same features |
| **Windows XP SP3** (2600.5512) | `I386/SSPIPES.SC_` | **610,304** | 2008-04-13 | 7.10 | 5.1.2600.5512 | **Direct3D 8** | ❌ | **Rewritten for Direct3D 8** with D3DX linked in. Flex, the resolution slider and the teapot are gone (below) |
| Windows 7 SP1, 8, 10 22H2, 11 25H2 | — | | | | | | | **Absent.** `System32` screensavers are Bubbles, Mystify, Photos, Ribbons, Blank (`scrnsave`), 3D Text (`ssText3d`) |

## The OpenGL screensaver family on the NT CDs

| NT 3.5 | NT 3.51 | NT 4.0 | XP |
|---|---|---|---|
| 3D Flying Objects (`SS3DFO`), **3D Pipes** | + **3D Text** (`SSTEXT3D`) | + **3D FlowerBox** (`SSFLWBOX`), **3D Maze** (`SSMAZE`) | Maze gone; Flying Objects, FlowerBox, Pipes, Text remain |

So NT 3.5 shipped exactly the two OpenGL savers that MSDN News named in 1995. Raymond Chen's
contest story names Text and Maze as entries too; they shipped later (3.51 and 4.0). Wikipedia's
"3D Maze from NT 4.0" is right.

## What changed, release by release

### NT 3.5 → NT 3.51 (1994 → 1995): same program, three fixes

The 3.51 i386 code is 85% instruction-for-instruction identical to 3.5's. Both have the same options
dialog (Joint Style; Solid / Bitmap texture; Texture Quality; Resolution), the same fixed 15³ grid
(`_node`, 3,375 bytes), 5 pipes a screen (3 textured), the first pipe from the grid centre, the same
direction rule, a 50/50 ball/elbow choice in Mixed, and the same 9.7316° turn per screen. The
differences:

1. **A hang fixed.** In 3.5, `DrawPipes` (`0x01002F13`) finds a start cell for each new pipe by
   drawing random cells until one is free, with no limit, so a full grid could spin forever. 3.51
   (`0x010033DE`) gives up after 6,751 tries (`0x1A5E`), scans the grid in order, and starts a new
   screen when nothing is free.
2. **The screen change.** 3.5's `ResetPipes` either calls `glClear` or blanks the window through GDI
   (`GeeDeeEyeClear`, "GDI clear", `0x01004530`). 3.51 always calls `RectWipeClear` (`0x01004835`), the
   random-rectangle wipe.
3. **Textures.** 3.51 moves bitmap loading to the shared screensaver library (`ss_InitBMPTexture`),
   scales any bitmap with `gluScaleImage`, and uses the Unicode file dialog (`GetOpenFileNameW`).
   It also brings in `gluPerspective`.

**The teapot was there from the start.** 3.5 already links `auxSolidTeapot` and carries the Utah
teapot's control points. In both builds a Mixed joint calls `mfRand(1000)` and, on one exact value,
returns joint code `0x42` (the teapot). The value differs: **3.5 tests for 666** (`cmp eax, 0x29A`
at `0x01002825`). 3.51 and every later OpenGL build test for **153** (`0x99`). Either way the odds
are 1 in 1,000.

### NT 3.51 → NT 4.0 and Windows 95 OSR2 (1996): the C++ rewrite

The debug symbols go from 125 plain-C functions to 446, 221 of them C++ methods in about 29 classes:
`PIPE`, `NORMAL_PIPE`, `FLEX_PIPE`, `REGULAR_FLEX_PIPE`, `TURNING_FLEX_PIPE`, `NODE_ARRAY`, `STATE`,
`NORMAL_STATE`, `FLEX_STATE`, `ELBOW_OBJECT`, `BALLJOINT_OBJECT`, `SPHERE_OBJECT`, `EVAL`,
cross-section classes (`XC`, `ELLIPTICAL_XC`, `RANDOM4ARC_XC`), `VIEW`, `DRAW_THREAD`, and a
reusable screensaver framework (`SCRNSAVE`, `SSW`, `SS_TIMER`, `SS_PAL`,
`SS_DIGITAL_DISSOLVE_CLEAR`). The teapot becomes a method, `PIPE::DrawTeapot`.

The new dialog replaces Joint Style / Texture Quality with **Pipes: Single / Multiple**, **Pipe Style:
Traditional / Flex** (the joint type moves into a drop-down), a trackbar for Resolution, and **Solid /
Textured** with up to 8 textures (`.BMP` and SGI `.RGB`). A built-in default texture appears as a
30 KB custom resource (type 100, id 99). OpenGL texture objects (`glBindTexture`, `glGenTextures`,
OpenGL 1.1) arrive. Growth-rule changes are in `SPEC.md` §5–§7 (per-pipe straightness weight, chase
mode, aspect-shaped grid, 1-in-3 ball in Mixed).

### Windows 98, 98 SE, ME, 2000 (1997–2002): maintenance

One 1997 recompile served 98, 98 SE and ME unchanged. Windows 2000 recompiled it again in 1999,
against the shared C runtime, and SP4 recompiled it in 2002. Dialogs, strings, the 60 OpenGL imports and the
teapot roll are identical across all four.

### Windows XP (2001; archived SP3 build 2008): the Direct3D rewrite

- **Renderer:** no OpenGL or GLU imports at all. It imports `Direct3DCreate8` from `d3d8.dll` and has
  D3DX statically linked (`DisableD3DXPSGP` string), which is why it grew to 610 KB. Title drops
  "(OpenGL)" and becomes "3D Pipes"; dialog "3D Pipes Settings".
- **Removed:** the **Flex** pipe style, the **Resolution** slider, multiple textures, and the
  **teapot**. There is no 1-in-1000 roll in the code, and the Utah teapot's control points that every
  OpenGL build carries are not in the file.
- **Kept:** Single / Multiple; joint types Elbow / Ball / Mixed / Cycle; Solid / Textured with one
  texture, now `.bmp`, `.jpg`, `.tga` or `.png` (via D3DX). A 12 KB default texture bitmap
  (resource 107).
- **Added:** a **Speed** slider; **Display Settings**, with per-monitor choices ("Display screen saver
  on this monitor" / "Display nothing"), a display-mode picker, and "Disable hardware 3D rendering";
  and about twenty Direct3D error and capability messages (2100–2212). Registry key
  `Screen Saver.3DPipes` is kept.

### Vista onward: gone

Not in Windows 7 SP1, 8, 10 22H2 or 11 25H2. Of the 1990s OpenGL family only 3D Text survives
(`ssText3d.scr`, alongside Bubbles, Mystify, Ribbons and Photos).
