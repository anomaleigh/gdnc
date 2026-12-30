# How GDNC works

This is a map of GDNC for contributors: the parts, how a script flows
through them, and where to look for each. The reasons behind each decision
are in [requirements.md](../requirements.md); the files themselves open
with a header comment that goes into more detail.

## The idea in one paragraph

GDNC does not parse GDScript itself. Godot's own GDScript compiler parses
and analyses the script and then drives a *code generator* with calls like
"add a local", "write this operator", "call this method". Normally that
generator writes bytecode. GDNC swaps in a generator that **records** those
calls as an intermediate representation (IR). An **emitter** turns the IR
into C++ against [godot-cpp](https://github.com/godotengine/godot-cpp),
**zig** compiles and links it into a GDExtension library, and a **runtime
bridge** inside that library presents each compiled class to the engine as
a Script, so scenes, `preload()` and `set_script()` work unchanged. The
game runs on stock Godot export templates.

```
 .gd ──► Godot's parser and analyser ──► GDNCRecordingGenerator ──► IR
          (unchanged, in gdnc)              (compiler/modules/gdnc)
                                                                     │
 game library ◄── zig (compile, link) ◄── C++ ◄── emitter ◄──────────┘
 (+ runtime bridge, godot-cpp)
```

Using Godot's own front end means GDNC sees exactly what the interpreter
sees: the same types, the same errors, and the same constant folding.
Where a folded value depends on the machine that folds it (a property of a
preloaded resource with a script, which that script's code decides; a math
function's last bit, `**`, a NaN's sign, a float converted to an int out of
range), or on the build (a step only debug builds of the engine check and
refuse, such as a rotation about an axis that is not normalized),
compiled code computes it on the player's device, as the interpreter does
(`gdnc_fold.*`).
[tools/conformance.py](../tools/conformance.py) holds it to that, by running
Godot's own GDScript tests both ways and comparing the output.

## The parts

### The compiler: `gdnc` (`compiler/`)

`gdnc` is a headless Godot editor build with one extra module and eight
small engine patches. `tools/build_gdnc.py` builds it from the pinned Godot
source.

- `compiler/patches/`: hooks the compiler build needs, kept as small as
  possible. 0001 lets a module replace GDScript's code generator. 0002
  exposes static variable indices. 0003 switches off the GDScript
  behaviours that exist only in editor builds, so scripts compile as
  exported games run them. 0004 tells the module which expression each
  folded constant came from. 0005 keeps the editor's documentation
  threads from starting a thread as the compiler quits, which crashed it.
  0006 lets the module hide the editor's classes from GDScript's analyser,
  to learn how a script naming one fails to load in an export template.
  0007 tells the module which resources a script preloads and which
  scripts it depends on, in the order the engine loads them. 0008 keeps
  the project's own code from running in the compiler (static
  initialisers, autoloads), as none runs when Godot's editor exports a
  game; only the scripts of preloaded resources run, as constants can be
  read from them. It also notes which scripts each one's first compile
  named, which is what the compiled game loads with it.
  Games never run patched code.
- `compiler/modules/gdnc/`:
  - `gdnc_recorder.*`: the recording code generator. It forwards every call
    to the real bytecode generator too, so the script still works in the
    compiler.
  - `gdnc_ir.*`: the IR: per function, a list of operations on typed slots.
  - `gdnc_fold.*`: for a folded constant whose value depends on the
    machine, the engine calls that compute it (a recipe), checked here to
    give Godot's value bit for bit. Compiled code makes those calls on the
    device, once: when the script registers for an int, float or bool
    (unless its recipe holds an object, such as a preloaded resource), on
    first use for anything else. A step the engine checks in debug builds
    only gives the value Godot gave here in debug builds and is computed in
    release builds (`gdnc_debug_checks.gen.h`, from `mirror_check.py`).
  - `gdnc_self_members.*`: `self.x = v`, recorded as a lookup by name, made
    a plain write of the variable where that gives the same. Where code run
    since the function began may have freed or changed `self`, the emitter
    tests that first (`ScriptEmitter::running_self()`).
  - `gdnc_recursion.*`: which functions may call themselves: release builds
    count the depth of those, to stop where Godot does.
  - `gdnc_emitter.*`: IR to C++. One translation unit per script, plus a
    header for what other scripts may call directly. Typed values become
    plain C++ values; untyped ones stay `Variant`. A typed local array of
    bools, ints or floats that never leaves its function is a native buffer
    (`gdnc::NativeArray`), made into an `Array` only for errors and the
    debugger. An untyped local whose every value is an int, a float, a bool
    or one plain value type (a vector, a Rect2, a Color, a Plane, a
    Quaternion), never beside a Variant in an operator, is typed as if
    declared (`infer_local_types()`); `max()`, `min()` and `clamp()` of one
    number type give that type, `lerp()` of two a float, and a value's
    member its member's type. Calls between compiled
    scripts are direct C++ calls where the types allow. The work is split
    by job across `gdnc_emitter_*.cpp` (values, operators, calls, members,
    flow, and loops that compute several elements at a time in
    `gdnc_emitter_parallel.cpp`), around the `ScriptEmitter` class in `gdnc_emitter_internal.h`.
  - `gdnc_names.*`: which names a release build must keep (anything looked
    up by name at run time) and which it can strip.
  - `gdnc_report.*`: the fallback report (`gdnc report`): code that stays
    on `Variant`, with typing suggestions.
  - `gdnc_compiler.*`: the `GDNCCompiler` singleton that ties these together
    for scripts.
- `compiler/tools/gdnc_cli.gd`: the command line (`dump`, `emit`, `report`,
  `build`, `symbolize`, ...). `gdnc build` is what an export runs: it emits
  C++ for every script, compiles it with zig in parallel (caching objects
  in the project's `.godot/gdnc/`), links against the prebuilt runtime,
  strips release builds, and writes symbol files.

### The runtime bridge (`bridge/src/`)

The bridge is compiled into every game library, together with godot-cpp.
It is inert unless the game was exported with GDNC (the `gdnc` feature tag)
or run with `-- --gdnc` (or `GDNC_RUN_COMPILED=1` in the environment).

- `class_info.h`: the contract between generated code and the bridge. Each
  script is described by a static `ClassInfo`: its base class, member
  storage, and properties, methods and signals as function pointers.
- `gdnc_loader.*`, `gdnc_script.*`, `gdnc_instance.*`, `gdnc_language.*`:
  a script language whose scripts are compiled. The loader answers for
  every script path under `res://` (`.gd`, and `.gdc` in exports), so
  nothing that refers to a script needs to change; scripts from elsewhere
  (mods in `user://`) stay with GDScript.
  Built-in scripts are the exception: the export replaces them with
  stand-ins saved as compiled scripts (`GDNCScript::make_stand_in()`), and
  Run Compiled loads their files from a pack the compiler writes
  (`write_builtin_overlay()` in `compiler/modules/gdnc/gdnc_compiler.cpp`).
- `gdnc_runtime.h`: helpers generated code calls: error reporting the way
  the interpreter reports errors, cached method binds, packed array access,
  and so on. It is in parts by subject (`gdnc_runtime_*.h`), each including
  the one before; what is not inline is in `gdnc_runtime_*.cpp`, and
  `gdnc_runtime_layout.cpp` checks at start-up that this engine keeps its
  values where the inline code reads them.
- `gdnc_coroutine.*` (`await`), `gdnc_callable.*` (lambdas and bound
  methods), `gdnc_utility.cpp` (GDScript's own utility functions, ported,
  since extensions cannot call into the GDScript module).
- `gdnc_debugger.*`: Godot's debugger and profiler on compiled debug
  builds.

### The editor plugin (also `bridge/src/`)

The same library, loaded in the editor, adds:

- `gdnc_export_plugin.*` and `gdnc_export_build.*`: Godot's Export
  button compiles the scripts, ships the library and leaves the `.gd` files
  out;
- `gdnc_export_template.*`: refuses an export whose template was not built
  from the editor's Godot commit;
- `gdnc_toolchain.*`: finds the toolchain or downloads it (a host pack,
  then a runtime pack for each target as exports need it);
- `gdnc_editor_plugin.*`: the **Run Compiled** button;
- `gdnc_progress.*`: runs an export's or Run Compiled's download and
  compile on a thread, with a small progress window, so the editor never
  stops responding. Its Cancel button stops a download at once, and a
  compile through `gdnc build --stop-file` between compiler runs; a
  compiler still running ten seconds later is ended
  (`gdnc_toolchain.cpp`, `BUILD_KILL_MSEC`). A compiler whose editor is
  killed ends itself (`gdnc build --parent-pid`,
  `GDNCCompiler::exit_with_parent()`).

### The toolchain (`tools/package_toolchain.py`, `tools/zig_build.py`)

Everything an export needs, in one folder: `gdnc`, `gdnc_cli.gd`, zig,
the runtime headers, link flags per target, and for each target the
prebuilt runtime (godot-cpp plus the bridge, as a static library).
`zig_build.py` builds godot-cpp and the bridge with zig for every target,
from any host, without SCons. That is why one machine can export Windows,
Linux, macOS and Android games. Android links against the part of the NDK
a link needs (its sysroot), which the Android runtime packs carry. iOS and
visionOS are the exception: zig's C++ headers clash with their SDKs, so
those targets build with Xcode's clang, on a Mac. The web builds with
Emscripten, which developers install.

**The web engine games link into** (`tools/build_web_engine.py`,
`bridge/web_engine/`). Between two WebAssembly modules each call is costly,
so a release web export is one module: Godot's own web engine, built from
the pinned source with one small module (`gdnc_linked`) that registers the
bridge as an extension, linked with the game. Building and optimising the
engine is done once per release, and its native code travels in the web
runtime packs (`engine/`); an export only compiles the scripts and joins the
two (`gdnc build --web-template`). The export plugin gives the result to
Godot as the preset's template for that export alone. The `.gdextension`
names the `web_noextensions` feature in `exclude_tags`, so that engine does
not also look for the library as a file. Exports that cannot link
([exporting.md](exporting.md#web-exports)) ship the library as a side module.

**Long loops on the web** (`ScriptEmitter::close_loop()`,
`gdnc::run_loop()`). A browser starts a function in code it compiled
quickly and moves to optimised code only at a later call, so one long loop
would run unoptimised to its end. Web release builds run the outermost
loop of a function in batches of passes, each a call. Left whole: loops
over containers or up to a container's size, loops known to be short, and
loops in functions that `await`.

Releases publish the folder as packs: a host pack per OS
(`gdnc-host-<Godot version>-<host>.zip`) and a runtime pack per target
(`gdnc-runtime-<Godot version>-<target>.zip`). See
[exporting.md](exporting.md#the-toolchain). Releases also publish the addon
a project installs (`gdnc-addon-<Godot version>.zip`,
`tools/package_addon.py`): `addons/gdnc/gdnc.gdextension` and the bridge
for each editor host, as one library for the editor and one for games it
runs, picked by Godot's `editor_hint` and `editor_runtime` feature tags.
Exports write their own `template` libraries beside them, after the first
adds their lines to the `.gdextension` (`add_export_libraries()` in
`gdnc_toolchain.cpp`), which names only the files the addon ships.

## Following one script

1. **Export starts.** `compile_scripts()` (in `gdnc_export_build.cpp`)
   finds the toolchain and runs `gdnc build` for the preset's target and
   configuration.
2. **Record.** `gdnc` loads the project and compiles every script the
   export ships with Godot's GDScript compiler (the others are hidden
   from it: `bridge/src/gdnc_export_files.h`). The recorder captures each function as IR.
3. **Emit.** The emitter writes `script_<n>.cpp` and `.h` for each script
   (`<n>` is an id from the script's path, so adding a script changes no
   other script's files). When symbol files are written (every export
   writes them), `#line` markers map the code back to the `.gd` lines, so
   debuggers and crash reports show GDScript lines.
4. **Build.** zig compiles the C++ and links it with the runtime into
   `libgdnc.<platform>.<config>...`, at the path the project's
   `.gdextension` names. Some targets are bundles of several builds
   (`BUNDLES` in `gdnc_cli.gd`): macOS universal joins arm64 and x86-64
   into one fat Mach-O file, and iOS and visionOS write the device and
   simulator builds as one `.xcframework`.
5. **Package.** Godot's own export ships the library. GDNC's export plugin
   drops the `.gd` files (leaving a file with no code for each, so a listing
   of the folder is unchanged), replaces built-in scripts with stand-ins, and
   adds the `gdnc` feature tag.
6. **Run.** The game loads the library. The bridge registers each
   `ClassInfo`, and its loader serves a compiled `GDNCScript` wherever a
   project script (`res://*.gd`) is loaded.

## Where to start reading

- A GDScript feature compiles wrongly: write a conformance test in
  `tests/conformance/gdnc/`, then look at `gdnc dump` (the IR) and
  `gdnc emit` (the C++) for it.
- Something about scripts as objects (properties, signals, inheritance):
  `class_info.h`, then `gdnc_instance.cpp`.
- Exports and the toolchain: `gdnc_export_build.cpp`, then
  `gdnc_cli.gd`'s `build`.
