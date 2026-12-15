# GDNC: GDScript Native Compiler

GDNC compiles a Godot project's GDScript to C++ when you export it, and
links that into a native library that ships in place of the scripts. The
game runs on stock Godot export templates, behaves the same as the
interpreted game, and contains no `.gd` files.

GDNC 1.0 targets **Godot 4.8 stable**.

GDNC is now available in the Godot Asset Store: https://store.godotengine.org/asset/anomaleigh/gdnc

## Strengths

- **Same game, same behaviour.** Compiled code does what the interpreter
  does: the same output, the same runtime errors with the same messages,
  the same order of execution. Every GDScript feature compiles. Godot's own
  GDScript tests run both ways and must match word for word.
- **Faster, and never slower.** In release exports, typed code doing heavy
  computation runs up to 18× faster than interpreted. Untyped logic runs
  3.3–5.2× faster (untyped locals that hold one type, as code often has
  them, 3.3–52×), and engine-heavy code 1.2–1.8× faster, since most of its
  time is spent in the engine. A real game's computer-against-computer
  matches run 5.7× faster ([benchmarks](docs/benchmarks.md)).
- **Nothing new to learn.** No annotations, no special subset, no changes
  to your scripts. You write, run and debug GDScript as usual: F5 still
  runs interpreted, with hot reload.
- **Sources stay private.** No `.gd` file ships. Release builds are
  stripped, and script names nothing reads by name are removed
  ([exporting.md](docs/exporting.md#names-in-release-builds)).
- **All or nothing.** Every script is compiled. A script the compiler
  cannot handle fails the export with `res://file.gd:line` and the reason.
  Nothing silently ships interpreted.

## What it supports

- **Exporting:** Godot's normal Export button, or
  `godot --headless --export-release` in CI. Windows, Linux, macOS and
  Android games can be exported from any of the three desktop systems,
  with a bundled zig toolchain; iOS and visionOS need a Mac with Xcode. Nothing needs installing system-wide. Debug and release
  exports both work ([exporting](docs/exporting.md)).
- **Running compiled without exporting:** the editor's **Run Compiled**
  button.
- **Whole projects:** scenes and inherited scenes, values set in the
  inspector, signals connected in the editor, animation and tween tracks,
  autoloads, resources, `@tool` scripts, editor plugins and addons,
  threads, and RPCs.
- **Debugging compiled builds:** Godot's debugger and profiler work on
  compiled debug builds, with breakpoints, stepping, locals and call stacks
  in `.gd` lines. Native debuggers (lldb, gdb, Visual Studio) step through
  GDScript lines ([debugging](docs/debugging.md)).
- **Profiling and crash reports:** native profilers (Instruments, perf,
  VTune, Superluminal, Visual Studio) show your scripts' functions. Crashes
  in release builds resolve to `.gd` lines with `gdnc symbolize`, through
  symbol files kept in the project, never in the export
  ([profiling](docs/profiling.md)).
- **Reports:** `gdnc report` lists the untyped places that gain least,
  with how to type them. `gdnc report --names` shows which names a release
  build keeps, and why.
- **Mods:** mod scripts loaded from `user://` run interpreted alongside the
  compiled game. A "Keep Public Names" export option keeps what they
  call ([modding](docs/modding.md)).
- **Optional extra protection:** string constants stored encoded in the
  library (a light layer, off by default).

## Status and limits

GDNC is pre-release. It exports for every platform Godot exports to:
macOS (arm64, x86-64, universal), Linux and Windows (x86-64, arm64, x86-32;
Linux also arm32), Android (arm64, arm32, x86-64, x86), iOS and visionOS.
It supports single-precision Godot, as the official builds are; a
double-precision engine build (`precision=double`) disables GDNC with an
error.
Scripts a game creates at run time (`GDScript.new()`) run
interpreted, as mods do. Evaluating expressions in Godot's debugger is not
supported in compiled builds. Compiled scripts are `GDScript`s to
GDScript code, but the engine's own messages and the editor's remote
inspector call them `GDNCScript` (and a coroutine's state
`GDNCFunctionState`). Containers typed `GDScript` are typed
`Script` in compiled builds (`get_typed_class_name()` says `Script`), since
the engine's type check would refuse a compiled script. In a few places
GDScript behaves differently in the editor than in exported games;
compiled exports behave like interpreted exports, not like the editor
(requirements.md, editor-only GDScript semantics). On Windows, the sign
of a NaN can differ where two NaNs meet in a sum, which only binary
serialisation can see (requirements.md, the sign of a NaN). In release
builds, code that carries on after an error can find `0` where the
interpreter leaves null (requirements.md, a failed step's value in release
builds).

The [conformance suite](tools/conformance.py) runs Godot's own GDScript
tests compiled and interpreted, and requires the same output and the same
runtime errors, word for word, from both. A [feature map](tools/feature_map.py)
checks that every GDScript feature, as read from Godot's own source, has a
test there. A feature-tour project runs compiled with output identical to
interpreted, and two real games (about 1,000 scripts between them) pass their own
test suites compiled as they do interpreted.

## Install

1. Download
   [gdnc-addon-4.8.stable.zip](https://github.com/anomaleigh/gdnc/releases/download/godot-4.8.stable/gdnc-addon-4.8.stable.zip)
   (the newest GDNC for Godot 4.8 stable, from the
   [godot-4.8.stable release](https://github.com/anomaleigh/gdnc/releases/tag/godot-4.8.stable);
   what changed in each release: [CHANGELOG.md](CHANGELOG.md)).
   GDNC's minor version follows Godot's: GDNC 1.0.x is for Godot 4.8, and
   each later Godot minor version gets the next one (1.1.x, then 1.2.x).
   Unzip it into the project, which gives `addons/gdnc/`, and restart the
   editor. (Not GitHub's green Code → Download ZIP: that is GDNC's source,
   which Godot skips, not the addon.) It is a GDExtension, so there is nothing to enable. It runs in
   editors on macOS, Linux (x86-64, arm64) and Windows (x86-64, arm64).

   On macOS, a zip downloaded in a browser is quarantined, and its
   libraries are not yet signed with a Developer ID, so the editor cannot
   load them. Clear that once, in the project folder:

   ```sh
   xattr -dr com.apple.quarantine addons/gdnc
   ```
2. Export. When the editor opens, GDNC downloads its toolchain for your
   machine in the background, about 160 MB, into Godot's editor data
   folder next to the export templates; an export started before that
   finishes waits for it. Each other platform you export to adds a
   runtime pack (20–35 MB) on its first export.
   Without an internet connection, the packs can be downloaded elsewhere
   and installed by hand
   ([exporting.md](docs/exporting.md#without-an-internet-connection)).

To build the toolchain and the addon from this repository instead, run
`tools/build_gdnc.py`, `tools/package_toolchain.py`, then
`tools/package_addon.py`, and point the editor at the toolchain
([exporting.md](docs/exporting.md#the-toolchain)).

## Guides

- [What's new](CHANGELOG.md): the changes in each release.
- [Exporting a compiled game](docs/exporting.md): what an export does, the
  toolchain, names in release builds, the command line.
- [Debugging compiled builds](docs/debugging.md) and
  [profiling](docs/profiling.md): the debugger, crash backtraces, symbol
  files.
- [Mods](docs/modding.md): how interpreted mods work alongside compiled
  code.
- [Benchmarks](docs/benchmarks.md): what gets faster, and what does not.
- [Architecture](docs/architecture.md): how GDNC works inside.
- [Upgrading to a new Godot release](docs/UPGRADING.md).

## Design

The design and its decisions are in [requirements.md](requirements.md).

## Support GDNC

If GDNC helps your game, you can
[buy me a coffee](https://buymeacoffee.com/anomaleigh).

## Licence

GDNC is released under the [MIT licence](LICENSE), the same as Godot.
It includes code from [Godot](https://godotengine.org) and
[godot-cpp](https://github.com/godotengine/godot-cpp) (MIT), and ships
[zig](https://ziglang.org) (MIT); see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Platform support

Every platform Godot's official export templates support. "Run here" means a
compiled export was run there and matched the interpreted game; the
conformance suite (Godot's GDScript tests and GDNC's) passes where a count
is given, each test compared between a compiled and an interpreted export
made with Godot's official template. Checked against Godot 4.8 stable on
2026-12-14 (570 tests; Windows 572 tests; the iOS simulator on 2026-12-12,
546 tests).

| Platform | Architecture | Built | Run here | Conformance | Status |
| --- | --- | --- | --- | --- | --- |
| macOS | arm64 | yes | yes | 570/570 | done |
| macOS | x86-64 | yes | no (needs Rosetta 2) | — | built only |
| macOS | universal | yes | yes (arm64 slice) | — | done |
| Linux | x86-64 | yes | yes (Docker) | — | done |
| Linux | arm64 | yes | yes (Docker) | — | done |
| Linux | x86-32 | yes | yes (Docker, emulated) | 570/570 | done |
| Linux | arm32 | yes | yes (Docker, emulated) | 570/570 | done |
| Windows | x86-64 | yes | yes (Windows 11) | 571/572 | done |
| Windows | arm64 | yes | not yet | — | built only |
| Windows | x86-32 | yes | yes (Windows 11, 32-bit) | 571/572 | done |
| Android | arm64, arm32, x86-64, x86 | yes | no (no emulator installed) | — | built only |
| iOS | arm64 | device and simulator | yes (simulator) | 546/546 | done |
| visionOS | arm64 | device | no (no simulator installed) | — | built only |

"Built only" means the GDNC library is checked for its format,
architecture and dependencies (`tools/phase5_check.py`,
`tools/phase7_check.py`; for Android the library `gdnc build` writes, as an
Android export needs the Android SDK), but nothing ran it. Running those
builds needs the platform: a Windows arm64 PC, an
Android device or emulator, an Intel Mac, a Vision Pro or its simulator.

On Windows, `objects_by_pointer_freed.gd` is set aside: passing a freed object
to `add_child()` crashes Godot's own Windows build, interpreted too. There
the inline maths tests compare results with every NaN alike, as Godot's
Windows build can give a NaN another sign (requirements.md, the sign of a
NaN).

## Special Thanks

[AntzGames](https://youtube.com/@AntzGames) for his invaluable help, testing
and feedback during the development of gdnc.

## AI-Assisted Development

GDNC was developed with the assistance of Claude (Anthropic), used as an
agentic AI development partner throughout the project. Claude contributed
to the implementation, testing, debugging, and documentation, working
collaboratively under human direction and oversight.

All architectural decisions, design direction, and final development
decisions remain the responsibility of the project author.
