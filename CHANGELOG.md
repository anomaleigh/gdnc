# What's new in GDNC

Newest release first. To update, download the release's
`gdnc-addon-<Godot version>.zip` (the [install](README.md#install) link),
replace the project's `addons/gdnc` with the folder in it, and restart the
editor.

## 1.0.0-rc2.3 for Godot 4.8 rc2 (2026-12-06)

### Fixed

- **Exports and Run Compiled work in Windows editors.** In rc2 and rc2.1,
  the toolchain a Windows editor downloaded never matched its runtime
  packs, so every export and Run Compiled failed there, after downloading
  everything a second time. Editors on macOS and Linux, and games already
  exported, were not affected. The release now checks that every pack
  matches before publishing.

### New

- **Exports report their build** in the Output panel: how long compiling the
  scripts took, as Run Compiled does.

### Changed

- **Version numbers follow Godot's.** GDNC 1.0.x is for Godot 4.8, and each
  later Godot minor version gets the next one (1.1.x, then 1.2.x).
- **The addon loads only in Godot 4.8** (any 4.8 patch release). Another
  Godot version refuses it with Godot's own message, since GDNC is built for
  one Godot release.
- One more known difference is documented: a float constant too large for
  an int, converted to one, can give another result when the game runs on
  a different kind of CPU than the one that built it
  ([requirements.md](requirements.md), out-of-range conversions of
  constants).

## 1.0.0-rc2.1 for Godot 4.8 rc2 (2026-12-06)

### New

- **Run Compiled is an icon button** (a play icon with a lightning bolt)
  beside Godot's run buttons. While GDNC downloads its toolchain in the
  background, the button is dimmed and its tooltip shows how far the
  download has got.
- **A progress window instead of a frozen editor.** While an export or Run
  Compiled downloads and compiles, a small GDNC window shows the step (with
  a download's size), the time taken and a moving bar, and the editor stays
  responsive.
- **Updates arrive by themselves.** Each time the editor opens, GDNC checks
  for a newer toolchain for your Godot version and downloads it in the
  background; the next export or Run Compiled uses it. When the addon
  itself is out of date, the Output panel says so once, with the link to
  the new one.
- **Run Compiled reports its build** in the Output panel: when compiling
  starts and how long it took.

### Faster

- Compiled code is faster throughout, most of all untyped code: untyped
  logic now runs 3.4–4.9× faster than interpreted (1.9–4.5× in rc2), and
  the battle-board game's matches 5.5× faster (4.9×). See the
  [benchmarks](docs/benchmarks.md).

### Fixed

- A RefCounted script's object stays alive while one of its functions
  runs, as in GDScript. Before, dropping the object's last other reference
  inside one of its functions could free it mid-function, and
  `get_reference_count()` read one lower than interpreted.
- In release builds, a script `Logger` that frees or changes objects when
  an error is printed no longer leaves the rest of that line using the old
  ones.
- Exporting a scene with a built-in script no longer prints "Required
  virtual method GDNCScript::_update_exports must be overridden".
- A double-precision Godot build (`precision=double`) now gets a clear
  error and GDNC stays off, instead of crashing. GDNC supports
  single-precision Godot, as the official builds are.
- The addon zip no longer holds an empty entry named after itself.

## 1.0.0-rc2 for Godot 4.8 rc2 (2026-12-06)

The first public release candidate.
