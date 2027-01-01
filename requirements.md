# GDScript Native Compiler (GDNC) — Requirements

**Status:** Source of truth for the project; phases 1–7 are done, Phase 8 is ongoing (§9)
**Last updated:** 2026-12-29
**Baseline:** the one pinned Godot release (§4.4), named in the README

GDNC is an independent GDScript compiler plus a Godot editor plugin. It compiles an existing Godot game's GDScript into native code at export time, without a custom Godot editor, engine or export templates.

---

# 1. Objectives

## 1.1 Primary objective

Compile ordinary GDScript into native code so that exported games:

- contain no original GDScript source, and
- run script code faster than the interpreter, and never slower on desktop and mobile (§6).

## 1.2 Essential requirements

| ID  | Requirement                                                                 | Priority  |
| --- | --------------------------------------------------------------------------- | --------- |
| R1  | Users need no custom Godot engine, editor or export templates               | Essential |
| R2  | No Java or other external runtime dependency in the shipped game            | Essential |
| R3  | Original GDScript source is not shipped in exports                          | Essential |
| R4  | Script execution is measurably faster than the interpreter, typed or untyped, and never slower on desktop and mobile (§6) | High |
| R5  | All-or-nothing: every runtime script in an export is compiled (see §2)      | Essential |

## 1.3 Further objectives

- Target one pinned Godot release at a time, moving to each new release as it ships (§4.4).
- Work with existing projects without restructuring them.
- Support every platform Godot's own export templates support, as far as the platform allows (Phase 7): Windows, Linux, macOS, Android, iOS, visionOS and the web.
- Integrate with the Godot editor.
- Support automated command-line compilation (CI).
- Report compiler errors against the original `.gd` file and line.

## 1.4 Non-goals (v1)

- Mixing compiled and interpreted scripts in one export.
- Console platforms. Godot ships no console export templates; console ports use the platform holders' SDKs, which are under NDA.
- Running `@tool` scripts compiled inside the editor (the editor always runs them interpreted; exports compile them like any other script).
- Mods extending or overriding compiled classes (permanent non-goal; mods use a game-defined API instead, see §7.1).
- Supporting several Godot minor versions at once.

---

# 2. Core decision: all-or-nothing compilation

Decided: from day 1, an export is either fully compiled or not compiled at all.

## 2.1 Development vs export

- **During development** the project runs in the editor with the normal GDScript interpreter. Editing, hot reload and debugging are unchanged.
- **At export** every runtime `.gd` script, including scripts in third-party addons, is compiled into one native module per target platform. No `.gd` file is shipped.

## 2.2 Consequences

- No interop between compiled and interpreted scripts (no cross-language inheritance or shared state). This removes a major risk.
- The compiler sees the whole program, which enables whole-program optimisation (§6) and name stripping (§7).
- **There is no fallback.** If any script uses an unsupported feature, the export fails with a clear error: file, line, feature, and a suggested workaround where one exists.

## 2.3 Explicitly rejected patterns

Project scripts never run interpreted. Where the compiler can see a pattern that would need the interpreter for a project script, it fails the export with an error:

- Loading a `.gd` path of the project that is not part of the compiled set (a `load()` of a constant path). A path computed at run time is refused by the loader, by name (`GDNC: no compiled script for <path>`), and never interpreted. A path with no file in the game (a script the export preset leaves out, a typo) fails as it does interpreted.
- Any other pattern that needs the interpreter for project scripts.

Scripts the game creates at run time from source (`GDScript.new()`, `source_code`, `reload()`) are not project scripts: they run interpreted, as mods do (§7.1), and the project's own scripts stay compiled. (Decided 2026-11-27, to keep GDNC 1:1 with GDScript.)

**Known difference: the sign of a NaN.** A NaN's sign means nothing, and IEEE 754 leaves it to the CPU and the compiler; only binary serialisation (`var_to_bytes()`, files, the network) can see it, while printing, comparisons and `is_nan()` cannot. Godot's own builds already disagree on it (its Windows x86-64 and x86-32 builds serialise some results differently, and so do its x86-64 Linux debug and release builds). Every number other than a NaN is the same, bit for bit. One case differs in compiled code:
- *Two NaNs meeting in a sum, on Windows and x86-64 Linux.* When both operands of an addition are NaNs of opposite signs, x86 keeps the first one's sign, and a compiler may write `a + b` as `b + a`. Godot's Windows build (MinGW GCC) and its x86-64 Linux build (GCC) order the sums in dot products and in bases and transforms applied to vectors, AABBs, bases and transforms differently from compiled code, and the Linux build also those in some Vector2, Vector3 and Color methods (`project()`, blending), so there the result's sign can differ. Elsewhere, operations on run-time values give the same NaN both ways. `tests/conformance/gdnc/inline_*.gd` check every result's bytes; on Windows and x86-64 Linux they compare them with every NaN alike, so every other bit is still checked there.

**Known difference: a failed step's value in release builds.** Where GDScript knows a value's type, it gives the value a typed slot, which may be a temporary of an untyped expression's step (`var x = flags[i]`, `var d = v.distance_to(b)`). When that step fails (an index out of range, a method given an argument of the wrong type...), debug builds stop with the error, compiled and interpreted alike. Release builds report the error and carry on: the interpreter leaves null in the slot, since nothing checks the slot's type there, while compiled code holds the type's empty value (`0`, `false`, `Vector2(0, 0)`, `""`, `[]`, `{}`). So only code that keeps running after an error, in a release build, can tell them apart. (Decided 2026-12-11: documented, not emulated, since holding null would make every typed slot a Variant. Since 2026-12-26 also for the types held in a Variant, such as `String` and `Dictionary`: using null as one crashes, in Godot's release interpreter too.)

**Known difference: a constant read from a resource, after its script is reloaded.** GDScript folds `const SPEED = preload("res://data.tres").speed` as it compiles the script, so `reload()` on a script, in a running game that has changed the resource since, gives the constant the resource's new value. Compiled code keeps the value it had: a constant is part of the code. Only a game that both changes a preloaded resource and calls `reload()` on a script holding a constant read from it can tell. (2026-12-23: documented, not emulated, since every constant read from a resource would have to be looked up as the game runs.)

**Constants whose folded value depends on the machine.** Godot folds constant expressions when it compiles a script, which the interpreter does on the player's device. Some values depend on the machine: a math function's last bit comes from the platform's math library (`sin()`, `pow()`, `**`, `ease()`, constructors taking an angle, `lerp()` of rotations), a NaN made by an invalid operation (`inf - inf`) takes its sign from the CPU (x86 sets it, ARM does not), and a float converted to an int out of range gives what the CPU gives (x86 the lowest int, ARM the nearest one). Compiled code computes these on the device too, with the engine calls Godot's analyser makes, so they match the interpreter on every machine, whatever machine built the game. (Decided 2026-12-06: before, compiled code held the build machine's values.)

**Scripts naming the editor's, a missing add-on's or another platform's classes.** Export templates have no editor classes (`EditorInterface`, `EditorPlugin`...), some lack engine classes others have (OpenXR's on the web, iOS and visionOS; `RenderingDevice` and what needs it on the web), and a GDExtension with no library for the platform exported to has none of its classes or singletons there, so in such a game a script that names one fails to load: GDScript's analyser prints its errors and `load()` returns a script that cannot be instantiated, while a game run from the editor, which has them, loads it. A script that depends on one that fails (a `preload()`, its `class_name`) fails in turn, "Failed to compile depended scripts.", with its static variables at their defaults and its static initialiser not run, but its functions run; the one that failed first has no functions, static variables or inner classes' members, so using one is an error, and a script that extends it fails to load as it does. Compiled games do the same, with the same errors: the compiler analyses each script again with the editor's classes hidden, and with each set of the add-ons' and those platform-dependent classes hidden (engine patch 0006), and the compiled script fails to load with the errors for the classes its engine lacks. Known limits: methods and properties the editor adds to ordinary classes are not hidden; nor is a class named in `@export_node_path`; a script naming more than four of those groups (an add-on, or OpenXR...) fails where all of them are missing, but loads where only some are.

**Known difference: a script still loading.** In a circle of scripts whose static variables' initial values read each other, GDScript may run one's initialiser before it has compiled another it reads: it then reports "Invalid access to property or key" or "Nonexistent function" on a `GDScript`, and stops that initialiser. Compiled scripts are all there from the start, so GDNC gives the other's static variable (its type's empty value until set) or calls its function, and goes on. Only code that GDScript reports an error for differs. And where such a circle can be entered at more than one script, the order its scripts initialise in depends in GDScript on which one the game loads first; GDNC uses the order from the autoloads, the main scene, then the scripts no other script names.

**Known difference: static variables as the game quits.** GDScript releases the static variables of every script, one script after another, once the game's nodes are gone. An object freed then whose code (`_notification()` with `NOTIFICATION_PREDELETE`) reads a static variable already released gets the error "Static variable does not exist anymore" and its function stops; Godot calls that order arbitrary and advises emptying such variables first. A compiled script reads an empty value of the variable's type there and goes on.

**Known difference: an object only a `match` or a loop without a pass holds.** The value of `match make_object():` or `match [a, b]:` is a temporary, and so is the object of `for x in MyIterator.new():`. When the first branch is not taken, or the loop makes no pass, GDScript leaves it on its stack until another statement happens to need the same place, or the function returns; compiled code may release it at a later statement than GDScript, never after the function returns. A `match` on a variable, or a loop over one, has no such temporary.

**Known difference: a parameter with the last reference.** In `use(member)`, where `use()` (or code it calls) then writes another object to `member`, the parameter holds the old object's last reference. GDScript releases a function's parameters before its variables; a compiled function that never writes to the parameter releases it just after them, still before the caller goes on.

**Known difference: a lambda in a list it holds.** A lambda put in an array or dictionary it captured keeps itself alive for good, in GDScript as compiled. GDScript's lambda also keeps its script, so quitting lists one more resource still in use; compiled code leaves only the objects.

**Known difference: a script loaded as `x.gdc`.** Godot's export stores `x.gd` as `x.gdc`, and a game that finds that name by listing a folder can load it: GDScript then has two separate scripts, each with its own static variables. Compiled, they are also two script objects, but share their static variables, and `is` accepts an object of either.

**Known difference: new source for a project script.** Setting a project script's `script/source` property makes GDScript reload it from that text, compiling new code in the running game, which a compiled game has no compiler to do. GDNC keeps the text (the script returns it, as after setting `source_code`, which does not reload) and reloads the script as it is: the same code, its static variables started again.

## 2.4 Required tooling (because dev and export behave differently)

- **"Run compiled" in the editor:** compile the project and launch it with the compiled module.
- **Differential test harness:** run a project interpreted and compiled, and compare output and observable state. This is the main defence against semantic drift.
- **Conformance baseline:** Godot's own GDScript test suite (`modules/gdscript/tests/`) is run compiled and compared with the interpreter. The supported subset (§5) is measured against it.

---

# 3. Architecture

Three components.

## 3.1 Compiler (`gdnc`)

A standalone command-line tool, used at build time only.

- Reads all `.gd` sources in the project.
- Parses and analyses them with Godot-accurate semantics.
- Performs whole-program analysis and generates native code.
- Produces one native module per target platform, plus an unshipped symbol map (§7).
- Produces the performance fallback report (§6.6).

**What users install vs what GDNC builds:**

- **Users** keep their normal, unmodified Godot editor, engine and export templates, and never build Godot. They receive `gdnc` as a ready-made executable (one per developer OS: Windows, Linux, macOS), together with the editor plugin and runtime bridge. The plugin runs `gdnc` at export; CI runs it from the command line.
- **Internally**, under D1-A, `gdnc` is a headless Godot binary with the GDNC compiler module built in, plus eight minimal engine patches (`compiler/patches/`): a code-generator factory hook in `GDScriptCompiler` (`0001-gdscript-codegen-factory.patch`), since Godot always creates its own bytecode generator, so no module can observe code generation without it; and read access to a script's static variable indices and types (`0002-gdscript-static-variable-indices.patch`); and compiling as exported games run, with the editor-only GDScript behaviours switched off (`0003-gdscript-export-semantics.patch`, Phase 7); and which expression each folded constant came from (`0004-gdscript-constant-observer.patch`); and no editor documentation thread started as the compiler quits, which crashed it (`0005-editor-help-shutdown-thread.patch`); and a hook hiding classes from GDScript's analyser, to find how a script fails to load in an export template, which has no editor classes (`0006-gdscript-analyzer-class-hook.patch`); and which resources a script preloads and which scripts it depends on, in order (`0007-gdscript-load-order-observers.patch`); and none of the project's code run while compiling, but the scripts of preloaded resources, which constants can be read from (`0008-gdscript-only-compiling.patch`). While nothing is recording, the hook does nothing (checked by `tools/spike2_check.py`). It exists only in GDNC's compiler build. The GDNC project builds it from Godot source in its own CI and ships the result. It is a custom Godot build used purely as a compiler; it never runs anyone's game. R1 (no custom engine for users) therefore holds.
- **Consequences:** `gdnc` is a fairly large binary; each `gdnc` release matches one Godot release and compiles projects for it (see the versioning policy in §10); building Godot is part of GDNC's CI, never a game developer's.

## 3.2 Runtime bridge (GDExtension)

Loaded by an ordinary Godot installation of the pinned release and shipped with the game.

- **Chosen approach: a custom script language through GDExtension** (`ScriptLanguageExtension`, `ScriptExtension`, script instances). Other projects already use these interfaces to attach custom scripts to nodes in a stock editor. Generating plain GDExtension classes (the alternative) breaks `extends "res://x.gd"`, scene script references and inspector behaviour, so it is rejected.
- Registers a `ResourceFormatLoader` ahead of the built-in loaders, so existing `res://*.gd` references in scenes and resources resolve to compiled scripts. Scenes do not need rewriting, except those with built-in scripts (GDScript sub-resources): the export replaces each built-in script with its compiled class while Godot's export customizes the file (so other export plugins still see it), and Run Compiled loads such files rewritten from a pack the build writes, over the project's own.
- Loads the compiled module and connects compiled scripts to Godot objects: lifecycle, properties, methods, signals, engine callbacks, global classes (`class_name`) and autoloads.

## 3.3 Editor plugin

Editor-only. Written in C++ inside the runtime bridge, not GDScript (decided in Phase 5). A GDScript plugin would be `.gd` files that an all-or-nothing export has to compile, and its export plugin would run after Godot's GDScript exporter has already packed the sources.

- Export options (§8.3; debug or release follows the preset) and editor settings for the toolchain (`gdnc/toolchain/path`, `gdnc/toolchain/download_url`).
- "Run compiled" action.
- Runs the compiler and shows its errors, each naming the `.gd` file and line, in the export log.
- `EditorExportPlugin`: runs the compiler for each export preset, excludes `.gd` files, and builds the game's library (the bridge and the compiled scripts).

---

# 4. Technology

| Area                 | Choice                                    | Status   |
| -------------------- | ----------------------------------------- | -------- |
| Implementation       | C++, same standard as Godot (see 4.2)     | Decided  |
| Godot target         | One pinned release, with matching `godot-cpp` (§4.4) | Decided  |
| Runtime interface    | GDExtension script language               | Decided  |
| Build system         | SCons (see 4.2)                           | Decided  |
| Editor integration   | C++ editor plugin in the runtime bridge   | Decided  |
| Build glue / CI      | Python                                    | Decided  |
| GDScript frontend    | See D1                                    | Decided (D1-A) |
| Code generation      | See D2                                    | Decided (D2-A) |
| Cross-compilation    | See D3                                    | Decided (`zig cc`) |

## 4.1 Key decisions (decided 2026-11-26)

**D1. How the compiler obtains Godot's parser and analyser.**
Godot's GDScript parser and analyser are internal engine code that depends heavily on `ClassDB`, `Variant`, `ScriptServer`, `ResourceLoader` and `GDScriptCache`.

- *Option A (**decided**):* build `gdnc` as a headless Godot binary with a custom engine module, used only at build time. We get exact parser and analyser behaviour and real type information, with nothing to port or keep in sync. Users still run an unmodified engine and editor, so R1 holds for users. The cost: the build-time tool is compiled from Godot source.
  - **Frontend approach:** implement GDNC's back end behind Godot's GDScript code-generator interface (the one the bytecode generator implements). Godot's own compiler does parsing, analysis and code-generation decisions, and GDNC records the resulting instructions into its IR and emits C++. The compiled code then follows exactly the same rules as the interpreter (types, operators, conversions). This greatly reduces the "reproducing GDScript semantics" risk.
  - **Trade-off:** the recorded instructions are low-level (close to what the VM executes; loops become jumps). That is fine for a C++ compiler. Whole-program optimisations (§6.2) use class and call information, which the build-time tool also has.
  - **Consequences:** `gdnc` is a Godot module, so it must use Godot's C++ standard, conventions and SCons build (§4.2).
- *Option B:* extract and port the parser and analyser (~15k lines) onto a shim, with type data from `extension_api.json`. Standalone, but a fork that must be re-synced every Godot release. (Would allow C++20 and CMake, but loses exact semantics.)

**D2. Code generation.**

- *Option A (**decided**):* translate GDScript to C++ against `godot-cpp`, then compile it with a bundled C/C++ toolchain. The generated code is readable and debuggable, the C++ compiler does the optimising, and there is much less to build.
- *Option B:* custom IR plus a direct LLVM backend. More control, much more work. Only worth reconsidering if Option A's compile times become a problem.

**D3. Toolchain and cross-compilation.**

- *Decided:* bundle `zig cc` (Clang-based) as the build-time toolchain. It cross-compiles Windows, Linux, macOS and Android binaries from any host; iOS and visionOS build with Xcode's clang on a Mac (zig's C++ headers clash with their SDKs), and the web with Emscripten (zig cannot build its side modules). It is a build-time tool only, so R2 is unaffected.
- Signing: see §8.6. Games are signed by their developers through Godot's normal export; GDNC only signs its own `gdnc` tool and toolchain for release.

## 4.2 Languages and build

| Part                 | Language            | Build  | Reason                                                     |
| -------------------- | ------------------- | ------ | ---------------------------------------------------------- |
| `gdnc` compiler      | C++                 | SCons  | A Godot engine module under D1-A                           |
| Runtime bridge       | C++ (`godot-cpp`)   | SCons (development); zig (D3) in exports | Standard GDExtension route |
| Generated game code  | C++ (`godot-cpp`)   | Bundled toolchain (D3) | Output of D2-A                             |
| Editor plugin        | C++ (in the bridge) | —      | Godot's normal editor plugin route; editor-only (§3.3)     |
| Build glue / CI      | Python              | —      | SCons is Python                                            |

- **C++ standard:** whatever standard the pinned Godot builds with (C++17 when checked against its `SConstruct` and `godot-cpp`'s build files on 2026-11-26; the upgrade procedure rechecks it). The runtime bridge and generated code use the same standard, so there is one rule everywhere.
- **Build system:** SCons, because Godot modules require it. `godot-cpp` supports SCons, so the bridge's development build uses it too; exports build the bridge with zig (`tools/zig_build.py`).

## 4.3 Open source and code quality

GDNC is released publicly on GitHub as open source for the Godot community. The code is written for outside readers and contributors from the first commit, spikes included:

- **Readable over clever.** Clear names, small focused files, no dead or commented-out code.
- **Commented for newcomers.** Every file opens with a short header explaining what it is for and how it fits into GDNC. Every non-obvious decision has a comment saying *why*, especially workarounds for engine behaviour, with a link to the relevant Godot source or issue where possible.
- **Follow upstream conventions.** C++ follows Godot's style (`.clang-format` taken from Godot) and `godot-cpp` idioms. GDScript follows the official GDScript style guide. Python follows PEP 8.
- **Tested.** Every feature comes with a test or harness check; `tools/regress.py --level quick` passes before each merge.
- **Contributor documentation** before the public release: `README.md`, `LICENSE`, and an architecture overview.
- **Licence:** MIT (`LICENSE`). It matches Godot and `godot-cpp`.
- **Generated game code** stays readable in debug builds, with comments mapping it back to GDScript source lines. This helps users debug and helps contributors review the code generator.

## 4.4 Upgrading to new Godot releases (decided 2026-11-27)

Moving GDNC to a new Godot release (beta to stable, a patch release, or the next minor version) must be a routine, mostly mechanical change, measured in days rather than weeks.

- **One pin.** The pinned Godot version is the `thirdparty/godot` submodule commit. Everything else derives from it (`tools/godot_version.py`): the version number from Godot's own `version.py`, and the release status from `godot-cpp`'s API header:
  - the `godot-cpp` API version,
  - the version strings the harnesses expect,
  - the export-template folder.
  
  `godot-cpp` is pinned to the commit synced with that Godot commit, and a check fails the build if the two disagree. When `godot-cpp` has no sync for a release whose extension API did not change (common for release candidates), it stays on its last sync and `godot_release.txt` names the release status; the build then proves the API unchanged (docs/UPGRADING.md, step 2).
- **A small, stable engine surface.**
  - The runtime bridge uses only the public GDExtension interface.
  - The compiler uses the GDScript parser, the analyzer and the code-generator interface.
  - Engine patches are limited to tiny hooks. Each one is listed, with why it exists, in `compiler/patches/`.
  - Patches 0001 and 0002 are candidates for upstreaming: a code-generator factory hook and a static-variable accessor in Godot would make them unnecessary.
- **Fail loudly, not silently.**
  - The recording generator forwards every call to Godot's real bytecode generator, so changes in how Godot compiles flow through automatically.
  - A new or changed code-generator method breaks the build (pure virtual), instead of being silently ignored.
  - A patch that no longer applies stops the build.
- **Tests are the upgrade gate:** the spike harnesses, the golden IR and C++ files (`tests/ir/`, `tests/emit/`), `tools/mirror_check.py`, `tools/hotpath_check.py` (the machine code of the runtime's inline fast paths), the conformance suite (§2.4) and the benchmarks. A diff in the golden IR shows exactly what changed in Godot's compiler.
- **Documented procedure:** `docs/UPGRADING.md` lists the steps and the checks. Steps that upgrades show we repeat get scripted (`tools/godot_version.py`, the API check in `tools/build_gdnc.py`).
- **Support policy:** each GDNC release supports one Godot minor version, and GDNC keeps releases for the current and the previous one available at the same time (decided 2026-11-30): when Godot 4.9 ships, GDNC for 4.8 and GDNC for 4.9 are both published. Main moves to the new version; the previous one gets a maintenance branch (`godot-4.8`), to which fixes and improvements are carried over, each checked on that branch before its release. The release workflow already publishes a rolling release per Godot version (`godot-<version>`), which the editor downloads for the Godot it runs in. Godot versions older than 4.8 are not supported.
- **Not built yet:** a scheduled CI job builds against Godot's latest beta or master and reports breakage early.

---

# 5. Language support

Because there is no fallback (§2.2), the supported language decides which projects can be exported, and error messages must make any limit obvious.

Status: **full coverage.** Every GDScript feature compiles; nothing in Godot's own GDScript runtime tests is refused, and every one of them gives the same output and the same runtime errors, word for word, compiled and interpreted (`tools/conformance.py`, which compares error messages too).

| Feature                          | Status |
| -------------------------------- | ------ |
| Variables and constants          | Full   |
| Functions and return values      | Full   |
| Static typing                    | Full   |
| Conditionals and loops           | Full   |
| `match`                          | Full   |
| Arrays and dictionaries          | Full   |
| Typed arrays / dictionaries      | Full   |
| Classes and inheritance          | Full   |
| `class_name` global classes      | Full   |
| Autoloads                        | Full   |
| Signals                          | Full   |
| Godot API calls                  | Full   |
| Properties, setters/getters      | Full   |
| Enums, static variables/funcs    | Full   |
| Annotations (`@export`, `@onready`, `@rpc`, …) | Full |
| Coroutines / `await`             | Full   |
| Lambdas and callables (including utility functions, constructors and engine static methods as values) | Full |
| Inner classes                    | Full   |
| Dynamic (untyped) code, engine classes as values | Full |
| Scripts created at run time      | Run interpreted (§2.3) |
| `@tool` scripts                  | Interpreted in the editor, as always; compiled like any script in the game |

Known differences that remain, because the engine gives an extension no way to match them: compiled scripts are `GDScript`s to compiled code (`get_class()`, `is_class()`), but the engine itself (its messages, the remote inspector, and interpreted code such as mods) sees `GDNCScript`; containers typed `GDScript` are typed `Script` (`get_typed_class_name()` says `Script`); a non-static function of a script named like a method of the script object (`get_path()`), called on the script through a Callable or by interpreted code, runs that method, where GDScript refuses the call (compiled code calling it by name is refused, as GDScript refuses it); backtraces are headed "GDNC backtrace"; Godot's debugger cannot evaluate expressions in compiled builds, and its locals view lists every local of the function. §2.3 lists more.

## 5.1 Semantics that must match the interpreter

- Runtime errors (null access, invalid calls, type errors) log an error and abort the current function, and the game keeps running, as the interpreter does.
- Object lifetimes and reference counting.
- Variant conversion rules and operator semantics.
- Property get/set and setter/getter invocation, including from the inspector, animations and `get()`/`set()`.
- Engine callbacks: `_ready`, `_process`, `_physics_process`, `_input`, `_notification`, etc.
- Script stack traces and error locations refer to original `.gd` files and lines in every build; native crash backtraces of release builds resolve through the symbol files (§7).

---

# 6. Performance

Compiled code gains most where the compiler knows types and call targets in advance, but it must never be slower than the interpreter anywhere, typed or untyped. The design maximises that knowledge, makes the untyped paths fast too, and is honest about where gains are smaller.

**The web is the one exception** (decided 2026-12-15). Calls into the engine cost more in WebAssembly, so the guarantee does not cover code that does little but call the engine. Since 2026-12-16 release exports link the game into the engine, which makes those calls cheaper than with the library beside it, a module of its own. Real games still gain several times over. `docs/benchmarks.md` has the figures; a change must not make them worse.

## 6.1 Typed-first code generation

- Code generation is designed around **native typed values, with Variant as the fallback**, not the other way round. This must be built in from Phase 2; it is hard to add later.
- Use the analyser's inferred types (e.g. `var x = 5`, engine method return types, `for i in range(n)`), not only explicit annotations.
- **Guarded fast paths:** where a value is probably a particular type, emit a cheap type check with a native fast path and a generic Variant fallback. Behaviour stays identical.

## 6.2 Whole-program optimisation (enabled by §2)

- **Devirtualisation:** call methods directly when nothing overrides them, which allows inlining.
- **Members as native struct fields**, not a property map. One generated lookup table handles engine-side access by name.

## 6.3 Engine calls

- Cache method binds and `StringName`s once per call site, on first use.
- Call engine methods with `ptrcall` (native argument passing) instead of Variant-based calls.
- Use `godot-cpp` inline math types (`Vector2/3`, `Transform3D`, …).
- Read Variants, Strings, Arrays, Dictionaries and packed arrays in the engine's memory, each layout checked when the library loads, with engine calls as the fallback (watched on upgrades by `tools/mirror_check.py`).

## 6.4 Engine → script boundary

Calls from the engine into scripts (`_process`, signals, …) always arrive as Variants. Minimise the cost:

- Dispatch through a table keyed by the interned `StringName`'s identity, built when the module loads, so no name is hashed per call.
- Convert arguments once, then run native code.

## 6.5 Low-level

- Avoid reference-count churn (borrow arguments, move temporaries).
- Intern constant strings once, on first use.
- Release builds: clang's `-O2`, all zig passes on for `-O3` too (a real `-O3` was measured and not adopted: `docs/benchmarks.md`). LTO and PGO were considered and not adopted: zig cannot do them for every target.
- Keep the null checks GDScript semantics require; drop debug-only checks in release.

## 6.6 Managing expectations

Expected outcome, stated honestly to users:

- Typed code doing heavy computation: the largest gains.
- Untyped logic: clear gains, smaller than typed code's.
- Code that mostly calls the engine: smaller gains, since the engine's own work dominates.
- On desktop and mobile, nothing slower than interpreted. The README and `docs/benchmarks.md` give the measured figures.

Required tooling:

- **Fallback report:** at compile time, list every function and line that uses dynamic Variant code, with suggestions (e.g. "add `: float` here").
- **Optional strict mode:** `--strict` makes every fallback-report finding an error (`gdnc report`, `emit`, `emit-all`); a command-line option, not an export option.
- **Benchmark suite from Phase 1**, published by category: typed maths, untyped logic, engine-heavy code, and real-project frame times, each interpreted vs compiled.
- **Early typing audit:** run the analyser over the test projects to measure how much code falls back to Variant, before writing codegen.

---

# 7. Source protection

Goal: make recovering the original logic much harder. Native compilation is not perfect protection, and the project must not claim it is.

- **Release builds:** remove symbols and debug info, and use hidden symbol visibility by default.
- **Keep only the names something looks up at run time.** Real names are kept for engine callbacks, stored and exported variables, signals, `class_name`s and inner classes, names the scripts use by name or as String/StringName/NodePath constants, and every name in scenes, resources and `project.godot`. Everything else (functions and variables only the scripts' own code uses directly, all locals) is dropped. Dynamic name construction (e.g. `call("on_" + x)`) is detected and handled conservatively; more aggressive removal is opt-in (**Strip Names Aggressively**, `gdnc/strip_names_aggressively`).
- **Optimisation** (inlining, devirtualisation) further removes the original structure.
- **Unshipped symbol map:** a separate file maps native addresses to original `.gd` file and line. Release error reports can be decoded offline without exposing source to players.
- **Protect Strings** (`gdnc/protect_strings`): optional constant-string protection as a light additional layer, documented as such.
- **Per-build key:** 32 bytes compiled into the game's library and never logged: random for each export, unless `GDNC_BUILD_KEY` gives them. Constant-string protection uses it. Logs and symbol files name a build by its fingerprint, which is new for each export.
- **Scope:** GDNC protects code only. Scenes and resources stay as Godot exports them.

## 7.1 Mods

Decided (2026-11-26): mods are supported through an API the game defines, not by extending compiled classes.

**Supported:** mod `.gd` files run on the stock GDScript interpreter, which remains in the engine. Compiled scripts behave like normal Godot scripts to the engine, so mods can call their methods, read and write their properties, connect to their signals and add their own nodes. This needs no extra work: §5.1 already requires it.

**Non-goal (permanent):** mods extending or overriding compiled classes. GDScript can only extend native classes or other GDScript classes, so `extends "res://player.gd"` cannot target a GDNC script in an unmodified engine (R1). Supporting it would also bring back the cross-language interop that §2 removes.

**Recommended pattern for game developers:** expose a deliberate mod surface, such as a `ModAPI` autoload, hook signals (e.g. `enemy_spawned`) and registries for content. This stays stable across game updates and keeps what mods can touch under the developer's control.

**Interaction with name stripping (§7):** mods call things by name, so the **Keep Public Names** export option (`gdnc/keep_public_names`) keeps every non-underscore method, property and signal name. Underscore (private by convention) names can still be dropped. Finer control (e.g. marking specific classes as mod API) may follow later.

**Security:** loading mod code is arbitrary code execution and is the game developer's responsibility. GDNC documents this; it does not sandbox mods.

**Documentation:** `docs/modding.md`, "Making a GDNC game moddable".

---

# 8. User workflow

Goal: apart from installing it, a developer should barely notice GDNC is there.

## 8.1 Install (once per project)

- Install the GDNC addon from the Godot Asset Store or its release zip into `addons/gdnc/` and restart the editor; it is a GDExtension, so there is nothing to enable. No other setup.
- When the editor opens (in the background, so the first export does not wait for it), the plugin downloads the matching `gdnc` and toolchain for the developer's OS into a shared user-level cache (like Godot's export template manager). The version is matched to the running Godot automatically. Nothing large is added to the project.
- Each time the editor opens, it checks for a newer GDNC for its Godot version (a bug fix) and downloads it in the background; the next export uses it. When the addon itself is out of date, the editor asks whether to update it, and **Update and Restart** does (with the link, where it cannot).

## 8.2 Day to day

- Edit and run `.gd` scripts normally (F5 runs interpreted; hot reload, debugger and profiler unchanged).
- **GDNC bottom panel** (not built yet; `gdnc report` gives most of the same lists from the command line): a quick check runs on save (parse and analyse only, no C++ compile) and lists:
  - **blockers** (unsupported features, §2.3), each with a suggested workaround,
  - **performance hints** from the fallback report (§6.6).
  Every entry is clickable and jumps to the source line.
- **"Run compiled":** a toolbar button that compiles and launches the compiled build (§2.4). (A keyboard shortcut for it is not built yet.)

## 8.3 Export

- Export presets gain **Compile Scripts** (`gdnc/compile_scripts`, on by default), the release options of §7 and §7.1, and **Keep Symbols** (`gdnc/keep_symbols`) (docs/exporting.md).
- Debug or release follows the preset's existing "Export With Debug" setting.
- Pipeline per preset: Compile → Link → Strip → Package. While it downloads and compiles, a small GDNC window shows the step and the time taken, and the editor stays responsive (Godot gives plugins no steps in its own export dialog); the export log shows each step too.
- Windows, Linux, macOS and Android builds can be made from one machine (D3); iOS and visionOS need a Mac with Xcode, and the web needs Emscripten.
- **Incremental builds:** unchanged scripts are cached in `.godot/gdnc/`, so repeat exports are fast.

**Exported game contains:**

- One GDExtension library per platform (`.dll` / `.so` / `.dylib` / `.wasm`, or an `.xcframework` for iOS and visionOS): the runtime bridge and the compiled scripts linked together.
- Scenes, resources and assets (unchanged; their `.gd` references resolve via the bridge's loader).
- No `.gd` files.

## 8.4 CI

- Existing commands such as `godot --headless --export-release "Windows Desktop" game.exe` already run export plugins, so CI picks up GDNC with no changes.
- The `gdnc` command line is available for advanced use but is not required.

## 8.5 Known rough edges and mitigations

| Pain point | Mitigation |
| --- | --- |
| First export compiles the whole project in C++ and is slow (time to be measured) | A progress window shows each step while the editor stays responsive; incremental cache for later exports |
| An unsupported feature blocks export | The export names the script and line; `gdnc report` lists such places before exporting (a save-time check is not built yet) |
| Compiled build behaves differently from the editor run | "Run compiled"; differential test harness (§2.4); errors report original `.gd` file and line |
| The GDScript debugger cannot step through compiled code | Breakpoints, stepping and variables work in compiled debug builds (§8.7); release builds resolve crashes to `.gd` lines (`gdnc symbolize`) |

## 8.6 Signing and accounts

- **Testing needs no developer accounts on any platform.** Locally built binaries run unsigned. On Apple Silicon, arm64 binaries need an ad-hoc signature, which the linker adds automatically. Builds downloaded from CI artifacts may be quarantined by macOS; clearing the quarantine attribute is enough for testing.
- **Game signing is the game developer's job**, using their own certificates through Godot's normal export signing. A GDNC library inside a macOS app bundle exported with ad-hoc signing loads and runs in debug and release templates; signing with a real certificate is not yet confirmed.
- **GDNC's own release:** an Apple Developer ID is needed to sign and notarise the `gdnc` tool and bundled toolchain for macOS distribution (Phase 6; `tools/sign_macos.py`, run by `.github/workflows/release.yml` when the signing secrets are set). A Windows code-signing certificate is optional, to avoid SmartScreen warnings on the `gdnc` download.

## 8.7 Debugging and profiling compiled builds (decided 2026-11-27)

Development is interpreted (§2.1), but the build players get is compiled, so developers must be able to debug and profile **the compiled build itself** before release, not only the interpreted one. Three levels:

1. **Native debuggers on any compiled build** (lldb, gdb, Visual Studio, VS Code).
   - Generated C++ carries `#line` directives pointing at the original `.gd` file and line.
   - Builds can keep debug info in a separate, unshipped file (`.dSYM`, `.debug`, `.pdb`).
   - A native debugger then breaks on and steps through GDScript lines and shows call stacks in GDScript terms, including in an exported game.
   - Locals appear under their C++ names (`l3_v`, `p0`); the generated `.cpp`, whose comments give each function's GDScript signature and each line's source, maps them back.
2. **Godot's own debugger and profiler** for compiled debug builds.
   - The engine-side tools already work, because they are engine features: remote scene tree, inspector, monitors, engine profilers.
   - Script-level tools need the bridge's script language to implement Godot's debugger hooks (stack levels, locals, breakpoints and stepping) and profiler hooks (per-function timings). `print_stack()` and `get_stack()` need the same information.
   - Generated debug-build code therefore tracks the current function and line, and times function entry and exit. Release builds leave this out unless the project turns on Always Track Call Stacks (docs/debugging.md).
3. **Profiling release builds** with native profilers (Instruments, `perf`, VTune, Tracy, Superluminal).
   - These work on any build. Samples resolve to `.gd` functions and lines through debug info or the unshipped symbol map (§7).
   - This is the most faithful way to measure what players will run.

Runtime errors already report the original `res://file.gd:line` in every build (§5.1).

---

# 9. Roadmap

Phases 1–7 are done. Phase 8 is ongoing: `tools/corpus_check.py` runs the corpus gathered so far.

## Phase 1 — Technical feasibility (critical)

Prove, before building the compiler, that the approach works on an unmodified Godot.

- Pin a Godot 4.8 release and the matching `godot-cpp`.
- Confirm what the approach relies on in that release: the C++ standard, a resource loader registered first that can serve `res://*.gd` paths absent from the export, the script instance API for extensions, and the GDScript code-generator interface (D1-A).
- **Spike 1, runtime bridge:** hand-written C++ versions of a test project's scripts, exported with no `.gd` or `.gdc` in the pack, behaving exactly as the interpreted run. A script with no compiled version is reported by name and never interpreted.
- **Spike 2, compiler front end:** build `gdnc` from the pinned source, record Godot's own code-generator calls as a text IR, and confirm that it holds everything needed to generate code (D1-A).
- **Spike 3, C++ generation and the zig toolchain:** generate the Spike 1 scripts as C++ and build them with `zig cc` for every desktop platform (D3).
- Run Godot's GDScript test suite through the interpreter as the conformance baseline (§2.4).
- Set up the micro-benchmark harness.
- Run the typing audit on the test projects (§6.6).

*Deliverable:* a small project with 2–3 scripts, exported fully compiled, with no `.gd` in the export, behaving the same as the interpreted run, in an unmodified Godot 4.8. It must include:

- a script extending `Node` with an exported `int` property,
- `_ready()` and `_process()`,
- a call to another Godot object and to another compiled script.

## Phase 2 — Compiler foundation

- Whole-project parsing and analysis.
- Typed-first code generation with Variant fallback (§6.1).
- Native build and link for all three desktop platforms.
- Basic types and operations.
- Clear errors for unsupported features (§2.2).
- Measured from the start: Godot's GDScript runtime tests run compiled against the interpreter (§2.4), and benchmarks by category (§6.6).

*Deliverable:* a compiler producing working native modules for small projects.

## Phase 3 — Godot integration

- Full runtime bridge: properties, signals, callbacks, lifecycle, `class_name`, autoloads.
- "Run compiled" editor action.
- `#line` mapping and separate debug info, so native debuggers work on compiled builds (§8.7, level 1).
- Differential test harness.
- Godot's GDScript test suite running compiled, with results tracked (§2.4).

*Deliverable:* compiled scripts behaving like ordinary Godot scripts.

## Phase 4 — Language compatibility

- Inheritance, typed collections, dynamic code, lambdas/callables, `await`, inner classes.
- Detection of rejected patterns (§2.3).
- Error reporting against original lines.
- Fallback report and strict mode (§6.6).

*Deliverable:* the test projects export and run correctly.

## Phase 5 — Editor plugin and export

- Settings, export plugin integration, source exclusion.
- Export plugin: build the library when an export starts, leave `.gd` files out, and replace built-in scripts (§3.2).
- Per-build key generation and embedding (§7).
- Debug and release configurations.
- A toolchain that is self-contained in one folder and downloaded on first use.
- Godot debugger and script profiler integration for compiled debug builds: stack, locals, breakpoints, `print_stack()`/`get_stack()`, per-function timings (§8.7, level 2).

*Deliverable:* one-click compiled export.

## Phase 6 — Optimisation and protection

- Whole-program optimisation (§6.2). LTO and PGO were considered and not adopted (§6.5).
- Name stripping, symbol maps, release stripping (§7).
- Release profiling workflow: native profilers resolved through the symbol map or separate debug info, documented (§8.7, level 3).
- "Keep Public Names" (`gdnc/keep_public_names`) export option and the "Making a GDNC game moddable" guide (§7.1).
- Published benchmarks, including real game code: release exports of real projects, compiled never slower than interpreted.
- Distribution: release packs built by CI, and signing and notarisation of the `gdnc` tool and toolchain for macOS (§8.6).

*Deliverable:* production-ready compiler.

## Phase 7 — Every Godot export platform

GDNC should export wherever Godot does:

- **macOS x86-64 and universal builds.** Godot's macOS exports are universal (arm64 and x86-64) by default, so Intel Macs must run the game.
- **Remaining desktop architectures** Godot exports: Windows arm64 and x86-32, Linux x86-32 and arm32. Not the Linux RISC-V, PowerPC and LoongArch options, which have no official export templates.
- **Android** (arm64, arm32, x86-64, x86). Standalone XR headsets (Meta Quest, Pico and others) are Android exports with OpenXR, so this covers them.
- **iOS** (arm64). GDExtensions on iOS are static frameworks linked by Xcode; Godot's iOS export already requires Xcode on a Mac.
- **visionOS** (Apple Vision Pro), Godot's own export platform for it, built as for iOS.
- **Web**, with and without threads (added 2026-12-15). A GDExtension there is an Emscripten side module, which zig cannot build, and must be built with the Emscripten version Godot's templates were. Developers install that themselves (`docs/exporting.md`): GDNC ships its web runtime prebuilt, but not Emscripten. A release export links the library into Godot's web engine, which GDNC ships ready to link. Where it cannot (debug exports, another GDExtension in the game, a custom template), the library is a side module, which needs Godot's template with Extensions Support; an export to the other is then refused.

PC VR needs nothing more: it is a Windows or Linux export with OpenXR.

Each platform is done when the conformance suite passes on it (on a device, simulator, emulator or, for the web, a browser) and an export runs there.

**Editor-only GDScript semantics.** Some GDScript behaviour exists only in editor builds (`#ifdef TOOLS_ENABLED`), so an interpreted game can behave one way in the editor and another once exported. Compiled exports must match exported games, since GDNC's promise is that compiled behaves like interpreted for the game that ships. The conformance suite therefore compares against exported games, not the editor.

*Deliverable:* compiled exports for every platform Godot exports to.

## Phase 8 — Open-source corpus

GDNC should compile every Godot project, not just the ones it was tested on. Gather permissively licensed, GDScript-heavy open-source Godot projects:

- keep them outside the repository (like the real projects' copies), never commit them, and record each one's licence;
- port them to the pinned Godot release where needed;
- compile each and compare it interpreted and compiled: its own tests where it has them, scripted runs otherwise;
- fix every difference, each with a conformance test in `tests/conformance/gdnc/`.

Builds must not lock up the computer: an export leaves the editor and the rest of the machine responsive, and keeps builds close to full speed.

*Deliverable:* a corpus that compiles and runs identically interpreted and compiled.

---

# 10. What's needed

| Requirement                                       | Purpose                                     |
| ------------------------------------------------- | ------------------------------------------- |
| Godot source at the pinned release                | Frontend, API reference, the `gdnc` build (D1-A) |
| `godot-cpp` at the matching commit                | Runtime bridge and generated code           |
| C++ compiler (Godot's standard), SCons, Python    | Building the compiler and extension         |
| Bundled toolchain (`zig cc`, per D3)              | Building game modules for all platforms     |
| 2–3 real Godot projects as test cases (real games; ported to the pinned release if older) | Compatibility, typing audit, benchmarks |
| Windows, Linux and macOS machines or CI runners   | Testing exports on each platform            |
| Apple Developer ID (only for release; not needed for testing) | Signing/notarising the `gdnc` tool for macOS (§8.6) |
| GitHub repository with GitHub Actions (Windows, Linux and macOS runners) | Source control; release builds (`.github/workflows/release.yml`) |

**Versioning policy:** GDNC's minor version follows Godot's minor version: GDNC 1.0.x is for Godot 4.8, and each later Godot minor version gets the next one (1.1.x, then 1.2.x), so a version number alone names its Godot line, and a fix released for two lines gets each line's next patch version (decided 2026-12-06). GDNC's release candidates paired with Godot's while those were current; from 1.0.0-rc4 they are for Godot's stable release (Godot 4.8 stable). Each release states the exact Godot release it supports, one per release; releases for the current and the previous Godot minor version stay published (§4.4).

---

# 11. Risks

| Risk                                                       | Severity  | Mitigation                                         |
| ---------------------------------------------------------- | --------- | -------------------------------------------------- |
| Reproducing GDScript semantics                             | Very high | D1-A with the code-generator approach; Godot's test suite; differential test harness |
| Behaviour differs between dev (interpreted) and export     | High      | "Run compiled", differential tests                 |
| Unsupported feature blocks a whole export (no fallback)    | High      | Clear errors with workarounds; prioritise features using the test projects |
| Dynamic typing and Variant handling                        | High      | Typed-first codegen, guarded fast paths            |
| Performance gains below expectations                       | High      | Fallback report, strict mode, published benchmarks |
| Script inheritance and resource loading                    | Medium    | All-or-nothing removes cross-language cases; front-of-list loader |
| API changes between Godot releases                         | Medium    | One pin; `docs/UPGRADING.md`; the build compares the extension API with godot-cpp's |
| Cross-platform builds, macOS signing                       | Medium    | Bundled cross-toolchain; games signed via Godot's export; Apple Developer ID for the `gdnc` tool |
| Source protection overestimated                            | Medium    | §7 measures; documented limits                     |
| Third-party addons using unsupported features              | Medium    | Addons compiled like project code; clear errors    |
| Engine code GDNC copies, or engine memory it reads, changes in a Godot release | Medium | `tools/mirror_check.py` watches each copied snippet; native layouts are checked at load, with the engine's path as fallback, and `conformance.py` fails on any fallback |

**Mods:** resolved, see §7.1.
