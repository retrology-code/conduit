# 3D Pipes screensaver (Windows NT, OpenGL, 1994–96): behaviour specification

*Reverse-engineered 2026-12-16 from the original binaries (NT 3.51 with its debug symbols, and NT 4.0) by static disassembly. This is a written
description of how the screensaver behaves. It contains no Microsoft code or assets. Addresses of
the form `0x0100xxxx` are virtual addresses in the binary at its preferred base of `0x01000000`, so
every claim can be traced to the code.*

| | |
|---|---|
| Title | "3D Pipes (OpenGL)" (string table ID 1) |
| Copyright string | Microsoft, 1994 (string ID 9001). The build examined is dated 1996-07-17 |
| Platform | Windows NT 3.5 / 3.51 / 4.0, i386 (Alpha build also present). OpenGL 1.1 + GLU |
| Kind | Screensaver (`.scr`, a PE executable). It reads its settings from the registry under `Screen Saver.3DPipes` |

## 1. Source and provenance

| Copy | Notes |
|---|---|
| NT 4.0 Workstation build 1381, `I386/SSPIPES.SC_` (canonical) | 64,165 B compressed; expands to `sspipes.scr`, 163,600 B, PE timestamp `0x31ED1562` (1996-07-17) |
| NT 4.0, `ALPHA/SSPIPES.SC_` | Alpha AXP build, not examined |
| NT 3.51 Workstation build 1057.1, `I386/SSPIPES.SC_` + `SUPPORT/DEBUG/I386/SYMBOLS/SCR/SSPIPES.DBG` (canonical for 3.51) | Expands to `sspipes.scr`, 59,424 B, PE timestamp `0x2FB170DD` (1995-05-11). **The `.DBG` has full COFF symbols**: function names below come from it. DBG symbol address = `0x01000000 + value` |
| NT 3.10 | Predates OpenGL in NT, so it has no Pipes |

**§2–§11 describe the NT 4.0 build. §13 gives the NT 3.51 differences**, which are substantial: 3.51
is a smaller, single-pipe program with a simpler growth rule. NT 3.5 (build 807), where the OpenGL
screensavers first shipped, and every later release are compared in [`VERSIONS.md`](VERSIONS.md).

## 2. Binary layout

| Section | VA | Size | Contents |
|---|---|---|---|
| `.text` | `0x01001000` | 0x144CE | code (MSVC C++, `thiscall` objects, statically linked CRT) |
| `.rdata` | `0x01016000` | 0x2118 | imports, float constants |
| `.data` | `0x01019000` | 0x7E24 (0x6000 on disk) | state. The material table at `0x0101F740` is **built at runtime** (it is zero on disk) |
| `.rsrc` | `0x01021000` | 0x8A78 | setup dialog 2003, string table, a 30 KB custom resource (type 100, id 99: the built-in default texture) |

Imports: OPENGL32 (immediate mode, display lists, `glMap2f`/`glEvalMesh2` evaluators for the flex
pipes, `glScissor` for the screen wipe), GLU32 (`gluPerspective`, `gluScaleImage`), and the usual
USER32/GDI32/KERNEL32/ADVAPI32 plus comdlg32 (texture file chooser).

**Random numbers.** The program uses the CRT `rand()` LCG at `0x0100BF80`
(`seed = seed*214013 + 2531011`, returning bits 16–30). It is seeded from the local time at
`0x01007A17`, which then throws away the first 10 values. Three helpers sit on top of it:

| Helper | Address | Returns |
|---|---|---|
| `iRand(n)` | `0x0100797F` | an integer in [0, n) |
| `iRand2(a,b)` | `0x010079A4` | an integer in [min, max], inclusive |
| `fRand(a,b)` | `0x010079EB` | a float in [a, b) |

## 3. Options (setup dialog 2003, "3D Pipes Setup")

| Control | Registry value | Effect |
|---|---|---|
| Pipes: **Single / Multiple** | `MultiPipes` | One pipe at a time, or several growing together |
| Pipe Style: **Traditional / Flex** | `Flex` | Straight tubes with joints, or smooth spline tubes (evaluator meshes) |
| Joint Type: **Elbow / Ball / Mixed / Cycle** | `JointType` | Traditional style only. See §6 |
| Resolution slider, Min…Max | `Tesselation` | Number of polygons per tube |
| Surface Style: **Solid / Textured** | `SurfStyle` | Lit solid colours, or texture-mapped |
| Choose Texture… | `Texture0..7`, `TexOffset0..7`, `TextureCount`, `TextureQuality` | Up to 8 `.BMP`/`.RGB` files, 256×256 or smaller (string 9016) |

## 4. Space and camera

The pipes live in a 3-D grid of **nodes**. Each node is one byte: 1 = free, 0 = occupied
(`0x0100288B` allocates and fills the grid with 1s; `0x01002922` resets it).

| Parameter | Value | Where |
|---|---|---|
| Cells across the long screen axis | **16**, which gives **15 nodes** | view constructor `0x0100323D` (`+0xC = 16`) |
| Nodes on the short axis | 15 ÷ aspect ratio, truncated, at least 1 | `0x0100334E` |
| Nodes in depth | 15 | `0x0100334E` |
| Cell size | **7.0** world units | `0x0100323D` (`+0x10`) |
| Camera | perspective, **fovy 90°**, near 1, eye 75 units back from the grid centre | `0x0100323D`, `0x01003297` |
| Far plane | 75 + 2 × (the larger half-extent of the grid) | `0x01003297` |

On a 4:3 screen the grid is 15 × 11 × 15 nodes. The neighbour offsets for the six directions
(±X, ±Y, ±Z) are precomputed as strides. A neighbour outside the grid counts as occupied
(`0x01002C17`).

**Direction codes:** 0–5 are the six axis directions, in opposite pairs (0/1, 2/3, 4/5). Code 7 means
"no free direction" (stuck), and 8 means "no valid turn".

## 5. How a pipe grows

Each pipe has a head node, a current direction, a material, and a **straightness weight**
(`+0x28`). The weight is set when the pipe starts (`0x01003900`, `0x01003F96`):

| Probability | Weight |
|---|---|
| 19 in 20 (95%) | `iRand(4)`, i.e. 0–3 (the second pipe class at `0x01003F96` uses 1–4) |
| 1 in 20 (5%) | `iRand2(25, 100)` |

So most pipes wander, and about one pipe in twenty runs long and nearly straight.

**Choosing the next step** (`0x0100295D`):

1. List the free neighbours that are **turns**, i.e. perpendicular to the current direction (`0x01002E32`).
2. If the straight-ahead node is free and the weight is **100**, go straight.
3. Otherwise roll `iRand(turns + weight)`. A roll below the weight goes straight, if straight is
   free; any other roll picks a turn uniformly. The probability of continuing straight is therefore
   weight ÷ (weight + free turns).
4. If neither straight nor any turn is free, the pipe is **stuck** (code 7).

The chosen node is marked occupied as soon as it is chosen, so pipes never cross or overlap.

**Starting a pipe** (`0x0100318E`): the program picks a random free node, up to a retry limit, and
tries a random starting direction (`iRand(6)`). If that direction is blocked it tries the next
direction in order until all six have failed. The look-ahead helper `0x01002A65` scores each free
direction by how many free nodes lie along it (3 deep) and picks randomly among the best. It is
used when a pipe needs a good opening direction.

One node is added per pipe per frame. A stuck pipe ends with an end cap.

## 6. Joints (Traditional style)

The joint type is held in a small object at `+0x1D8`. `0x0100278D` maps it to the joint drawn at a
turn:

| Setting | Joint drawn at each turn |
|---|---|
| Elbow | always an elbow (a bent tube section) |
| Ball | always a ball (a sphere at the node) |
| Mixed | 1 in 3 is a ball, 2 in 3 are elbows. Before that roll, a **1 in 1000** roll (`iRand(1000) == 0x99`) gives the special joint **code 0x42**, a hidden novelty shape (an easter egg) |
| Cycle | Each new screen advances Elbow → Ball → Mixed and wraps (`0x01002779`) |

## 7. A screen: how many pipes, and when it ends

At the start of each screen (`0x01001CA2`) the program:

1. Clears the colour buffer and the node grid, and advances the joint cycle if the setting is Cycle.
2. Flex style only: picks two small random tilts of the whole scene, `fRand(-5, 5)` degrees about
   Y and about X.
3. Works out the **total number of pipes to draw this screen** (`0x01001FAC`):
   - Traditional style: **5**, or **3** when textured.
   - Flex style: up to **10**.
   - Multiple-pipe mode multiplies this total by **1.5**.
4. Works out how many pipes grow **at once**. With multiple pipes, `iRand2(2, max)` is capped at
   the total. With a single pipe it is 1.
5. Rolls **chase mode** with probability 1 in 5 when more than one pipe runs (`0x01001DB9`). In
   chase mode the first pipe is the **lead**, and the others steer toward its head
   (`0x01008431`: random steps bounded by the distance to the lead). If the lead gets stuck, a
   surviving pipe becomes the new lead (`0x01002250`).

Each pipe gets a material picked at random from a **16-entry** list (`0x01007524`, which indexes a
table of runtime-built materials). Textured pipes pick from 4 texture materials (`0x0100754F`).
Textures are dealt without repeats until all have been used (`0x01001FE1`).

**Per frame** (`0x010020C3`): every live pipe grows one node. When a pipe is stuck, the screen's
pipe count goes up by one. If the count is still within the total, a new pipe starts somewhere
free. If it has passed the total, or there is no room, that pipe slot retires. When no pipes are
left, the screen is over.

**Between screens:**

- The old picture is cleared by a **random tile wipe**: the window is divided into a grid of
  rectangles, which are cleared in random order with `glScissor` (`0x01007668`).
- The whole scene then **turns 9.73° about the vertical axis** (`0x0100341C`, wrapping at 360°), so
  consecutive screens are seen from slowly changing angles.

## 8. Timing

There is no frame timer. The draw loop runs flat out, yielding with `Sleep(0)` (`0x0100704B`), so
growth speed depended entirely on the machine and its OpenGL driver. Settings changes and window
resizes set flags at `+0x248` (bit 2 = resize, bit 1 = new screen), which the next frame acts on.

## 9. Flex pipes (summary only)

The flex style builds each pipe from bicubic evaluator patches (`glMap2f` / `glEvalMesh2`). Its
control-point offsets are jittered with `fRand` within a quarter cell (`0x01005A19`–`0x01005C35`),
and it bends with `fRand` factors of 1.2–2.0. That gives the soft, wobbly tubes. This style is
**not specified in detail here**.

## 10. Sound

None.

## 11. State map (main state object, `this` in `0x01001CA2`)

| Offset | Meaning |
|---|---|
| `+0x004` | current lead pipe (chase mode) |
| `+0x00C` / `+0x010` | textured flag / texture count |
| `+0x194` | view: Z translate (−75), current Y rotation (+0x198), grid base (16), cell size (7.0), fovy (90) |
| `+0x1D4` | node grid |
| `+0x1D8` | joint-type state (Traditional style) |
| `+0x1DC` | flex state (null for Traditional) |
| `+0x1E0` | pipe style (0 Traditional, 1 Flex) |
| `+0x1E4` | chase mode on |
| `+0x1E8` / `+0x1EC` | total pipes this screen / pipes drawn so far |
| `+0x1F0` / `+0x1F4` | the setting for pipes at once / how many are alive now |
| `+0x1F8` | pipe slots, 0x14 bytes each |
| `+0x248` | pending-work flags (bit 1 new screen, bit 2 resize) |

## 12. Method

**Method.** The binary was expanded from the NT 4.0 CD. Strings, resources and imports were dumped
with `pefile`, and `.text` was disassembled linearly with Capstone, annotated with import names and
`.rdata` float constants. Every rule above was read from the code at the cited address. Finding
`rand()` by its LCG constant, then following the callers of the three random helpers, found every
decision point.

## 13. NT 3.51 build (1995): differences

Function names are from `SSPIPES.DBG`. The source was plain C (`_ResetPipes`, `_DrawPipes`,
`_ChooseMaterial`, `_RectWipeClear`, `_BuildLists`, `_DrawEndCap`, `_pipeSphere`). The library
symbols include `auxSolidTeapot`.

| Aspect | NT 3.51 | NT 4.0 (§4–§8) |
|---|---|---|
| Options | Joint style (Elbow/Ball/Mixed/Cycle styles), Solid or Bitmap texture, texture quality Default/High, resolution | adds Single/Multiple, Traditional/Flex, up to 8 textures |
| Pipes at once | **always 1** | 1, or 2…N |
| Pipes per screen | 5 solid / 3 textured (`0x01002885`) | the same, ×1.5 with multiple |
| Grid | **fixed 15×15×15** (one 3,375-byte array at `0x0100E200`, stride 15) | 15 × (15 ÷ aspect) × 15 |
| Camera | grid base 16, cell 7.0, fovy 90 (`0x01002856`) | same |
| First pipe of a screen | starts at the **grid centre** (`_ResetPipes`) | random free node |
| Later pipes | random free node, up to 6,751 tries, then a linear scan. If the grid is full, new screen (`_DrawPipes`) | random free node |
| Direction rule | candidates = every free neighbour, with the current direction **listed twice** (`0x01002B56`), so P(straight) = 2 ÷ (free + 1) | per-pipe weight 0–3 or 25–100 |
| Mixed joints | 1/1000 **teapot** (code 0x42, drawn with `auxSolidTeapot`), else **50/50** ball/elbow (`0x01002CD3`) | 1/1000 code 0x42, else 1/3 ball |
| Cycle | Elbow → Ball → Mixed, one per screen (`_ResetPipes`) | same |
| Material | `_ChooseMaterial`: 1 of 4 textured materials, or a random index into a solid-material list | 1 of 16 solid / 4 textured |
| Screen change | `_RectWipeClear` (random rectangles, GDI `FillRect`), then +9.7316° about Y (constant at `0x01001368`) | `glScissor` tile wipe, same 9.73° turn |
| Chase mode, Flex | none | present |

**What this means:** NT 4.0's long straight runners (the 5% weight of 25–100) and its multi-pipe
chases are 1996 additions. NT 3.51 pipes all wander at the same rate. On a straight run with 4 free
turns, a 3.51 pipe goes straight 2 times in 6 (33%), while a typical NT 4.0 pipe with a weight of 0–3
goes straight 0–43% of the time.
