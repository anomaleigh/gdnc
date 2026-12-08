# Exporting a compiled game

With GDNC in a project, Godot's normal Export button (or
`godot --headless --export-release <preset> <path>` in CI) produces a
fully compiled game. No `.gd` file ships (requirements.md §8.3).

## What happens in an export

Every export preset (macOS, Linux, Windows, Android, iOS, visionOS) gains a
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
   Godot's own GDExtension export then ships it. The editor, and a game
   the editor runs, load their own copies of the bridge (Godot's
   `editor_hint` and `editor_runtime` feature tags), so an export, even a
   failed one, never touches them;
3. adds the `gdnc` feature tag, which switches the runtime bridge on in the
   exported game;
4. leaves every `.gd` file out. The scripts' `class_name` entries and UIDs
   stay, so `ProjectSettings.get_global_class_list()` and `uid://`
   references work as in an interpreted export. In their place it leaves a
   `.gd.remap` file for each script, as GDScript's own export does, so a
   game that lists its scripts with `DirAccess` (test runners, mod
   loaders) finds the same names;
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

Internally the export builds the library when it starts
(`bridge/src/gdnc_export_build.h`) and leaves the `.gd` files out as it
goes. Each export also generates
a fresh 32-byte key, which is compiled into the game library (requirements.md
§7). **Protect Strings** (below) uses it. The export log
shows only its fingerprint (`build key 1a2b3c4d`), which a game run with
`--verbose` prints too, so you can match a build to its export.

If a script cannot be compiled, the export fails and its log lists the
compiler's errors (`res://file.gd:line: ...`). The library from an earlier
export is deleted first, so a failed export never ships stale code. On the
command line, the editor then exits with code 1.

Windows, Linux, macOS and Android games can all be exported from any one of
the desktop systems; Android needs no NDK, as its runtime pack carries the
part of the NDK a link needs. iOS and visionOS games need a Mac with Xcode,
whose compiler GDNC uses for them, as Godot's own export of them does.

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
Turn on **Keep Symbols** (`gdnc/keep_symbols`) in the preset for a build you ship: its symbol files are
then kept until you delete them. Those of every other export are replaced
by the next export for the same target (platform and architecture) and
configuration, so exports made while developing do not pile up (each set
is tens of MB).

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

Names built at run time (`call("on_" + event)`) and reflection over scripts
(`get_method_list()`, `get_property_list()`, `inst_to_dict()`) cannot be
followed. A project that has any keeps every name, and the export log and
the report say where.

Three export options, under **GDNC**, all off by default:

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
| `gdnc-host-<version>-<host>.zip` | `gdnc`, zig, the runtime headers, licences | 154 MB (macOS arm64) |
| `gdnc-runtime-<version>-macos-arm64.zip` | the runtime for macOS games | 20 MB |
| `gdnc-runtime-<version>-linux-x86_64.zip` | … for Linux x86-64 games | 28 MB |
| `gdnc-runtime-<version>-linux-arm64.zip` | … for Linux arm64 games | 32 MB |
| `gdnc-runtime-<version>-windows-x86_64.zip` | … for Windows games | 35 MB |
| `gdnc-runtime-<version>-<target>.zip` | one for each other target: macOS x86-64, Linux x86-32 and arm32, Windows arm64 and x86-32, Android (arm64, arm32, x86-64, x86), iOS and visionOS (device and simulator) | |

A universal macOS export needs both macOS runtime packs; iOS and visionOS
each need their device and simulator packs. Host packs are published for
macOS, Linux and Windows, each on arm64 and x86-64.

When the editor opens with nothing cached, it downloads the host pack and
the runtime pack for the machine it runs on in the background (174 MB on
a Mac), and prints its progress in the Output panel; meanwhile the Run
Compiled button is dimmed and its tooltip says how far it has got. An export started
before that finishes waits for it. While an export or Run Compiled
downloads and compiles, a small GDNC window shows the step (with a
download's size), the time taken and a moving bar, and the editor stays
responsive; Godot gives plugins no steps in its own export progress
window. Its **Cancel** button (or Escape) stops the work: a download at
once, a compile once the files already compiling finish (a second or
two). The export then fails as cancelled, or Run Compiled runs nothing,
and no library is left behind. Closing the editor stops the
download, and the next start begins it again. Each other target (a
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
toolchain (the setting or `GDNC_TOOLCHAIN`) is never updated. The addon itself cannot be replaced while the editor has it
loaded: when it is from another release than the toolchain, the Output
panel says so once per start, with the link to the new
`gdnc-addon-<version>.zip`; replace `addons/gdnc` with the folder in it and
restart the editor.

To remove the toolchain, delete its folder. Repeat exports are incremental:
compiled objects are cached in the project's `.godot/gdnc/`, which is safe
to delete. zig's own cache is there too (`zig-cache/`, not the usual
`~/.cache/zig`): after each build it keeps only the C++ runtime zig builds
once per target, and it is emptied when the toolchain changes, so it does
not grow with exports.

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
breakpoints ([debugging](debugging.md)). It needs a main scene: in a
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
  the simulator, visionOS).
