# Upgrading GDNC to a new Godot release

GDNC targets one pinned Godot release at a time (requirements.md §4.4). Moving to a new release, whether a newer beta, an RC, stable, a patch release or the next minor version, should be a routine change. These are the steps, and the checks that make the work visible.

The pin is the `thirdparty/godot` submodule commit. All version strings are derived from it by `tools/godot_version.py`: Godot's `version.py` gives the number, and the synced `godot-cpp` API header gives the release status (`beta2`, `rc1`, `stable`, ...).

Code, comments and tests never name a release: they derive it, or describe the format. The README names the target release for people, and is updated in step 10.

## Steps

1. **Bump Godot.** Find the release commit: the `godot-builds` release notes name it, and the official editor prints it in its version string (`<version>.official.<short commit>`). Pre-releases are not tagged in the main repository; fetch recent `master` history and resolve the short commit.

   ```
   git -C thirdparty/godot fetch --depth 1 origin <full-commit>
   git -C thirdparty/godot checkout <full-commit>
   ```

2. **Bump godot-cpp** to the commit whose message says it is synced with that Godot commit (`gdextension: Sync with upstream commit <commit> (<version>)`).

   If godot-cpp has no sync for the release yet, and the release did not change the extension API (common for release candidates and patch releases), keep godot-cpp on its last sync and write the release status (for example `rc1`) to `godot_release.txt` at the repository root. Step 4's build then proves the API unchanged: it dumps the compiler's extension API and refuses to finish if it differs from godot-cpp's. Delete the file once godot-cpp syncs.

   ```
   git -C thirdparty/godot-cpp fetch --depth 50 origin master
   git -C thirdparty/godot-cpp log --oneline origin/master | grep <short-commit>
   git -C thirdparty/godot-cpp checkout <that commit>
   ```

3. **Check that the pins agree.** This must print the new version and exit 0. `tools/build_gdnc.py` refuses to build if they disagree.

   ```
   python3 tools/godot_version.py --check
   ```

4. **Rebuild the compiler.** The build moves its worktree (`build/godot-src`) to the new pin by itself, then re-applies `compiler/patches/*.patch`. A patch that no longer applies stops the build. Update the patch against the new source, keep it as small as before, and refresh its header comment.

   ```
   python3 tools/build_gdnc.py
   ```

5. **Fix the recorder if it no longer compiles.** Every method of Godot's `GDScriptCodeGenerator` is pure virtual, so a new or changed method is a compile error in `compiler/modules/gdnc/gdnc_recorder.*`. Mirror the change: forward it to `inner`, and record it if it carries meaning.

   **Port new GDScript utility functions.** Engine utility functions (`print`, `lerp`, ...) come from godot-cpp's generated bindings and need nothing. GDScript's own (`range`, `len`, `char`, ...) live in the GDScript module, which extensions cannot call, so `bridge/src/gdnc_utility.cpp` ports them from `modules/gdscript/gdscript_utility_functions.cpp`. `python3 tools/conformance.py --self-test` fails naming any function the new release registers that the emitter does not list (`SUPPORTED` in `emit_call_gdscript_utility`). Port it, and diff the existing ports against the new file. `mirror_check.py` also flags any change to that file (`file_gdscript_utility_functions`).

6. **Check the zig build flags.** `tools/zig_build.py` compiles godot-cpp without SCons, so its defines and flags (`compile_flags()`) must match `thirdparty/godot-cpp/tools/godotcpp.py` (the CPPDEFINES block after "Configuration of build targets") and `tools/common_compiler_flags.py`. Compare them, and update `compile_flags()` if godot-cpp changed. The bindings in `build/zig/gen` are regenerated automatically when the API files change.

7. **Install the new export templates:** extract `templates/macos.zip` and `templates/version.txt` into `~/Library/Application Support/Godot/export_templates/<version>/`. Extract `templates/ios.zip`, `templates/visionos.zip`, `templates/linux_{debug,release}.{x86_64,arm64,x86_32,arm32}`, `templates/android_{debug,release}.apk` and `templates/windows_{debug,release}_{x86_64,x86_32}{,_console}.exe` into the repository's `build/templates/` for `phase7_check.py` and `conformance.py --target ios-simulator`, `android-arm64`, `linux-<arch>` or `windows-<arch>`, then run `python3 tools/build_ios_simulator_template.py` (the official simulator library is x86-64 only). For the web, extract `templates/web_{release,nothreads_release}.zip` and `templates/web_dlink{,_nothreads}_{debug,release}.zip` into `build/web-spike/templates/`, and install the Emscripten version the new Godot pins (`python3 -c 'import sys; sys.path.insert(0, "tools"); import zig_build; print(zig_build.emscripten_version())'`) as an emsdk in `build/web-spike/emsdk`; `docs/exporting.md` names the version too, and `EMSDK_COMMIT` in `.github/workflows/release.yml` is that tag's commit (`git ls-remote https://github.com/emscripten-core/emsdk.git refs/tags/<version>`). For Windows, `phase5_check.py` names any DLL the new template links that `WINDOWS_LIBRARIES` (`bridge/src/gdnc_export_build.cpp`) lacks; add those Godot's sources now load by name (`LoadLibrary`) too. The engine web exports link into is then rebuilt by the first `conformance.py --target web --release`, `web_bench.py` or `package_toolchain.py` for a web target (`tools/build_web_engine.py`, several minutes the first time): it compiles the new Godot with GDNC's module (`bridge/web_engine/`) and takes the link flags from Godot's own build, so a change in how Godot builds for the web is picked up or fails there.

8. **Run every check** (`python3 tools/regress.py --level full`, whose steps an upgrade can all break) and every tool's self-test. Start with the ones an upgrade breaks first:

   ```
   python3 tools/godot_version.py --self-test
   python3 tools/zig_build.py --self-test
   python3 tools/conformance.py --self-test   # also: GDScript utility functions not ported
   python3 tools/mirror_check.py              # engine code GDNC copies: what changed, and where to port it
   python3 tools/hotpath_check.py             # the runtime's inline fast paths: review any change, then --update
   python3 tools/spike2_check.py --skip-build
   python3 tools/spike3_check.py --skip-build
   python3 tools/conformance.py               # Godot's own tests, from the new pin; see below
   python3 tools/conformance.py --strip-names
   python3 tools/feature_map.py               # every feature of the new release has a test
   ```

   Then the rest of the table, ending with `bench.py` and `real_projects_check.py`: compiled code must still be faster than the interpreter everywhere. If a compiled benchmark is slower than before, run `python3 tools/bench.py --template-ab <previous release>/macos.zip --runs 9` (`templates/macos.zip` from the previous release's export templates, in a folder named after that release): the same GDNC library on both engines. A slowdown that shows there is Godot's build, not GDNC's (rc2 against rc1: Godot's official template gained the Vulkan driver, 3.4 MB of code, which moved the engine's node functions to other alignments, so node property calls got 8–12 % slower with identical machine code); record it in docs/benchmarks.md. One that does not show there is GDNC's: bisect and fix it. The self-tests are those of `bench.py`, `build_gdnc.py`, `compare_output.py`, `conformance.py`, `diff_run.py`, `feature_map.py`, `fuzz.py`, `godot_version.py`, `hotpath_check.py`, `mirror_check.py`, `remote_debugger.py`, `test_targets.py`, `typing_audit.py` and `zig_build.py`.

   Also do the checks in [Code that mirrors the engine](#code-that-mirrors-the-engine) below.

   The conformance tests come from the new pin (`modules/gdscript/tests/scripts/`: `runtime/`, `parser/features/`, `analyzer/features/`), so a new release may add or change tests. `feature_map.py` names any feature the release adds (a keyword, annotation, code generator op, ...) that no test exercises yet: add one to `tests/conformance/gdnc/`. A test that no longer passes is a regression unless the test itself changed; check `git -C thirdparty/godot log` for it. Record new passes with `--update`.

9. **Review the golden IR and C++ diffs** (`tests/ir/**/*.ir`, `tests/emit/**/*.cpp` and `*.h`). A difference means Godot's compiler now generates different code for the same source. For each difference, check that the new IR still matches the source. If it does, update the golden file from the output the check prints (there is no `--update`) and commit it; if not, fix the recorder or the emitter. The diff is the most direct record of what changed in Godot's compiler.

10. **Update the record:** the target release in the README (its opening line, the install step's addon link, and the platform table's date line once its rows are checked on the new release), the Windows checklist's download names, the benchmarks' measured line (from step 8's `bench.py` run), requirements.md §4.4's support policy where it names versions, and any notes that name the target version. `python3 tools/godot_version.py --docs` (also a quick `regress.py` step) lists every place in the README and the docs that names another Godot release; dated sections (a heading ending in `(YYYY-MM-DD)`) are history and keep theirs.

11. **Release** for the new Godot version. A new Godot minor version starts GDNC's next minor version (requirements.md §10, versioning policy). Before moving `main` to a new minor version, branch `godot-<previous minor>` from it for maintenance (requirements.md §4.4). Releases for the current and the previous minor version stay published, so games built with them are unaffected.

## When a check reports a breaking change

An upgrade breaks GDNC in a few known ways, and each is reported by a check
that names what to fix.

| Report | From | What it means |
| --- | --- | --- |
| `CHANGED <name>: <engine file>` with a diff, or `MISSING <name>` | `mirror_check.py` | Engine code GDNC copies changed (or moved). The report names GDNC's copy to bring in line. |
| `native paths fell back to the engine` with `GDNC: ... off` lines | `conformance.py` | A layout the runtime reads natively moved. Compiled games still work, only slower. |
| A conformance test fails | `conformance.py` | Compiled code now behaves differently from the interpreter. |
| A patch no longer applies, or the recorder does not compile | `build_gdnc.py` | Steps 4 and 5 above. |
| A golden file differs | `spike2_check.py`, `spike3_check.py` | Godot's compiler generates different code (step 9). |
| `strict-project: gdnc_cli.gd's @warning_ignore_start is not Godot's warnings` | `spike2_check.py` | Godot added, renamed or removed a GDScript warning. Copy the list it prints into `compiler/tools/gdnc_cli.gd`, which must ignore every warning so that it loads under any project's settings. |

To fix one, port the change the report names, keeping compiled code
identical to the interpreter, and rerun the quick regression
(`python3 tools/regress.py`). When the fix is in, `mirror_check.py --update <name>` records each ported
snippet as reviewed, and every check must pass again before the upgrade is
merged (step 8).

## Places that still name a version on purpose

These are descriptive text, not configuration. Update them during step 10:

- `README.md`: the target release.
- `requirements.md`: §4.4's support policy, where it names versions.

## Editor-only GDScript behaviour

GDNC compiles scripts as exported games run them, not as the editor does
(requirements.md, editor-only GDScript semantics). Engine patch
`compiler/patches/0003-gdscript-export-semantics.patch` switches off the
GDScript behaviours that exist only in editor builds. On every upgrade:

- check that each block the patch touches is still editor-only (`#ifdef
  TOOLS_ENABLED` in `modules/gdscript/gdscript_analyzer.cpp`,
  `gdscript_parser.cpp`, `gdscript_compiler.cpp`). If Godot has moved one
  out (for example, made untyped overrides inherit the parent's return type
  in exported games too), drop that part of the patch;
- look for new editor-only blocks that change how code runs: `grep -n
  TOOLS_ENABLED` in those three files and compare with the previous release.
  Documentation, completion, placeholders and hot-reload do not matter;
  anything that changes a type, a value, an error or a lookup does;
- do the same in `modules/gdscript/gdscript.cpp`, which the bridge mirrors
  at runtime: what is editor-only there must not be in compiled games
  either (a script's variable defaults, `get_property_default_value()`,
  exist only in the editor, so a compiled script reports none);
- `conformance.py` compares against exported games, so a difference shows
  up as a failing test either way.

GDScript warnings exist only in debug builds (`push_warning()` and the
warning levels are under `#ifdef DEBUG_ENABLED` in
`modules/gdscript/gdscript_parser.h`), so a release game loads a script
that a project's settings make fail in the editor. The compiler, an editor
build, turns them off for release builds (`GDNCCompiler::ignore_warnings()`,
which sets `debug/gdscript/warnings/enable` and calls
`GDScriptParser::update_project_settings()`); `mirror_check.py` watches all
three, and phase3's `warnings-as-errors` builds such a script.

## The editor's documentation threads

Engine patch `compiler/patches/0005-editor-help-shutdown-thread.patch`
stops a documentation thread that finishes as the editor quits from
starting another while the engine shuts down; the compiler would crash on
exit (the patch header has the details). On every upgrade, check whether
Godot has fixed this itself in `editor/doc/editor_help.cpp`; if so, drop
the patch.

## Which library a .gdextension names

The export builds the library Godot's GDExtension export ships, and Run
Compiled the one a game run from the editor loads: `library_path()` in
`bridge/src/gdnc_toolchain.cpp` picks it from the project's GDNC
`.gdextension` as `GDExtensionLibraryLoader::find_extension_library()`
does, with the export's features without its other architectures
(`export_features()`, Godot's `all_archs`). `mirror_check.py` watches both
(`gdextension_*`); `phase5_check.py` (library-key) exports with a key
GDNC's own `.gdextension` does not use.

## Scripts naming editor or add-on classes

Engine patch `compiler/patches/0006-gdscript-analyzer-class-hook.patch`
lets the compiler hide the editor's classes, and the classes and
singletons of the project's GDExtensions (each add-on's apart, by the
library `ClassDB` records for its classes), from
`GDScriptAnalyzer::class_exists()`, through which the analyser checks every
class, and from the global constants an identifier can name
(`GDScriptLanguage::init()` adds one for every class). On every upgrade,
check that it still does: a new direct `ClassDB::class_exists()` or global
lookup in `modules/gdscript/` would bypass the hook.
The engine's own classes that only some platforms' export templates have
are listed in `platform_group()` (`gdnc_compiler.cpp`): OpenXR, WebXR, and
what needs a `RenderingDevice`. `mirror_check.py` watches the modules'
`can_build()` and the two blocks registering the rendering device's
classes. On every upgrade, also compare the new templates with the editor:
export a script that prints each `core` class of `extension_api.json`
`ClassDB.class_exists()` denies, for the web, where most are missing, and
search the iOS and visionOS templates' `libgodot.a` for the names. A class
missing in one and not listed needs a line there;
`res://gdnc/platform_classes.gd` compares one of each group with an
interpreted export.
The compiled script prints the errors `GDScript::reload()` and
`ResourceFormatLoaderGDScript::load()` print (`fails_to_load_here()` in
`bridge/src/class_info.cpp`, which names that loader's line: update it if
the line moves); `mirror_check.py` watches both prints, and
`res://gdnc/editor_only_class.gd` and `res://gdnc/addon_missing.gd` (with
the test add-on, tests/conformance/addon, which only the editor loads)
compare them with an interpreted export.
A script whose dependency fails to load fails too: `GDScriptCompiler::compile()`
prints "Failed to compile depended scripts." after
`GDScriptCache::finish_compiling()`, and `GDScript::reload()` returns before
`_static_init()`, so its statics keep the defaults
`GDScript::_static_default_init()` gives (`fail_dependent()` and the
generated `static_default`); `get_full_script()` takes a script that fails
as loaded all the same, so only the first script to load it fails with it.
`mirror_check.py` watches all four, and `res://gdnc/depended_failure.gd`
compares them with an interpreted export.

## Preloads and dependencies at load

Engine patch `compiler/patches/0007-gdscript-load-order-observers.patch`
tells the compiler of each preload as `GDScriptAnalyzer::reduce_preload()`
resolves it, and of each script a script depends on as `GDScriptCache`
adds it to `dependencies` (three places). `record_load()` in
`gdnc_compiler.cpp` keeps them: the compiled script loads its preloaded
resources among its load errors, in that order (`print_load_errors()`),
then loads its dependencies in theirs (`load_dependencies()` in
`bridge/src/class_info.cpp`), as `GDScriptCache::finish_compiling()` does.
On every upgrade, check that the analyser still loads preloads there and
that no new `dependencies[...].insert()` bypasses the hook;
`mirror_check.py` watches `get_full_script()` and `finish_compiling()`, and
`res://gdnc/preload_order.gd` compares the order with an interpreted
export. A file that leads back to the script (its own scene, or one whose
script names its class; `mark_cyclic_preloads()`) loads with it too, unless
a script that file needs is being loaded already: then on first use
(`load_circle()`; `res://gdnc/preload_circle_*.gd`), as GDScript loads it
then without that script, or takes the copy the outer load is filling, which
the extension API lacks. A resource with the script that preloads it is
always loaded on first use: GDScript loads it before that script is compiled,
without an instance of it (`preload_circle_own_resource.gd`). Code that load runs may read the constant
already (`gdnc::FirstUse`), and on a thread of the engine's pool a load finds
only itself under way, not one around it: `load_quietly()` keeps its own list
(`res://gdnc/preload_own_thread.gd`; `mirror_check.py` watches
`ResourceLoader::_load_complete_inner()`). `intern_resource()` then finds the resource by its path
in the engine's cache, where the binary loader puts it before setting its
properties and the text loader only at the end: until then the read gives
null, and the constant is made again at the next one. On every upgrade,
check that `ResourceLoaderBinary::load()` still sets the path first
(`mirror_check.py` watches it); `tests/projects/phase3/own_resource/` runs
both, from text files and exported.

In a circle of scripts, what a script names as it compiles depends on which
one a game loads first, and compiling it again adds to it. So
`load_as_started()` in `gdnc_compiler.cpp` first loads each script once, from
where a game starts (the autoloads, the main scene, then the scripts no other
names), and the compiled game loads what those compiles named and no more
(`Project::first_loads`), noted by patch 0008. A script's static variables
have their types' empty values before its dependencies load
(`load_dependencies()`), as `_compile_class()` gives them before
`finish_compiling()`. `circular_load_order.gd` and
`circular_static_init.gd` compare both with the interpreter, and so do the
groups of `fuzz.py --scripts`.

## Arrays among packed arrays

Godot converts a constant container's elements to its declared type only
where they are constants already (`update_const_expression_builtin_type()`),
so a plain `[...]` in `const T: Array[PackedInt32Array]` stays an Array.
`ScriptEmitter::may_hold_array()` guards what trusts such a value's type. If
Godot starts converting them, `packed_constant_elements.gd` prints other
types and the guards can go.

## The compiler runs none of the project's code

Engine patch `compiler/patches/0008-gdscript-only-compiling.patch` holds
static initialisers back and gives autoloads placeholders while `gdnc`
compiles, as Godot's editor runs none of a game's code exporting it. What it
still runs: the scripts of preloaded resources (their `_init()`, initialisers
and setters, and the static initialisers of what they depend on), as
GDScript folds constants read from them, and a project's own
`ResourceFormatLoader`s. On every upgrade, check that `GDScript::reload()`
is still the only caller of `_static_init()`, that a script's instances are
still all made by `_create_instance()`, and that Godot still makes the
`--script` main loop before the autoloads (`Main::start()`), as
`gdnc_cli.gd` switches the patch on in its `_init()`. `phase3_check.py`
(`check_runs_no_game_code()`) fails if any other code runs, and
`res://gdnc/constant_resource_code.gd` compares such constants with an
interpreted export.

## The web engine games link into

Release web exports rest on five things Godot does, each watched by
`mirror_check.py`: an extension can be loaded from a function in the engine
itself (`gdextension_manager_load_extension_from_function`); one whose
`exclude_tags` match the running engine is skipped, by the exporter and by
the game (`gdextension_*_exclude_tags`, `web_noextensions_feature`); an export
plugin's options override the preset's, and are read again when one is set
(`export_preset_*`); the web exporter takes its engine from the template zip
(`web_export_project`); and which scripts that zip holds
(`web_template_scripts`). `phase7_check.py --only-web` runs both methods and
the cases that fall back from one to the other, and `conformance.py --target
web --release` the tests on the linked engine.

## Long loops on the web

Web release exports run long loops in batches
([architecture.md](architecture.md)), because Chrome moves a function to its
optimised code only at a call. It is a workaround for that browser
behaviour, not for anything in Godot, and it goes once it stops paying.

`python3 tools/web_bench.py --batches` measures the same linked build with
and without the batches, in Chrome; `--browser safari --skip-build` then runs
the same exports in Safari, and `--browser firefox --skip-build` in Firefox, in
a Linux container (Docker), so nothing is installed. Measured 2026-12-17 on an
M4 Mac, median of five (geometric means; above 1× the batches are faster):

| Browser | First call, no threads | With threads | Later calls, no threads | With threads |
| --- | ---: | ---: | ---: | ---: |
| Chrome 159 | 1.27× | 1.25× | 0.99× | 1.00× |
| Firefox 162 (Linux) | 1.13× | 1.14× | 0.99× | 0.99× |
| Safari 27.3 | 1.04× | 1.04× | 0.97× | 0.96× |

In Safari a long loop called once is already about as fast without batches
(game_sieve_array: 77 ms on its first call, 71 ms on later ones; Chrome: 140
and 71 ms), so they bring little there, and cost game_folded_divisors most
(2.0 to 4.0 ms). An export is one build for every browser, so the batches
stay for what they bring in Chrome and Firefox. Phones are not measured.

Loops the release compiler vectorises (`gdnc_emitter_parallel.cpp`) are
never in batches: measured 2026-12-20 in Chrome, unbatched they were faster
on the first call too (grit_mandelbrot 7.6 ms against 10.3 batched,
game_packed 1.2 against 4.3), and in a batch their grouped loop would run
outside it.

Measure again on every new Godot minor version. Once the first-call gain in
Chrome and Firefox is no larger than what later calls lose, remove the
batches:

1. `gdnc_cli.gd` sets `split_loops` for web release builds: that line turns
   them off.
2. Then remove what it leaves unused: the `--split-loops` option, with its
   uses in `conformance.py` and `web_bench.py` (and `--batches`),
   `gdnc::Project::split_loops` and the code it guards in
   `gdnc_emitter_flow.cpp`, and `gdnc::run_loop()`. Keep the conformance test
   `split_loops.gd`: its loops must behave the same either way.

## Code that mirrors the engine

For speed, and to behave exactly as the interpreter does, GDNC does some
things itself that the engine would otherwise do, copying the engine's own
code or reading its memory. A new release can change either, so check them
on every upgrade (step 8 runs the tests named here).

`tools/mirror_check.py` automates the first half: it keeps a reviewed copy
of every engine snippet listed below (`tests/engine_mirrors/`) and, on a
new pin, prints each one that changed with the engine's diff and the GDNC
code to bring in line. Port each change, then record it with
`python3 tools/mirror_check.py --update <name>`. Mirroring anything new
means adding it to the list in `mirror_check.py`; the check fails on any
engine function or interpreter opcode GDNC's code names that is not
watched (`vm_*` entries watch the interpreter's opcodes, `engine_*` the
functions named), unless `NOT_COPIES` says why it is not a copy. The second half, the
layouts read from memory, is checked by the library itself when it loads,
and `conformance.py` fails if any native path reports that it fell back.

**Small rules copied for the compiler.** Which types a Variant holds
without heap storage (`variant_needs_deinit`, the engine's private
`needs_deinit` table: `is_trivial_type()` in the emitter, `is_trivial()` in
the runtime), which utility calls the interpreter validates at compile time
(`codegen_write_call_utility`: `emit_utility_argument_check()`), which
builtin members are plain fields (`setget_struct_members`:
`is_plain_field()`), and the argument checks and messages of the utility
functions taking Variants (`utility_check_*`: `variant_utility_checks()`
in `bridge/src/gdnc_runtime_calls.cpp`, and `numbers_pass_check()` in the
emitter, which skips the checks typed numbers always pass). Bring each in line with the engine's
change; the conformance suite covers their behaviour.

**floori() of an int.** `floori()`, `ceili()` and `roundi()` take a float,
so an int past 2^53 is rounded on the way; Godot's release builds for
32-bit x86 Linux return it whole, as GCC leaves the conversion out there.
`ROUNDS_INT_WHOLE` (`bridge/src/gdnc_runtime_builtins.h`) says where. It follows
Godot's compiler, not its source, so `mirror_check.py` cannot see it
change: run `conformance.py --target linux-x86_32 --release`
(`tests/conformance/gdnc/large_int_rounding.gd`).
Rounding likewise: Godot's 64-bit Windows builds round
0.49999999999999994, the largest float below a half, to 1.
`rounds_by_engine()` asks the engine for it there; the Windows run of
`tests/conformance/gdnc/inline_utilities.gd` covers it.

**Vector, transform and colour maths.** Some operators and methods of
vectors (float and integer), Transform3D, Basis, Rect2, AABB and Color use
godot-cpp's inline code instead of the engine's (`inline_operator()` and
`emit_value_method()` in `compiler/modules/gdnc/gdnc_emitter_operators.cpp`),
because the two are the same source. `mirror_check.py` flags any change to
the engine's files (`core/math/vector*.h`, `transform_3d.*`, `basis.*`,
`rect2.*`, `aabb.*`, `color.*`) and to the `Math::` functions they call
(`sqrt`, `is_finite`, `is_equal_approx`, `is_zero_approx`); compare the
changed functions with godot-cpp's copies in
`thirdparty/godot-cpp/include/godot_cpp/variant/`, `src/variant/` and
`include/godot_cpp/core/math.hpp`.
Integer vectors' `+`, `-`, `*`, negation and `abs()` are the exception:
`gdnc::wrap_vector_*()` (`bridge/src/gdnc_runtime_operators.h`) compute them per
`int32_t` component through `uint32_t`, because inline C++ may assume
the overflow the engine's evaluators wrap never happens. If the engine's
integer vectors change their component type or these operations, change
them to match (`res://gdnc/int_vector_overflow.gd`).
The tests `res://gdnc/inline_math.gd`, `inline_operators.gd` and
`inline_methods.gd` hash the results of every inlined operation for random and special inputs,
interpreted and compiled, on the host and on linux-x86_32 and linux-arm32
(the full regression runs all three). If a check fails, remove the
operation from the inline set: the engine's arm32 build computes the
vectors' cross(), Vector4.clamp() and Color.clamp() differently from the same source, so
they stay out. Methods that can print an engine error (`slide`, `reflect`,
`bounce`, AABB `has_point`) stay out of it: the message would name
godot-cpp's file instead of the engine's.

**Copied engine routines.** `bridge/src/gdnc_runtime_*.h` and `.cpp` copy
small engine routines: the simplest utility functions (`namespace
utility`, from `core/variant/variant_utility.cpp`, `core/math/math_funcs.h`
and `.cpp`, and `core/typedefs.h`), among them `max()`, `min()`,
`clamp()`, `abs()` and `sign()` with Variant parameters for ints and
floats (`max_numbers()` and the others, which compare as the engine's
`OP_LESS` and `OP_GREATER` evaluators do), number operators (`core/variant/variant_op.cpp`),
the truth of a value in conditions and `not` (`Variant::booleanize()` and
`is_zero()`, the `OP_NOT` evaluators: `booleanize()`, `evaluate_not()`),
`x == null` and `x != null` (the evaluators of every type against nil,
which never fail: `is_null()`), indexed get and set
(`core/variant/variant_setget.cpp`), `Variant::is_type_shared()` and the
utility functions' argument checks. Each comment names its engine file:
diff those files between the old and new pin (`git -C thirdparty/godot
diff <old> <new> -- <file>`) and port any change. The tests
`inline_utilities.gd`, `variant_utilities.gd`, `untyped_numbers.gd`, `builtin_operands.gd`,
`builtin_variant_parameters.gd`, `conditions.gd` and `null_comparisons.gd`
cover them.

**Local specialisation.** `local_specialisation.gd` covers the emitter's
class guards on untyped array elements, iteration over private arrays
filled with integers, exact-type scalar array literals and comparisons
with String literals. Check that `Array::append()` still inserts the
argument unchanged into an untyped Array and that typed construction
still copies exact-type elements in order before clearing the destination.
String comparisons must record the first operand types just as other
dynamic operators do. The local-specialisation check in
`tools/spike3_check.py` also checks the generated paths and exclusions.

**Read-only arguments.** `param_writes()` in `gdnc_emitter_calls.cpp`
uses Godot's const method metadata for calls on a builtin parameter.
Check that the recorder still distinguishes those calls from dynamic
ones. A write anywhere in the callee must still force a copy.
`lent_arguments.gd` covers a String read through a method and a String
edited after such a read, for both a local and a literal.

**Cached engine calls.** `call_receiver()` in `gdnc_runtime_values.h`
validates the object in debug builds and reads its pointer in release.
Check both watched method-bind opcodes for changes to that distinction.
A cache miss uses the same pointer path as a call on self.

**Object arguments of engine methods.** In a release build a typed variable
can hold an object of another class. The interpreter's validated call casts
it for a parameter that requires an object
(`VariantInternalAccessor<RequiredParam<T>>`, watched), so the method gets
null and reports it; a pointer call casts nothing. `emit_method_ptrcall()`
therefore tests the class of each object argument
(`gdnc::object_argument()`) and makes the call with Variants, which casts,
for one of another class. `typed_object_wrong_class.gd` covers it.

**Object results of engine methods.** Compiled code calls an engine method
returning an object by pointer and stores the result itself
(`gdnc::object_result()` in `bridge/src/gdnc_runtime_assign.h`, from
`emit_method_ptrcall()`). It relies on two engine rules: a method returning
a `Ref<T>` (any RefCounted class) leaves one reference in the pointer
(`PtrToArg<Ref<T>>::encode()`), which passes to the Variant, while a raw
`Object *` result leaves none; and the interpreter stores either as
`VariantInternal::object_assign()` does (`ObjData::ref_pointer()`), type
OBJECT even for null. `mirror_check.py` watches all three;
`object_results_ptrcall.gd` covers them and fails on a leaked or missing
reference.

**`self` held while a function runs.** The interpreter references a
RefCounted instance's object for each run of one of its functions (a call,
or a coroutine's resume; not while it is suspended), so the object
outlives a call that drops its last other reference and
`get_reference_count()` counts it. Compiled functions hold the same
reference (`gdnc::SelfReference` in `bridge/src/gdnc_runtime_instance.h`, from
`self_reference()` in `compiler/modules/gdnc/gdnc_emitter.cpp`), except
those whose code can run nothing else. `mirror_check.py` watches the
interpreter's prologue and its copy of the stack at an await;
`self_references.gd` covers them.

**Coroutines.** A compiled coroutine's state (`GDNCFunctionState` in
`bridge/src/gdnc_coroutine.cpp`) follows the interpreter's
`GDScriptFunctionState` and the VM's exit from a resumed function: a
resumed coroutine that returns emits `completed` before its variables
are released, and an await lists its frame before it connects the
signal, as `OPCODE_AWAIT` lists its state first: once connected, a
signal emitted on another thread may resume the frame at once. The
interpreter awaits no other class than its own, so a call from outside
compiled code gets an interpreted state that waits for the compiled one
(`gdnc::hand_out_state()`, `mod_script.gd`). A
script's `reload()` cancels the waiting coroutines of its class and inner
classes, newest first, as recompiling cancels them
(`GDScript::cancel_pending_functions()`). A hand call of
`_signal_callback` checks its arguments as GDScript's does and resumes
the function only at the `await` its state stands for. `mirror_check.py`
watches that exit (`vm_resumed_completed`), the cancel and
`_signal_callback`; `coroutine_completed_order.gd`,
`coroutine_thread_resume.gd`, `coroutine_reload.gd` and
`coroutine_signal_callback.gd` cover them.

For an immediately awaited signal declared on self, check `connect_self()`
against the monitored `Signal::connect()` and `Object::connect()` signature
and binding. Verify the hash and argument types against the generated
godot-cpp Object wrapper. The first callback uses its bound state directly
and resumes generation one. Later callbacks retain the suspension number.
`await_self.gd` covers overlapping waits and the dynamic Signal fallback.

**A script's methods and signals as values.** `on_ping` or `pinged` read
as a value builds its Callable or Signal (the engine's constructor from an
object and a name) straight into the Variant that receives it, then writes
the Variant's type (`object_and_name()` in `bridge/src/gdnc_runtime_calls.cpp`).
It relies on a Variant holding either in its own storage, as
`Variant(const Callable &)` and `Variant(const Signal &)` place it, which
`mirror_check.py` watches; `callable_values.gd` covers it.

**Numbers written over counted values.** `gdnc::assign()` of an int, float
or bool into a Variant holding an object, a String or a container
(`bridge/src/gdnc_runtime_assign.h`) releases the old value first and then writes
the number, as `Variant::reference()` clears its target before taking the
new type. `mirror_check.py` watches `reference()`. No conformance test
covers the order: only code run by the release itself (an object's
`NOTIFICATION_PREDELETE`) could see it, by reading the variable whose
object is being freed.

**Integer strings and joins.** Review the monitored integer branch of
`Variant::stringify()`, `itos()`, `String::num_int64()` and `String::join()`
against `write_decimal()` and `DecimalJoin` in gdnc_runtime_operators.cpp.
Check that the godot-cpp String resize operation still includes the trailing
null and that ptrw returns writable UTF-32 storage. The compiler requires
a fresh local array and a single join consumer. `string_decimal_join.gd`
covers signed limits, empty and descending ranges, Unicode separators and
cases that must retain the regular array.

**Numbered node names.** Check the monitored `String::sprintf()` against
`format_decimal()` for plain signed decimal formatting. Only a literal
of at most 64 characters with one bare `%d` and an integer operand takes
this path. `node_creation.gd` checks signed limits, Unicode, formatting
fallbacks, String to StringName setters and duplication of inherited
script properties. The name filter in `CompiledClass::lookup_name()`
uses the same interned IDs as the full table and only rejects misses.
If the table gains entries after `link_classes()`, update the filter too.

**Engine property dispatch.** When the monitored `Object::get()` or
`Object::set()` changes, check the order of script and extension hooks
relative to native accessors. Review `direct_property()` in
`gdnc_runtime_values.h` and `resolve_property_access()` in
`gdnc_runtime_calls.cpp`. The fast path requires a validated script
instance offset and a receiver with no script. For compiled scripts,
`register_class()` records inherited `_get` and `_set` methods.
`native_property_scripted.gd` exercises both paths at one call site.

**Indexed engine properties.** A property sharing its accessor with
others (`light_energy` is `get_param(PARAM_ENERGY)`) is read and written by
calling that accessor with the property's index first, as
`Object::get_native()` and `set_native()` do (`gdnc::get_indexed_property()`
and `set_indexed_property()`, emitted by `open_native_property()` and
`emit_member_direct()`). `mirror_check.py` watches both;
`indexed_properties.gd` covers them.

**Casts to a value's own type.** `x as T` where `x` already holds a `T`
(not a packed array) assigns it instead of calling the engine's
constructor (`cast_builtin()` in `bridge/src/gdnc_runtime_types.cpp`), relying
on each type's constructor from its own type being a plain copy (an
Array or Dictionary shared), as `Variant::_register_variant_constructors()`
registers it. `mirror_check.py` watches that list; `cast_results.gd`
covers it.

**Calls within calls.** Godot ends a script function called more than
`MAX_CALL_DEPTH` deep. Compiled code does too: on the frames debug builds
keep (`gdnc::StackFrame::depth`), and in release builds by a count in the
functions that may call themselves (`gdnc_recursion.cpp`).
`mirror_check.py` watches the limit; `tests/conformance/gdnc/endless_recursion.gd`
covers it.

**Variables written through `self.`.** Godot's compiler records `self.x = v`
as a lookup by name, which `gdnc_self_members.cpp` makes a plain write where
`GDScriptInstance::set()` would store the value as it is: no setter or getter,
and a value of the variable's type or, between bool, int and float, one it
converts as an assignment does. `mirror_check.py` watches that function;
`tests/conformance/gdnc/self_members.gd` covers it. Elsewhere, and for
setters, getters, engine properties, engine methods and signals through
`self.`, the emitter goes straight to what the lookup would find while
`gdnc::is_running_self()` holds, and looks it up by name otherwise:
`self_access.gd` and `self_gone.gd` cover it.

**Calls by name on compiled objects.** In release builds, a call by name
on a value holding an object with a compiled script calls the script's
method directly where it has one (`gdnc::call_named()` in
`bridge/src/gdnc_runtime_values.h`, from `emit_dynamic_call()`), skipping
`Variant::callp()`, `Object::callp()` and `ScriptInstanceExtension::callp()`.
It relies on those reaching the script instance first, with nothing but
the `free()` check before it (the debug lock, `OBJ_DEBUG_LOCK`, is why
debug builds keep the engine's call), and on the result starting nil.
`mirror_check.py` watches all three; `untyped_compiled_calls.gd` covers it.

**A function aborted by an error.** Where a runtime error ends a function
(OPCODE_BREAK), the interpreter's debug build returns the return type's
empty value (`construct_empty_value_for_data_type()`, inside
`DEBUG_ENABLED` at the end of `GDScriptFunction::call()`) and its release
build returns null. `ScriptEmitter::fail_runtime()` copies both: the empty
value in debug, null in release for any return type compiled code holds in
a Variant. Should Godot make the two builds agree, change
`fail_runtime()` to match and update docs/debugging.md ("Release builds
after a runtime error"). `mirror_check.py` watches the block
(`engine_gdscriptfunction_call_exit`); `typed_dictionary_assign_exact.gd`
covers it in release.

**Cleared temporaries.** At the end of each statement the interpreter clears
the temporaries that may hold an object, judged by their slot, not by the
value's type: every container shares the untyped slots
(`GDScriptByteCodeGenerator::add_temporary()`, `pop_temporary()`,
`clear_temporaries()`). The recorder records the same clears
(`in_cleared_slot()` in `gdnc_recorder.cpp`), as a release build goes on
after a failed read with what the temporary held. `mirror_check.py` watches
the three functions; `missing_key_leftovers.gd` covers them in release.

**Failed reads.** In a release build a failed `base[key]` writes null on an
untyped base (`OPCODE_GET_KEYED`), and leaves its target as it was on a
typed one (`OPCODE_GET_KEYED_VALIDATED`, `OPCODE_GET_INDEXED_VALIDATED`):
what the temporary held, or the empty value typed temporaries start with
(`temporary_slots`). `emit_keyed()`, `index_failure()` and
`failed_read_release()` in `gdnc_emitter_flow.cpp` do the same.
`mirror_check.py` watches the three opcodes;
`failed_read_after_temporary.gd` and `fuzz.py --failing` cover them.

**Untyped operators.** The interpreter evaluates operands whose types are
not both built-in (`write_binary_operator()` in
`modules/gdscript/gdscript_byte_codegen.cpp`, and every unary operator but
those on known types) with `OPCODE_OPERATOR`, which keeps, per place, the
operand types of its first run and their validated evaluator: while the
types stay the same it uses that evaluator (a debug build never for
division and modulo), otherwise `Variant::evaluate()`. Invalid operands on
the first run stop the function; later, a debug build stops on any failure
of `Variant::evaluate()`, while a release build goes on with its value. The
two evaluators differ where `evaluate()` checks more: int shifts with a
negative operand, int and int vector division and modulo by zero (the
validated evaluator divides in C++: ARM's result), an int vector divided by
a float zero (infinities), `%` formatting errors (an engine error and the
format string) and `in` of a String or StringName in a freed object (an
engine error and false). Compiled code keeps the same record per place
(`evaluate_at()` in `gdnc_runtime_operators.h`, `evaluate_at_place()` and
`validated_result()` in `gdnc_runtime_operators.cpp`). `mirror_check.py` watches
`vm_operator`, `codegen_binary_operator` and the evaluators
(`operator_Shift*`, `operator_DivNZ*`, `operator_ModNZ_int`,
`operator_StringFormat`, `operator_ObjectHasProperty*`);
`untyped_shift_negative.gd`, `in_freed_object.gd`,
`string_format_errors.gd`, `vector_float_division_zero.gd` and
`operator_place_types.gd` cover them.

**Script instances answering by name.** A compiled script instance answers
the engine's `get()`, `set()`, `get_property_list()`,
`property_can_revert()`, `property_get_revert()` and `validate_property()`
as `GDScriptInstance`
does (`modules/gdscript/gdscript.cpp`): member variables, then each level of
the script chain in turn, the script's own first, with that level's own
constants, static variables, signals, methods and inner classes and then its
own hook (`_get()`, `_set()`...); `_validate_property()` gets each property
in `PropertyInfo`'s Dictionary form (`property_info_*`). `bridge/src/gdnc_instance.cpp` has the
callbacks; `describe_level()` and `link_classes()` in `class_info.cpp` find
each level's names. `mirror_check.py` watches the six functions
(`script_instance_*`); `script_hooks_per_level.gd` and
`validate_property.gd` cover them.

**Script hooks, construction and load-time messages.** `GDNCScript`
answers the script hooks as `GDScript` does in an exported game:
`has_static_method()`, `instance_create()` (an object of another engine
class refused, with the stop in the debugger of
`GDScriptLanguage::debug_break_parse()`), `_get()` and `_set()` of a
script value (`script/source`, constants, static variables, static
functions as Callables of their class), `get_constants()` and
`get_members()` (the script's own; group entries named as
`GDScriptCompiler::_prepare_compilation()` names them, `member_name()`,
which the debugger's member list also uses), `new()` by name
(`call_new()`: after `_new()` finds no method, `GDScript::callp()`'s
turn to the native class's `new()`), `reload()` (refused while instances exist unless
state is kept; otherwise static variables initialised afresh,
`reload_statics()` in `class_info.cpp`), static initialisation on one
thread at a time, as `GDScriptCache::get_full_script()` loads a script
holding its one lock (`ensure_static_init()`,
`static_init_threads_cycle.gd`), engine classes as values made one at a time
(`intern_native_class()` compiles a GDScript for each, and GDScript's
parser fills its annotation table on first use without a lock,
`engine_gdscriptparser_constructor`; `native_class_value_threads.gd`), and the defaults of
`get_member_line()` and the editor-only hooks. Typed Array and Dictionary
literals are built as `OPCODE_CONSTRUCT_TYPED_ARRAY` and `_DICTIONARY` build
them (`typed_array()`, `typed_dictionary()`), a failed `_init()` is reported
with `Variant::get_call_error_text()`'s text (`engine_call_error_text()`),
and the engine errors Godot prints while compiling a script at load (a
folded constant call such as `posmod(5, 0)`) are recorded by the compiler
(`record_load()` in `gdnc_compiler.cpp`) and printed when the compiled
script loads, and again at each `reload()` (`print_load_errors()`). A script
that fails to compile is reported with the error `GDScript::reload()`
prints for it, its "Parse Error: " or "Compile Error: " taken off
(`first_reload_error()`). `mirror_check.py` watches each (`engine_gdscript_*`,
`vm_construct_typed_*`, `engine_variant_get_call_error_text`); the
conformance tool compares the engine's own error messages, which shows a
change.

**Constants folded on the device.** The analyser folds constant
expressions while it compiles a script, and some of the values depend on
the machine: math functions (`sin()`, `pow()`, `ease()`...), `**`,
constructors taking an angle, `lerp()` of rotations, a NaN an invalid
operation makes, a float converted to an int out of range (also where the
analyser converts a constant to the type it is assigned to), a shift by 64
or more, Color's OKHSL members and its 8-bit members of a NaN, GDScript's
`convert()` out of range, and `type_exists()`, which asks the class list
of the engine it runs on (an export template has no editor classes). The
compiler
learns which expression each folded constant came from (patch 0004) and
describes how to compute it with the engine calls the analyser made
(`gdnc_fold.cpp`), following the analyser's reductions step for step;
compiled code makes those calls on the device (`fold_*()` in the runtime).
The compiler replays each recipe and refuses a script ("GDNC bug") where it
does not give Godot's value bit for bit, so a missed reduction fails the
build instead of computing another value. `mirror_check.py` watches the
reductions, the math-library utility functions and constructors, `**`,
the shifts and those Color members (`fold_*`);
`tests/conformance/gdnc/folded_*.gd` show a change, run
with `--target linux-x86_32` (another CPU and math library than macOS).
The engine's debug-only checks (`ERR_`/`WARN_` macros under `MATH_CHECKS`
or `DEBUG_ENABLED` in `core/`) are listed by file and line in
`compiler/modules/gdnc/gdnc_debug_checks.gen.h`, which `mirror_check.py`
generates and checks: on a new pin it fails with "CHANGED debug checks";
`mirror_check.py --update` rewrites the table, and
`tests/conformance/gdnc/folded_debug_checks.gd` (debug and `--release`)
shows whether folding still meets them. A folded step that meets one gives
Godot's value in debug builds and is computed in release builds, and the
load errors it caused print in debug builds only (`print_load_errors()`).
The bytecode generator stores constants equal here in one slot; the
recorder gives each read the constant it is of (`SlotConstants` in
`gdnc_recorder.h`) and refuses a script where it cannot be certain.
A constant Array or Dictionary is one object wherever Godot's analyser made
one (`find_shared_constants()` in `gdnc_emitter.cpp`, which goes by the
objects themselves, `Array::id()` and `Dictionary::id()`;
`constant_identity.gd`).

**Built-in scripts.** The compiler finds GDScript sub-resources of `.tscn`
and `.tres` files by their headers, read with Godot's own tag parser
(`builtin_scripts_in()`), and those of binary files by loading
the files that name `script/source` (`find_builtin_scripts()` in
`compiler/modules/gdnc/gdnc_compiler.cpp`). For Run Compiled it rewrites
the files in text form (`rewrite_builtin_scripts()`, binary ones saved as
text first) into a pack the game loads, remapping binary paths with
`.remap` entries as Godot's export does. Both read Godot's text format: a
`[sub_resource]` header with a type and an ID in any order, strings escaped
as `c_escape_multiline()` does, `;` comments, values that end at a line's
end outside brackets, and GDScript's `script/source` property. `mirror_check.py` watches these
(`text_sub_resource_header`, `text_string_escape`, `c_escape_multiline`,
`gdscript_source_property`). The export instead swaps each built-in script
for a stand-in while Godot customizes the file
(`GDNCExportPlugin::_customize_scene()`), keeping the values a scene sets
through a placeholder instance (`GDNCScript::make_stand_in()`); that relies
on `EditorExportPlatform::_export_customize()`, `SceneState::_parse_node()`
and `PlaceHolderScriptInstance` working as they do now. `tools/phase3_check.py`
covers both: text and binary scenes whose built-in scripts have values set
in the scene, run from source and exported (where they must arrive
converted to binary).

**Engine memory read natively.** Reference counts, Array storage, packed
array elements, String lengths, empty Strings and packed arrays (zero
bytes), the values inside Variants (String, Array,
Dictionary..., and the transforms, Basis, AABB and Projection they point to), Dictionary entries with int, StringName and String keys, a
StringName's text, an object's ID and an object's script instance are read straight from the engine's memory. Each
layout is found and checked against the engine's own answers when the
library loads; if a release changes it, that path turns itself off and the
engine's slower path is used instead. Nothing breaks, but the speed is lost
silently, so check after an upgrade: build a project's library with
`python3 tools/run_compiled.py tests/projects/phase3 --headless`, then run
it with `--verbose` (`godot --headless --verbose --path tests/projects/phase3
-- --gdnc`). Every `GDNC: native ...` and `GDNC: Arrays read natively` line
must be there, and none may say `off` or `through the engine`. If one does,
find the new layout in the engine file its code comment names. One line is
not a layout: `String methods through the engine` names the String
methods (`substr()`, `chr()`) that no longer have the hash
`register_types.cpp` asks for; take each new one from the String entry of
the new `extension_api.json` (godot-cpp's generated `string.cpp` uses the
same).

Some native paths also copy the engine's rules for the data they read,
which a layout check cannot see. Diff these on every upgrade and port any
change (`native_packed_access.gd` and `name_comparisons.gd` cover them):

- **Packed arrays** (`packed_get()`, `packed_set()` in `gdnc_runtime_arrays.h`,
  which `get_indexed_engine()` and `set_indexed_engine()` also use for
  numeric packed arrays held untyped; `untyped_packed_access.gd`):
  elements are read in place and written in place only while the array
  alone holds them. `PackedLoop` (`packed_loop.gd`) reuses the elements
  and size across scalar loops only when both the packed reference and
  its storage are unique, the storage copied first where the loop is sure
  to write it, or shared where the loop only reads (`packed_loop_copies.gd`).
  Check the ownership rules of
  `Variant::PackedArrayRefBase` and `core/templates/cowdata.h` (the header, and when
  a write copies), `Variant::PackedArrayRef` in `core/variant/variant.h`,
  and the packed arrays' indexed setters in `core/variant/variant_setget.cpp`
  (a new check there, such as read-only packed arrays, must be added).
- **Typed String + String** (`string_in()`; `string_concatenation.gd`):
  the engine's operator writes into the target's String, and a target
  holding anything else is first made an empty String in place, a null
  data pointer (`CowData` in `core/templates/cowdata.h`, as `String()`).
- **Array, Dictionary and NodePath results** (`gdnc::ResultSlot`,
  `find_empty_results()`; `heap_results.gd`, `heap_results_unwritten.gd`):
  an engine method writes its result over null data, not over an empty
  value made for it, as `Array::_ref()` and `Dictionary::_ref()` release
  only what is there and an empty NodePath is null. A method of another
  GDExtension gets a value the engine made, as `Dictionary::_unref()`
  reports a null one that godot-cpp destroys (`phase3_check.py`,
  `extension`). `mirror_check.py`:
  `engine_array__ref`, `engine_array__unref`, `engine_dictionary__ref`,
  `engine_nodepath_assign`. The engine's methods that resize the Array they are
  given (`PtrToArgVectorFromArray`, for a `Vector<Variant>`, `Vector<RID>`
  or `Vector<Plane>`) crash on null data: `declare_heap_result()` gives them
  a made one, and `mirror_check.py` (`RESIZING_METHODS`,
  `engine_vector_results.gd`) fails if the engine gains another. The check at start-up calls `duplicate()` by
  its hash, from the Array and Dictionary entries of `extension_api.json`.
- **A StringName's text** (`name_characters()`, `assign_name_text()`,
  `find_name_string()`; `textual_constructors.gd`, `string_in.gd`): the
  String `StringName::_Data` keeps as `name`, which `string()` returns
  (no data is the empty String); `String(name)` copies it, and `in` with
  StringNames reads it (`OperatorEvaluatorInStringFind`,
  `InArrayFind<StringName, PackedStringArray>`). `mirror_check.py`:
  `engine_stringname_string`, `string_name_text_data`,
  `construct_string_from_name`, `operator_InStringFind_name`,
  `operator_in_strings`, `register_string_op`.
- **String and StringName `==`** (`same_string()`, `same_name()`): a
  String compares its length and then its characters
  (`String::operator==` in `core/string/ustring.cpp`), a StringName its
  data pointer (`core/string/string_name.h`). One of each
  (`same_name_text()`, `mixed_text_comparisons.gd`) compares the name's text
  (`StringName::operator==(const String &)` in `core/string/string_name.cpp`).
- **`begins_with()` and `ends_with()`** of a String or StringName
  (`text_has_edge()`), and a StringName's `length()` and `is_empty()`
  (`name_length()`; `text_tests.gd`): Godot calls a String's methods on a
  StringName by converting it (`bind_convert_method`). `mirror_check.py`:
  `string_begins_with`, `string_ends_with`, `bind_string_method`,
  `bind_string_methodv`.
- **Dictionary reads** (`dictionary_element()` and its callers in
  `gdnc_runtime_dictionary.h`; `native_dictionary_reads.gd`,
  `native_dictionary_string_keys.gd`): `[]`, `.name`, `get()`, `has()` and
  `for` with int, StringName and String keys find the entry as
  `Dictionary::getptr()` does: the typed key check, the key's hash
  (`hash_one_uint64()` of an int, a StringName's stored hash,
  `String::hash()` of a String: `string_hash()`), the HashMap's robin-hood
  probe, and the key comparison (`StringLikeVariantComparator`). `.name` also finds
  a String key by its text (`other_text_element()`;
  `by_name_and_type_tests.gd`). Any case
  it cannot settle (another key type, a typed key of another type, a
  String and a StringName that may be equal) goes to the engine. `mirror_check.py` lists every engine
  function involved (`dictionary_*`); port a change there before
  updating its snapshot, and keep `check_dictionary_layout()`'s checks
  covering it.
- **`is` with a script** (`has_script()` in `gdnc_runtime_types.cpp`;
  `by_name_and_type_tests.gd`): an object is of a script only through its
  script instance, so one whose class its script does not fit is of none
  (`OPCODE_TYPE_TEST_SCRIPT`). Only the editor makes placeholder instances;
  if a release makes them in games, `has_script()` must ask the object's
  script there too. `mirror_check.py`: `vm_type_test_script`.
- **`for` over an untyped Array** (`iter_init()`, `iter_get()` and
  `iter_next()` in `gdnc_runtime_assign.h`; `untyped_array_for.gd`): the Array
  cases of `Variant::iter_init()`, `iter_get()` and `iter_next()`
  (`core/variant/variant_setget.cpp`): an int index from 0, the size read
  again at each step, the element read in place. An index out of range
  goes to the engine, which reports it. `mirror_check.py` watches the three
  functions (`dictionary_iter_init`, `dictionary_iter_next`,
  `variant_iter_get`).
- **Constructors made in place** (`emit_construct()` in
  `gdnc_emitter_operators.cpp`, `float_to_int32()` in `gdnc_runtime_conversions.h`;
  `constructor_conversions.gd`): `Vector2(v2i)` converts each int32
  component to real_t (`Vector2i::operator Vector2()`), `Vector2i(v2)` each
  real_t to int32 with the compiled conversion's instruction
  (`Vector2::operator Vector2i()`), and the same for 3 and 4 components;
  `Color(c, alpha)` is `color.h`'s constructor. Components held untyped are
  converted in place where each is an int or a float, because
  `Variant::construct()` picks the only constructor with that many
  arguments and converts each to a double; anything else goes to the
  engine. Color with two arguments always goes to the engine (it also
  takes a String). `mirror_check.py` watches the conversions
  (`engine_vector*`), `engine_color_with_alpha` and
  `engine_variant_construct`; a new constructor with as many arguments
  as an inlined one means taking that case out.
- **Untyped values and engine properties** (`emit_untyped_field()` in
  `gdnc_emitter_members.cpp`, `property_argument()` in
  `gdnc_emitter_calls.cpp`; `untyped_property_values.gd`): `v.x` on an
  untyped value holding a vector, Color or Rect2 reads the field in place,
  as `Variant::get_named()` finds a value type's member before anything
  else. An untyped value set to an engine property goes to the setter
  directly when it holds the setter's type, or an int for a float, which
  `VariantCaster` converts to a double; anything else goes by name.
  `mirror_check.py` watches `engine_variant_get_named` and
  `engine_variant_caster`.
- **Lambda calls** (`CompiledCallable` in `gdnc_callable.cpp`;
  `lambda_lifetimes.gd`): a lambda without `self` is valid without looking
  its script up, as `GDScriptLambdaCallable::is_valid()` is (the script is
  held until shutdown). A lambda with `self` keeps its owner's pointer and
  `call()` uses it unchecked, because `Callable::callp()`, the only caller,
  calls `is_valid()` just before. `mirror_check.py` watches both
  (`engine_gdscriptlambdacallable_is_valid`, `engine_callable_callp`). If
  anything else starts calling a custom Callable's `call()` directly, look
  the owner up again in `call()`.
- **Dictionary sizes** (`dictionary_size()` in `gdnc_runtime_dictionary.h`;
  `dictionary_sizes.gd`): `size()` and `is_empty()`, typed or on an
  untyped value holding a Dictionary, read the HashMap's count (`_size`),
  as `Dictionary::size()` and `is_empty()` do. `check_dictionary_layout()`
  finds it beside the map and compares sizes with the engine's;
  `mirror_check.py` lists `dictionary_size`, `dictionary_is_empty`,
  `dictionary_hashmap_size` and `dictionary_hashmap_fields`.
- **Dictionary overwrites** (`dictionary_overwrite()` in
  `gdnc_runtime_dictionary.cpp`, from `set_keyed()`; `dictionary_overwrites.gd`):
  `d[key] = value` on a key the Dictionary holds stores the value in place
  where `Dictionary::set()` would only store it: not read-only
  (`DictionaryPrivate::read_only`), the key found as above, and the value
  of the typed value type exactly or the Dictionary untyped, so that
  `ContainerTypeValidate::validate()` passes it through (objects aside).
  `check_dictionary_writes()` finds the read-only pointer and the typed
  value type and compares native writes with the engine's.
  `mirror_check.py` lists `dictionary_private` and `dictionary_set`.
- **Array writes** (`set_indexed()` in `gdnc_runtime_indexing.h`;
  `native_array_writes.gd`): `a[i] = value` writes the element in place
  where `VariantIndexedSetGet_Array::set()` and `Array::set()` would: not
  read-only, the index in bounds (negative from the end), the value of the
  typed element type exactly (objects go to the engine) or the Array
  untyped, and the elements not shared with a copy (CowData's count 1, as
  in `packed_set()`). Anything else goes to the engine.
  `check_array_writes()` finds `ArrayPrivate`'s `read_only` and `typed`
  and compares native writes with the engine's. `mirror_check.py` lists
  `array_private`, `array_set` and `array_indexed_set`.
- **`x in array`** (`array_has()`; `array_in_integers.gd`): ints, bools
  and integer vectors and rects are compared by type and bytes, as
  `Array::find()` does through `Variant::hash_compare()`, in an untyped
  Array or one typed with the value's type; anything else goes to the
  engine. `mirror_check.py` lists `array_find` and `operator_InArrayFind`.
- **`Array.front()`, `back()`, `has()` and `find()`** on a typed Array
  variable (`array_element()`, `array_find()`; `array_reads.gd`): the first
  or last element read in place, and the elements compared as
  `StringLikeVariantComparator` does for null, bool, int, float (a NaN
  equals a NaN), String, StringName, the integer vectors and Rect2i, and
  objects in an untyped Array. An empty Array's `front()`, `find()` with a
  start, a value of another type than a typed Array's and an object in a
  typed one go to the engine. `mirror_check.py`: `array_front`,
  `array_back`, `array_has`, `array_find`.
- **Typed Arrays of script objects** (`inherits_script_virtual()` in
  `gdnc_script.cpp`; `typed_array_scripts.gd`): `_inherits_script` is
  bound by hand with godot-cpp's hash for it (in
  `gen/include/godot_cpp/classes/script_extension.hpp`); after updating
  godot-cpp, check the hash is unchanged. It reads a GDNCScript from the
  engine object (`Object::_extension` and the instance pointer after it,
  the layout `find_callback_layout()` checks) and falls back to godot-cpp's
  lookup before that layout is known.

- **String characters written** (`string_set_char()` in
  `gdnc_runtime_containers.cpp`; `string_index_writes.gd`): `text[i] = c` writes the
  character in place while the String alone holds its data, with
  `VariantIndexedSetGet_String::set()`'s checks (a one-character String,
  the index negative from the end). `mirror_check.py`: `string_indexed_set`.
- **A String loop's characters** (`string_character()` in
  `gdnc_runtime_containers.cpp`; `string_loop_characters.gd`): each character,
  `substr(i, 1)`, is written over the loop variable's own one-character
  String while it alone holds its data, else made by the interface's
  UTF-32 constructor, except the characters `append_utf32()` replaces
  (NUL, a lone surrogate, past U+10FFFF), which `substr()` copies as they
  are and so still makes. If either function changes which characters
  it keeps, change the check to match. `mirror_check.py`: `string_substr`,
  `string_append_utf32`, `string_append_utf32_unchecked`,
  `interface_string_new_utf32_len`.
- **A String's character read by index** (`string_get_char()` in
  `gdnc_runtime_containers.cpp`; `string_index_reads.gd`): `text[i]` made as a
  loop's character is, with `VariantIndexedSetGet_String::get()`'s bounds.
  The engine makes it with `String::chr()`, which replaces the characters
  above, so those are left to it. `mirror_check.py`: `string_indexed_set`
  (the whole struct), `string_chr`, `string_append_utf32`.
- **Packed array `==`** (`same_packed()`; `generic_packed_equality.gd`):
  sizes, then the elements as `Vector::operator==` compares them
  (`are_spans_equal()`, `Span ==`). `mirror_check.py`: `vector_equal`,
  `are_spans_equal`, `span_equal`.
- **Typed `in` a packed array of numbers** (`packed_has()`, `has_number()`;
  `packed_search.gd`): `Vector::find()` with the int or float converted to
  the element type. `mirror_check.py`: as the untyped one below.
- **Untyped `in`** (`packed_find()`, `string_has()`,
  `evaluate_native_in()`, `evaluate_at_place()`; `packed_in.gd`,
  `string_in.gd`): the operand types each `in` evaluator is registered for,
  `Vector::find()` with the operand converted to the element type, and
  `String::find()` (no empty String found). `mirror_check.py`:
  `operator_in_*`, `operator_In*`, `engine_string_find`,
  `engine_vector_find`, `engine_span_find`.
- **Untyped loops over numbers, vectors, packed arrays and Strings**
  (`iter_init_other()`, `iter_next_other()`, `iter_get_other()`;
  `emit_loop_op()`'s bounded loops; `generic_bounded_loops.gd`,
  `bounded_for_loops.gd`): `Variant::iter_*()` and the interpreter's
  `OPCODE_ITERATE_*` for each type. `mirror_check.py`: `vm_iterate_*`,
  `variant_iter_get`.
- **Vector `/` and `%`** (`vector_div()`, `vector_mod()`, `has_zero()`,
  `evaluate_vector()`; `int_vector_division.gd`,
  `float_maths_division.gd`): integer vectors check every component for
  zero, as `OperatorEvaluatorDivNZ`/`ModNZ` do, and divide with
  `Math::division_no_overflow()`/`modulo_no_overflow()`; float vectors,
  Colors, Quaternions, transforms and Basis divide as their operators do
  (godot-cpp's copies). `mirror_check.py`: `operator_DivNZ_*`,
  `operator_ModNZ_*`, `vector*i_div_*`, `vector*i_mod_*`,
  `math_*_no_overflow_int32_t`, `operator_Div_float_maths`, `file_*` for
  the maths headers.
- **Number utilities** (`utility::max_numbers()` and the others,
  `emit_number_utility()`, and `infer_local_types()`'s result types;
  `inferred_utilities.gd`, `utility_typed_numbers.gd`): `max()`, `min()`,
  `clamp()`, `abs()`, `sign()` and `lerp()` of ints and floats compute
  what `VariantUtilityFunctions` does and give its result type.
  `mirror_check.py`: `utility_*`, `utility_check_*`.
- **Native local arrays** (`NativeArray` in `gdnc_runtime_indexing.h`,
  `find_native_arrays()`; `native_arrays.gd`, `native_array_reads.gd`,
  `native_array_writes.gd`, `native_array_edges.gd`): `[i]` negative from
  the end, `resize()` taking an int with new elements zero, `fill()`,
  `clear()` and `append()` as `Array`'s own code. A `range()` loop that
  indexes one by its variable checks the bounds once, before the loop
  (`range_fits()`, `check_native_ranges()`; `native_array_ranges.gd`),
  which relies on how the interpreter counts: up by the step until the end
  is reached, the variable wrapping on overflow. `mirror_check.py`:
  `array_indexed_set`, `array_resize`, `array_fill`, `array_push_back`,
  `array_clear`. For `Vector2i` in particular, check that new elements
  are still zero vectors (`array_element_initialize` and
  `variant_default_storage`), including after clearing and growing again.
  The debugger and bounds errors reconstruct a typed Array from the
  native elements. Check the type and contents in `native_arrays.gd`.
- **PackedStringArray reads, writes and moves** (`packed_string_get()`,
  `packed_string_set()`, the packed `assign()` of a temporary;
  `packed_string_reads.gd`, `packed_string_writes.gd`,
  `packed_string_array_moves.gd`, `packed_array_results.gd`): an element
  read into a variable holding that String already does nothing, as
  `CowData::_ref()` does, and so does writing an element its own String;
  a String is written in place only while the array alone holds its
  elements (otherwise the engine copies them first), the index negative
  from the end as `INDEXED_SETGET_STRUCT_TYPED`'s setter takes it; a
  temporary moves in where its Variant alone holds the array (the count
  read as for packed arrays above).
  `mirror_check.py`: `engine_cowdata__ref`, `setget_typed`,
  `vm_iterate_*packed`.
- **Value fields and indexes** (`write_component()`, `write_column()`,
  `emit_value_index()`; `value_index.gd`, `value_fields.gd`): `v[i]`,
  `basis[i] = c`, a Transform3D's `basis` and `origin` and a
  Transform2D's or Projection's columns, as the `INDEXED_SETGET_STRUCT_*`
  and `SETGET_STRUCT` macros define them. `mirror_check.py`:
  `setget_builtin_*`, `setget_struct_members`.
- **Variants stored and objects returned** (`assign()` of heap value
  types, `object_result()`; `variant_assign_values.gd`,
  `object_results_ptrcall.gd`): a Transform, Basis, AABB or Projection
  stored as `Variant::operator=` does, and an engine method's object result
  written as `PtrToArg<Ref<T>>` and `VariantInternal::object_assign()` do,
  with `ObjectID::is_ref_counted()`. `mirror_check.py`:
  `engine_variant_assign`, `engine_variant_reference`, `engine_ptrtoarg_ref`,
  `engine_variantinternal_object_assign`, `engine_objdata_ref_pointer`,
  `engine_objectid_is_ref_counted`.
- **Literal formats of ints and Strings** (`text_parts()` in the emitter,
  `format_text()`; `text_formats.gd`): `String::sprintf()` for `%d` and `%s`
  with a width, `0` and `-` flags; any other placeholder, or a value of
  another type, goes to the engine. `mirror_check.py`: `string_sprintf`,
  `string_lpad`, `string_rpad`, `string_num_int64`.
- **String formats** (`format_validated()`; `string_format_errors.gd`):
  `OperatorEvaluatorStringFormat`, whose errors are engine errors; used
  only where the interpreter caches that evaluator (typed operands, and a
  release build). `mirror_check.py`: `operator_StringFormat`.
- **`len()` and GDScript's utilities** (`length_of()`, `gdscript_utility()`;
  `len_values.gd`, `gdscript_utility_values.gd`). `mirror_check.py`:
  `engine_gdscriptutilityfunctions_len`, and
  `file_gdscript_utility_functions` for the whole file
  (`gdnc_utility.cpp` copies each function).
- **The debugger's polls** (`DEBUG_LINE_INTERVAL`, `DebugFrame::enter()`
  in `gdnc_debugger.cpp`; `tools/debugger_check.py`): compiled code asks
  the debugger every 64 lines, and again when the engine starts a new
  frame (its idle poll runs just before). `mirror_check.py`:
  `engine_enginedebugger_line_poll`, `main_iteration_debugger`.

Two layouts have no slower path:

- **Variant:** generated code reads simple Variants in place (the type,
  then the value at offset 8; `gdnc_runtime_values.h`). `check_variant_layout()`
  tests it when the library loads; if it fails, every compiled script is
  disabled with an error, and GDNC must be fixed before release.
- **Profiling counters:** `EngineProfilingInfo` in
  `bridge/src/gdnc_language.cpp` copies `ScriptLanguage::ProfilingInfo`
  (`core/object/script_language.h`), because the extension API describes
  it without its last field. Nothing checks it at run time, and a mismatch
  corrupts the engine's memory while Godot's profiler runs: diff the
  struct on every upgrade (`mirror_check.py` flags a change as
  `profiling_info`). The counters themselves are atomic as
  `GDScriptFunction::Profile`'s are (`engine_gdscriptfunction_profile`).
