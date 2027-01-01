# Profiling release builds with native profilers

A release build is what players run, so it is the most faithful thing to
measure (requirements.md §8.7, level 3). Its library carries no names, but
every GDNC export writes symbol files that native profilers read, so their
samples show your GDScript functions and `.gd` lines.

Godot's own profiler works on compiled *debug* builds; see
[debugging.md](debugging.md).

## Where the symbol files are

Each export writes them into the project, under the build's fingerprint,
which the export log prints (`GDNC: compiling scripts for ..., build key 1a2b3c4d`):

```
.godot/gdnc/symbols/<fingerprint>/
    functions.json                 every compiled function's address range, .gd file, name and first line
    libgdnc.macos.template_release.dylib.dSYM    macOS
    .build-id/<xx>/<rest>.debug                    Linux
    libgdnc.windows.template_release.x86_64.dll.pdb   Windows
```

A preset that builds several libraries (macOS universal, iOS, visionOS,
Android) writes a subfolder for each, named by target (`macos-arm64/`,
`ios-simulator-arm64/`, `android-arm32/`...). For a universal library,
use the subfolder of the architecture it ran as.

`.godot/` is never exported and is normally not committed, so keep the
folder of every build you publish (copy it next to the release in your own
archive). A profiler matches the files to the library by its ID (the
Mach-O UUID, the ELF build ID or the PDB GUID), so a rebuilt library needs
its own files.

The debug info names `.gd` files by their path on the machine that
exported. To see source lines on another machine, map that path (each tool
below has a setting for it).

## macOS: Instruments

1. Profile the exported app (Instruments > Time Profiler > choose the app).
2. Instruments finds the `.dSYM` through Spotlight if the symbols folder is
   indexed (it is not inside `.godot/` by default: Spotlight skips hidden
   folders). Otherwise use File > Symbols..., select the GDNC library, and
   add the `.dSYM`.
3. Samples in compiled code then show as
   `gdnc_script_731855530::fn0__init(...)`, with `item.gd` lines in the source view.

`xctrace` and `atos` use the same `.dSYM`:

```sh
atos -o .godot/gdnc/symbols/<fingerprint>/[macos-arm64/]libgdnc.macos.template_release.dylib.dSYM/Contents/Resources/DWARF/libgdnc.macos.template_release.dylib -l 0x0 0x2c80
```

### Without Xcode: tools/profiler.py

Instruments and `xctrace` need a full Xcode. With only the Command Line
Tools, `tools/profiler.py` samples a running export through lldb (stopping
it every 50 ms) and names GDNC's frames from the matching `.dSYM`:

```sh
python3 tools/profiler.py <pid> MyGame.app/Contents/Frameworks/libgdnc.macos.template_release.dylib .godot/gdnc/symbols
```

It prints the innermost GDNC frame of each sample ("self") and every GDNC
function on the stack ("inclusive"); `--lines` also counts samples by
`.gd` line, `--samples N` sets how many to take (500), and `--stacks FILE`
keeps the raw stacks.
Don't use `sample`: it crashes stripped GDNC release libraries (the cause is
not yet known).

## Linux: perf

`perf` finds debug files by build ID. Add the build's file to perf's
cache once, then record and report as usual:

```sh
perf buildid-cache --add .godot/gdnc/symbols/<fingerprint>/.build-id/<xx>/<rest>.debug
perf record -g ./MyGame.x86_64
perf report
```

`perf annotate` then shows the `.gd` lines.

perf usually cannot run inside containers (it needs
`perf_event_paranoid` and kernel support); the checks verify the debug
files with gdb and addr2line instead (`tools/debug_check.py`,
`tools/phase6_check.py`), and perf itself is a manual step.

## Windows: VTune, Superluminal, Visual Studio

The DLL names its `.pdb` by file name only. Add the symbols folder to the
profiler's symbol path:

- **VTune:** Project Properties > Binary/Symbol Search > add the folder.
- **Superluminal:** Settings > Debugging > Symbol Locations > add the folder.
- **Visual Studio / WPA:** Tools > Options > Debugging > Symbols > add the
  folder (or set `_NT_SYMBOL_PATH`).

Compiled functions then show as `gdnc_script_<n>::fn<k>_<name>`. Line
information in the `.pdb` comes from the same `#line` directives.

## Reading the names

`gdnc_script_<n>::fn<k>_<name>` is function `<name>` of script `<n>`;
`functions.json` lists which `.gd` file that is. `Frame<k>` types belong to
function `<k>`'s coroutine (a function that uses `await`). See "Reading the
generated code in a debugger" in [debugging.md](debugging.md).
