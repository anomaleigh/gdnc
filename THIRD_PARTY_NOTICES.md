# Third-party notices

GDNC is built from, and ships, other projects' code. Each is listed with
what of it GDNC uses, where it ends up, and its licence. The licence texts
travel with the toolchain packs (`licences/` in the host pack,
`godot-cpp-LICENSE.md` in each runtime pack).

| Project | Used for | Ends up in | Licence |
| --- | --- | --- | --- |
| [Godot Engine](https://godotengine.org) (`thirdparty/godot`) | `gdnc` is a Godot editor build with GDNC's module; generated code follows GDScript's semantics, and the bridge ports engine code (GDScript's utility functions in `bridge/src/gdnc_utility.cpp`, and the snippets watched in `tests/engine_mirrors/`) | the host pack (`gdnc`); the ported engine code is in the runtime packs, and so **every exported game's GDNC library**, as Godot itself is in its export template; the web runtime packs also hold Godot's web engine (`engine/`), which a release web export's game is linked into in place of its template | MIT; Godot's own third-party components are listed in its `COPYRIGHT.txt` |
| [godot-cpp](https://github.com/godotengine/godot-cpp) (`thirdparty/godot-cpp`) | the C++ bindings generated code and the bridge are written against | the runtime packs, and so **every exported game's GDNC library**; its headers in the host pack | MIT |
| [zig](https://ziglang.org) | compiling and linking for every target | the host pack (`zig/`) | MIT (zig's licence covers the LLVM, Clang, libc++ and libc headers it bundles; see its `LICENSE` and `lib/` notices) |
| zig's C++ and C runtime: LLVM's libc++, libc++abi and libunwind, zig's compiler-rt, and on Windows mingw-w64's start-up code | the parts of them a game's GDNC library uses, linked in statically | **every exported game's GDNC library** | libc++, libc++abi, libunwind: Apache 2.0 with LLVM Exceptions (`zig/lib/libcxx/LICENSE.TXT`), which does not require attribution in compiled form; compiler-rt: MIT (zig's); mingw-w64: see `zig/lib/libc/mingw/COPYING` |
| [Android NDK](https://developer.android.com/ndk) sysroot (downloaded by `tools/zig_build.py`, not in the repository) | the system headers and the API 24 libraries Android libraries are linked against | the Android runtime packs (`sysroot/`, with the NDK's notice as `android-ndk-NOTICE`); **every exported Android game's GDNC library** holds the NDK's small start-up objects (`crtbegin_so.o`, `crtend_so.o`), and otherwise links to the device's own system libraries | the NDK's `NOTICE` file (Apache 2.0, BSD and others; the start-up objects come from Android's C library, under a BSD licence) |
| [Grit](https://github.com/DasDarki/grit) | its benchmarks (`tests/bench/grit_compute.gd`, `grit_simulation.gd`), run by `tools/bench.py` | the repository only (not shipped) | MIT (`tests/bench/GRIT-LICENSE.txt`) |

## Exported games

A game exported with GDNC contains godot-cpp (MIT) in its GDNC library, as
it contains Godot in its export template, together with parts of the C++
runtime listed above. Godot's guidance on crediting the
engine ([Complying with licenses](https://docs.godotengine.org/en/stable/about/complying_with_licenses.html))
applies in the same way: include godot-cpp's copyright notice where you
include Godot's. An Android game's library also holds the NDK's start-up
objects, whose BSD notice (in `android-ndk-NOTICE`) belongs there too.
