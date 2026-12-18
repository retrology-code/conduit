# Conduit

An original remake of the 3D Pipes screensaver that shipped with Windows NT 3.5 through XP,
written in portable C and running on **Linux** (X11 / xscreensaver), the **web** (WebAssembly +
WebGL), **macOS** (app and `.saver` screensaver) and **OS/2 Warp 4** (Doodle's Screen Saver
module). A [Retrology](https://retrology.org) project.

**Try it in the browser:** https://retrology-code.github.io/conduit/

![Conduit](docs/img/conduit_teapot_joints.png)

## What's here

| Path | What |
|---|---|
| `core/` | The shared engine: pipe growth (NT 4.0 and the earlier "classic" rules), joint geometry (elbows, balls, valves, the rare teapot), scene timing, and an OpenGL 1.0 renderer. |
| `linux/` | Xlib + GLX front end, also an xscreensaver hack (`conduit.xml`). `make && make test`. |
| `web/` | `conduit.wasm` built with plain clang + wasm-ld (no Emscripten) and a WebGL1 renderer. `web/build.sh`. |
| `mac/Conduit/` | SwiftPM package: Conduit.app and Conduit.saver with an Options sheet. `mac/Conduit/bundle.sh`. |
| `os2/` | `CondSS.dll` for Doodle's Screen Saver plus a PM launcher, built with OpenWatcom. See [`os2/README.md`](os2/README.md). |
| `docs/SPEC.md` | A behaviour specification of the original NT 4.0 screensaver: grid, growth rules, joints, timing, settings. |
| `docs/VERSIONS.md` | Every Pipes build across Windows releases, 1994–2001, and what changed between them. |
| `tools/pe_survey.py` | Pure-Python PE/DBG reader used for the version survey. |

## About the original

The OpenGL screensavers arrived with Windows NT 3.5 in 1994. Pipes shipped in every NT and
consumer release from then through XP (Windows 95 got it with OSR2), was rewritten in C++ for
NT 4.0 and in Direct3D for XP, and was gone by Vista. The details, including the teapot's 1-in-1000
roll, are in [`docs/VERSIONS.md`](docs/VERSIONS.md).

Conduit was written from that specification. It contains no Microsoft code, textures or other
assets. Windows is a trademark of Microsoft Corporation; this project is not affiliated with or
endorsed by Microsoft.

Earlier open-source remakes worth knowing: Jamie Zawinski's xscreensaver includes `pipes`
(Marcelo F. Vianna, 1997), and [1j01/pipes](https://github.com/1j01/pipes) is a three.js version.

## License

MIT, see [`LICENSE`](LICENSE). `os2/vendor/SSModule.h` is Doodle's module header, LGPL-2.1,
included unmodified.
