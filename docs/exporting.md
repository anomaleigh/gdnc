# Exporting a compiled game

With GDNC in a project, Godot's normal Export button (or
`godot --headless --export-release <preset> <path>` in CI) produces a
fully compiled game. No `.gd` file ships (requirements.md §8.3).

## What happens in an export

Every export preset (macOS, Linux, Windows, Android, iOS, visionOS, Web) gains a
**GDNC** group of options.
The main one, **Compile Scripts** (`gdnc/compile_scripts`), is on by
default; the others are below. With it on, the export:

1. compiles every script the preset exports with `gdnc build`. Debug or
   release follows the preset's "Export With Debug". Files the preset
   leaves out (its export filter, selected files, and include and exclude
   filters) are not in the game, so they are not compiled, and the
   scripts that are compiled cannot see them, as the interpreter cannot in
   an interpreted export: a script left out cannot be loaded, its
   `class_name` does not exist, and an error in it does not matter. A
   `load()` of one returns null with the interpreter's errors. A script
   the export ships that preloads one, extends one or names its class
   would fail to load in the exported game, so the export fails with the
   interpreter's error for it, as for any script that cannot be compiled;
2. writes the game's GDNC library to the path the project's GDNC
   `.gdextension` lists for the platform (in the addon,
   `addons/gdnc/bin/libgdnc.<platform>.template_<debug|release>...`).
   Godot's own GDExtension export then ships it, except on Windows and
   Linux, where GDNC ships it beside the game under the export file's name
   (`Game.exe` gets `Game.dll`, `Game.x86_64` gets `Game.x86_64.so`) with
   a `.gdextension` naming that file. A Windows game named as a system
   library Godot loads (`hid.exe`, `version.exe`) keeps the `libgdnc` name,
   as Windows could load the game's DLL in that library's place. An export of the game data alone (a
   `.pck` or `.zip`) keeps the `libgdnc` name, as it ships no library. The addon's
   `.gdextension` names the editor's libraries only, as Godot's Asset
   Library requires of a download: when it names none for the export, the
   export first adds a line for each export library at the end of its
   `[libraries]` section and changes nothing else. If the file cannot be
   written, the export fails and lists the lines to add by hand. The editor, and a game
   the editor runs, load their own copies of the bridge (Godot's
   `editor_hint` and `editor_runtime` feature tags), so an export, even a
   failed one, never touches them;
3. adds the `gdnc` feature tag, which switches the runtime bridge on in the
   exported game;
4. leaves every `.gd` file out. The scripts' `class_name` entries and UIDs
   stay, so `ProjectSettings.get_global_class_list()` and `uid://`
   references work as in an interpreted export. In its place each script
   has a file with one line of text and no code, of the name GDScript's own
   export gives it: `x.gdc` with an `x.gd.remap`, or `x.gd` if the preset
   exports scripts as text. So a game that lists its scripts with
   `DirAccess` and loads what it finds (Dialogic's animations, test
   runners, mod loaders) works the same;
5. compiles built-in scripts (scripts saved inside a scene or resource
   rather than as a `.gd` file) with the rest, and replaces each with its
   compiled class, without its source, while Godot's export customizes the
   file. The file is then saved and shipped as any other: converted to
   binary, and seen by the other export plugins that change scenes and
   resources (Godot's shader baker and dedicated server export among
   them). Godot hands a file to the plugins in the order they were added:
   those before GDNC's get the original script, those after get the
   compiled one; the file shipped has only the compiled one either way.
   Values a scene sets on a built-in script's variables are kept, in text
   (`.tscn`, `.tres`) and binary (`.scn`, `.res`) files alike.
   In a project with built-in scripts, a scene or resource whose `@tool`
   script gives a resource that leads back to itself (`first.parent = self`)
   can crash the editor here: Godot follows it without end, for any export
   plugin that looks through resources. Saving the built-in scripts as `.gd`
   files avoids it, as GDNC then has none to look for.

Internally the export builds the library when it starts
(`bridge/src/gdnc_export_build.h`) and leaves the `.gd` files out as it
goes. Each export also generates
a fresh 32-byte key, unless `GDNC_BUILD_KEY` gives one (below), which is
compiled into the game library (requirements.md §7). **Protect Strings**
(below) uses it. The export log never shows the key, only the build's
fingerprint (`build key 1a2b3c4d`): it is new for each export, and a game run
with `--verbose` prints it too, so you can match a build to its export.

With **Protect Strings** on, a new key changes nearly every script's code, so
each export compiles nearly all of them again. To compile only the scripts that
changed, and those whose code depends on them, keep one key (64 hex digits) in
the environment variable `GDNC_BUILD_KEY`. Empty, it means a new random key;
any other value that is no such key fails the export. With **Compile Scripts**
off it is not read. Keep the key private: it also stands in `.godot/gdnc` and
on the compiler's command line. Two exports with the same key hide a script's
constants with the same keystreams, so whoever has both can learn about the
constants that changed, or that an added one moved, without the key.

If a script cannot be compiled, the export fails and its log lists the
compiler's errors (`res://file.gd:line: ...`). The library from an earlier
export is deleted first, so a failed export never ships stale code. On the
command line, the editor then exits with code 1. Templates for new scripts
(`script_templates`, or the folder the project setting
`editor/script/templates_search_path` names) are not compiled: a file there
holding `_BASE_`, `_CLASS_` or `_TS_` is no script, and loads in no game.

Windows, Linux, macOS and Android games can all be exported from any one of
the desktop systems; Android needs no NDK, as its runtime pack carries the
part of the NDK a link needs. iOS and visionOS games need a Mac with Xcode,
whose compiler GDNC uses for them, as Godot's own export of them does.
Web games need Emscripten ([below](#web-exports)).

Some presets build several libraries in one export:

- **macOS universal** builds arm64 and x86-64 and joins them into one
  universal library.
- **iOS** and **visionOS** build for the device and the simulator, written
  as one `.xcframework`; Godot's export turns it into the framework the
  Xcode project links.
- **Android** builds one library for each architecture the preset enables.

Turn the option off for presets you build by hand (as `tools/debug_check.py`
does to ship a library with separate debug info).

Each export also writes the build's symbol files to
`.godot/gdnc/symbols/<fingerprint>/` (a subfolder for each library or
slice when the preset builds several), for crash reports and profilers
([debugging.md](debugging.md), [profiling.md](profiling.md)). macOS symbol
files need Xcode's command line tools (`dsymutil`): a macOS export from
another system, or from a Mac without them, writes none and the log warns.
Web exports have no symbol files.
Turn on **Keep Symbols** (`gdnc/keep_symbols`) in the preset for a build you ship: its symbol files are
then kept until you delete them. Those of every other export are replaced
by the next export for the same target (platform and architecture) and
configuration, so exports made while developing do not pile up (each set
is tens of MB).

## Checking the build at runtime

The export plugin writes the preset's **Compile Scripts** choice to the
boolean project setting `gdnc/compiled`. It is `true` for compiled exports
and `false` for interpreted exports. In both cases, `gdnc/version` contains
the GDNC add-on version as a string (for example, `"1.0.0-rc6.2"`).
No setup is needed. The plugin
leaves the source project's `project.godot` unchanged.

For a benchmark label, use a default of `false` so the same code works
when running from the editor or exporting without the plugin.

```gdscript
var compiled := bool(ProjectSettings.get_setting("gdnc/compiled", false))
var version := str(ProjectSettings.get_setting("gdnc/version", ""))
$Label.text = "GDNC " + version if compiled else "GDScript"
```

This reports the export option. **Run Compiled** runs from source and
does not set either value.

## A clean export

Turning **Compile Scripts** off exports the scripts as GDScript, but Godot
still ships GDNC's `.gdextension` and its library for the platform, if an
earlier compiled export left one in `addons/gdnc/bin/`; the game loads the
library, which stays inert. The export libraries' lines a compiled export
added to the `.gdextension` for libraries that were never built (other
platforms, or a compile that failed) are taken out first, as Godot's export
would fail on them ("Failed to copy shared object"); a compiled export
for one of those libraries adds them all back. An extension cannot leave itself out of an export,
so for a clean export, with nothing from GDNC, also add `addons/gdnc/*` to
the preset's **Filters to exclude files/folders** (Resources tab). The game then
ships the same files as the project would without GDNC. The GDNC options
say so while Compile Scripts is off and the addon is still exported; an
export that compiles with the addon excluded fails, as its game could not
load its compiled scripts.

## Export templates

A compiled game is made for the exact Godot your editor is, and could crash
on another. So an export is refused if its template, the installed one or
the preset's custom one, was not built from the same Godot commit as the
editor. Godot's official templates for the editor's version always are.

To use templates you build yourself, build them from a git checkout of the
editor's commit (`git checkout 4.8-stable` for the official 4.8 editor);
build options, such as leaving modules out, can differ. Godot's source
archives do not work: an engine built from one does not name its commit, so
GDNC cannot tell what it is. An editor built from one is not checked
against its templates, for the same reason.

With **Compile Scripts** off, GDNC checks nothing: any template works.

## Web exports

A web export needs one thing more than the others, and some a second:

1. **Emscripten**, the compiler Godot's web templates are built with, in
   exactly their version: 6.0.12 for Godot 4.8. GDNC does not download it.
   Install it with [emsdk](https://emscripten.org/docs/getting_started/downloads.html):

   ```sh
   git clone https://github.com/emscripten-core/emsdk.git
   cd emsdk
   ./emsdk install 6.0.12
   ./emsdk activate 6.0.12
   ```

   (on Windows, `emsdk` in place of `./emsdk`), then name the `emsdk`
   folder in the editor setting `gdnc/web/emscripten_path` (Editor
   Settings, search for "emscripten"). The environment variable `EMSDK`,
   which `emsdk_env` sets, comes before the setting; with neither, GDNC
   uses the `em++` on PATH. With none, or another version, the export
   fails and says which version it needs.
2. **Extensions Support** on, in the preset's Variant options, for exports
   that ship the compiled scripts beside the engine (below): debug exports,
   and the release exports listed there. Without it such an export fails and
   says so. A preset that has it on can keep it on for every export.

**A release export links the compiled scripts into Godot's web engine**, the
fastest way: GDNC builds the game its own engine from Godot's, unchanged but
for the scripts in it, and the export holds the same files as an interpreted
one. This takes a minute or so, and the preset's settings stay as they were.

**Some exports ship the scripts beside the engine instead**, as a
`libgdnc.web...wasm` file to upload with the game's others, on Godot's
template with Extensions Support:

- debug exports;
- games with another GDExtension that has a web library, with Extensions
  Support on (without it, Godot leaves that extension out);
- presets with a custom release template of their own;
- projects whose `addons/gdnc/gdnc.gdextension` is from before 1.0.0-rc5;
- when Godot's standard web template is not installed.

They behave the same, and [benchmarks.md](benchmarks.md#web-exports) has the
speed and download size of both. The export's output names the method when it
links: "the game's scripts are linked into the web engine".

**Thread Support**, in the same options, can be on or off: GDNC builds for
either. With it on, the site must send the headers Godot's threaded web
games need (`Cross-Origin-Opener-Policy: same-origin` and
`Cross-Origin-Embedder-Policy: require-corp`).

A browser gives a page much less stack than a program has. A function that
calls itself through the engine (`call()`, a signal, a Callable) should stay
within 500 levels; deeper, the page can stop with "Maximum call stack size
exceeded". A compiled function that calls itself directly ran 2,000 levels
deep in Chrome.

Not available on the web: symbol files, so crash reports and profilers show
no script lines, and Run Compiled, which runs on your machine. Godot's
debugger has not been tried with compiled web games.

## Names in release builds

A release export strips names (requirements.md §7): the library keeps only
the GDScript names something looks up at run time, and compiles the rest as
unnamed native code. Kept are:

- engine callbacks (`_ready`, `_process`, `_get`...), `@export` and
  `@export_storage` variables, signals, `class_name`s and inner classes;
- every name the scripts use by name (`call("hit")`, `connect`, a
  property of an untyped value), and every word of a String, StringName
  or NodePath constant (`"stats:hp"` keeps `stats` and `hp`);
- every name that appears in a scene or resource, text (`.tscn`, `.tres`)
  or binary (`.scn`, `.res`, compressed or not), or in `project.godot`
  (connections, property overrides, animation tracks, autoloads).

Everything else (functions, variables and constants only your own code
uses directly) is left out. Behaviour does not change; error messages keep
`res://file.gd:line` and show `<stripped name>` for a stripped function.
Debug exports keep every name. A project that keeps call stacks in
release builds (**Always Track Call Stacks**, [debugging.md](debugging.md#call-stacks-in-release-builds))
also keeps the name of every function, which its frames report.

`gdnc report --names` prints the kept names with the reason for each, and
the stripped ones:

```sh
gdnc --headless --path <project> --script <toolchain>/gdnc_cli.gd -- report --names
```

Names built at run time (`call("on_" + event)`, `self[key]`, `key in self`,
an animation track's path) and reflection over scripts (`get_method_list()`,
`get_property_list()`, `inst_to_dict()`) cannot be followed. Nor can they
where a script reaches such a method another way: `call("get", key)`,
`names.map(get)`, or the name of a method that lists names anywhere in its
text (`call("get_property_list")`). A project that has any keeps every name,
and the export log and the report say where. A Callable given a written name
at once, `node.set.bind("visible", false)`, is none of these.

Three export options, under **GDNC**, all off by default, and shown only
while Compile Scripts is on:

| Option | Effect |
| --- | --- |
| **Keep Public Names** (`gdnc/keep_public_names`) | Also keeps every name without a leading underscore, for mods and other code that calls the game by name ([modding.md](modding.md)). |
| **Strip Names Aggressively** (`gdnc/strip_names_aggressively`) | Strips even when the project uses names at run time. The export log warns about each place; code there that looks up a stripped name fails as if the name did not exist. |
| **Protect Strings** (`gdnc/protect_strings`) | Stores String, StringName and NodePath constants XOR-ed with a keystream derived from the build key, decoded once when first used, so `strings` does not list them. A light layer only: the key is in the game. Strings inside Array and Dictionary constants, script paths, and names the game keeps (a `class_name`, for example) stay readable. |

## The toolchain

Compiling needs the GDNC toolchain: the `gdnc` compiler, zig, and the GDNC
runtime prebuilt for each target. It is one self-contained folder; nothing
else is installed, and nothing goes on PATH. The editor looks for it in
this order:

1. **A copy you already have:** the `GDNC_TOOLCHAIN` environment variable,
   or else the editor setting `gdnc/toolchain/path`. Nothing is
   downloaded, so the folder must hold the runtime of every target you
   export to (`runtime/<target>/`); an export for a missing one fails and
   names the pack to unpack there.
2. **The cache:** `<editor data folder>/gdnc/gdnc-host-<Godot version>-<OS>-<arch>/`,
   next to Godot's export templates. The editor data folder is, for example,
   `~/Library/Application Support/Godot` on macOS.
3. **A download** when the editor opens, in the background, from `GDNC_DOWNLOAD_URL`, or else the
   editor setting `gdnc/toolchain/download_url`. Left empty, as it is
   by default, that is the GitHub release `godot-<Godot version>` for the
   running Godot, which holds the newest GDNC for that Godot version.
   Downloads go through the editor's proxy (Editor Settings > Network >
   HTTP Proxy) when one is set, as Godot's Asset Library's do.

Downloads come in packs, so an export fetches only what it needs:

| Pack | Holds | Size |
| --- | --- | ---: |
| `gdnc-host-<version>-<host>.zip` | `gdnc`, zig, the runtime headers, licences | 153–166 MB (macOS arm64: 156 MB) |
| `gdnc-runtime-<version>-macos-arm64.zip` | the runtime for macOS games | 20 MB |
| `gdnc-runtime-<version>-linux-x86_64.zip` | … for Linux x86-64 games | 29 MB |
| `gdnc-runtime-<version>-linux-arm64.zip` | … for Linux arm64 games | 33 MB |
| `gdnc-runtime-<version>-windows-x86_64.zip` | … for Windows games | 36 MB |
| `gdnc-runtime-<version>-<target>.zip` | one for each other target: macOS x86-64, Linux x86-32 and arm32, Windows arm64 and x86-32, Android (arm64, arm32, x86-64, x86), iOS and visionOS (device and simulator), web (with and without threads: 52 MB each, as they also hold Godot's web engine, ready to link into) | |

A universal macOS export needs both macOS runtime packs; iOS and visionOS
each need their device and simulator packs. Host packs are published for
macOS, Linux and Windows, each on arm64 and x86-64.

When the editor opens with nothing cached, it downloads the host pack and
the runtime pack for the machine it runs on in the background (176 MB on
a Mac), and prints its progress in the Output panel; meanwhile the Run
Compiled button is dimmed and its tooltip says how far it has got. An export started
before that finishes waits for it. While an export or Run Compiled
downloads and compiles, a small GDNC window shows the step (with a
download's size), the time taken and a moving bar, and the editor stays
responsive; Godot gives plugins no steps in its own export progress
window. Its **Cancel** button (or Escape) stops the work: a download at
once, a compile once the files already compiling finish (a second or
two; a compiler that has not stopped ten seconds later is ended). The
export then fails as cancelled, or Run Compiled runs nothing,
and no library is left behind. Closing the editor stops the
download, and the next start begins it again; if the editor is killed
during a compile, the compiler ends too. Each other target (a
universal macOS export needs the x86-64 one too) adds its runtime pack on
its first export. Every pack is checked against the `.sha256` file published
next to it and unpacked into the cache. To keep the host pack small, it
carries only the parts of zig that GDNC's targets need (a third less to
download than all of zig), and `gdnc` is built for size.

A runtime pack is only ever used with the host pack of the same release.
**Updates:** each time the editor opens, it compares the cached packs with
the `.sha256` files published beside them. When a newer GDNC is out for
your Godot version (a bug fix), it downloads the host pack and every
runtime pack you have into `gdnc/update/` in the background, and the next
export or Run Compiled switches to them; exports meanwhile use the old
ones. Command-line exports (`--export-release`) do not check. A local
toolchain (the setting or `GDNC_TOOLCHAIN`) is never updated. When the
project's addon is from another release than the toolchain, the editor
asks once per start whether to update it: **Update and Restart** downloads
the new `gdnc-addon-<version>.zip`, checks it against its `.sha256` and
that it is from the toolchain's release, replaces the addon's files and
restarts the editor (commit them if the project is under version control).
If anything fails, nothing is changed, and the Output panel says why and
gives the link to update by hand: replace `addons/gdnc` with the folder in
the zip and restart the editor.

To remove the toolchain, delete its folder. Repeat exports are incremental:
compiled objects are cached in the project's `.godot/gdnc/`, which is safe
to delete. zig's own cache is there too (`zig-cache/`, not the usual
`~/.cache/zig`): after each build it keeps only the C++ runtime zig builds
once per target, and it is emptied when the toolchain changes, so it does
not grow with exports.

### Without an internet connection

With no connection, nothing breaks that already works:

- Opening the editor with nothing cached prints one warning in the Output
  panel (the toolchain could not be downloaded; the next export tries
  again), and the editor carries on.
- The check for a newer release gives up quietly, and the cached packs
  keep working.
- An export that needs a pack that is not cached (the first export, or
  the first for another platform) fails, naming the pack, and leaves no
  partial files. It never falls back to an interpreted export. A
  connection that drops gives up after 30 seconds without progress.

To install by hand, for a machine that is offline or should not download
anything, use the same packs from a machine that is online:

1. From the release `godot-<Godot version>`
   ([godot-4.8.stable](https://github.com/anomaleigh/gdnc/releases/tag/godot-4.8.stable)),
   download `gdnc-addon-<version>.zip`; the host pack for the machine that
   exports, `gdnc-host-<version>-<host>.zip`, where `<host>` is
   `macos-arm64`, `macos-x86_64`, `linux-x86_64`, `linux-arm64`,
   `windows-x86_64` or `windows-arm64`; and a runtime pack,
   `gdnc-runtime-<version>-<target>.zip`, for each platform you export to
   (the table above; a universal macOS export needs both macOS ones, and
   iOS and visionOS each need their device and simulator ones). Each has
   a `.sha256` file beside it to check it against (`shasum -a 256` on
   macOS and Linux, `certutil -hashfile <file> SHA256` on Windows).
2. Install the addon as in the [README](../README.md#install).
3. Unzip the host pack into a folder of its own, for example
   `gdnc-toolchain`. Unzip each runtime pack into
   `gdnc-toolchain/runtime/<target>/`, where `<target>` is the end of the
   pack's name (`gdnc-runtime-4.8.stable-windows-x86_64.zip` goes in
   `runtime/windows-x86_64/`). On macOS, clear the quarantine of files
   downloaded in a browser: `xattr -dr com.apple.quarantine gdnc-toolchain`.
4. Set the editor setting `gdnc/toolchain/path` (Editor Settings, search
   for "toolchain") to that folder, or the `GDNC_TOOLCHAIN` environment
   variable for command-line exports.

GDNC then downloads nothing and checks for no updates; an export for a
platform whose runtime is missing fails, naming the pack to unzip and
where. To update, repeat the steps with the newer release's packs: the
host pack and its runtimes must come from the same release.

To use a toolchain built from this repository, point the setting or
`GDNC_TOOLCHAIN` at it:

```sh
python3 tools/build_gdnc.py              # the compiler (once)
python3 tools/package_toolchain.py       # build/toolchain/gdnc-toolchain-<version>-<host>/
python3 tools/package_toolchain.py --zip # also the packs and .sha256 files a release publishes
```

`--link-zig` links the installed zig instead of copying it. That is quicker
for development, and the folder then only works on that machine.

**macOS signing.** Released macOS host packs are signed with a Developer ID
and notarised when the release has the signing secrets
(`tools/sign_macos.py`); otherwise they are signed ad hoc. Packs you build
yourself are signed ad hoc, which is fine on the machine that built them. If you copy one to
another Mac by downloading it in a browser, macOS quarantines it and
refuses to run `gdnc` and zig; clear that with

```sh
xattr -dr com.apple.quarantine /path/to/toolchain
```

The editor's own download sets no quarantine flag.

## Run Compiled

The editor's **Run Compiled** button (a play icon with a lightning bolt,
beside Godot's run buttons) builds the project's library
for your machine with the same toolchain and runs the game compiled,
without exporting. It asks for the compiled build through the environment
(`GDNC_RUN_COMPILED=1`), so the game's own command-line arguments are
unchanged; running the game from a terminal with `-- --gdnc` does the same.
It runs the game as the editor's Play button does: its output goes to the
Output panel, the Stop button stops it, and the debugger stops at
breakpoints ([debugging](debugging.md)). Like Play, it runs a debug build
with the debugger attached, which costs speed in both: measure a game's
speed in an exported release build. It needs a main scene: in a
project without one (or whose main scene is missing), it says so and runs
nothing, where Play would ask for one and then run it interpreted. The build replaces the library games run from the editor
load; if it fails, the plain bridge is put back, so the project still
plays interpreted. In a project with built-in scripts, the build also
writes `.godot/gdnc/builtin_scripts.pck`: their scenes and resources with
each built-in script replaced by its compiled class, which the game loads
over the project's own files. With a pack loaded, Godot lists `res://`
folders as they were when the game started, so a file the game itself
writes into `res://` while running is found by name but not listed until
the next run (exported games cannot write there at all). It also lists
them in alphabetical order, as an exported game does, where a plain run
gets the order the file system keeps; Godot leaves the order of
`DirAccess.list_dir_begin()` unspecified, and `get_files()` is always
sorted.

Scripts in a folder Godot ignores (one with a `.gdignore` file, one
holding another project's `project.godot`, or one whose name starts with
a dot) are not part of the project, so they are not compiled and do not load in a
compiled run; a test script started with `--script` from such a folder
reports `GDNC: no compiled script`. Remove the `.gdignore` to compile
it with the project.

A script that another add-on's export plugin leaves out of the game
(`skip()` in its `_export_file()`, as add-ons do with their editor code) is
compiled all the same, as GDNC compiles before the files are exported. Its
file is not in the game, but `load()` finds it, where an interpreted game
gets null. To leave it out, add it to the preset's exclude filter.

## From the command line

Exports in CI need nothing beyond the usual command, plus a toolchain:

```sh
GDNC_TOOLCHAIN=/path/to/toolchain godot --headless --export-release "Linux" build/game.x86_64
```

The compiler can also be run directly. `gdnc build` is what an export runs:

```sh
<toolchain>/gdnc --headless --path <project> --script <toolchain>/gdnc_cli.gd -- \
    build --target linux-x86_64 --config template_release <absolute path of the library>
```

## Checks

- `tools/phase3_check.py`: debug and release macOS exports through the
  plugin.
- `tools/phase5_check.py`: the download, a failing export, Windows, and
  Linux exports run in Docker.
- `tools/phase6_check.py`: release builds (stripping, kept names, Protect
  Strings, mods), symbol files and `gdnc symbolize`.
- `tools/phase7_check.py`: every export platform (macOS universal, Linux
  x86-32 and arm32 in Docker, Windows arm64 and x86-32, Android, iOS in
  the simulator, visionOS, the web in headless Chrome).
