# What's new in GDNC

Newest release first. To update, download the release's
`gdnc-addon-<Godot version>.zip` (the [install](README.md#install) link),
replace the project's `addons/gdnc` with the folder in it, and restart the
editor.

## Unreleased

### Added

- **`GDNC_BUILD_KEY`**: an export with this environment variable (64 hex
  digits) uses it as its build key instead of a new random one. With
  **Protect Strings** on, later exports then compile only the scripts that
  changed and those whose code depends on them; a new key changes nearly all
  of them.

## 1.0.0-rc7.3 for Godot 4.8 (2027-01-01)

### Fixed

- **Cancel works while an export or Run Compiled compiles**: on Windows and
  macOS the button, and Escape, did nothing when a click in the editor had
  started the work. On Windows, ending a compiler that does not stop now
  ends the compiles it started too, which could keep the window open.
  A tap on a touchscreen counts too.
  Reported by [David Eaton](https://github.com/deaton1337).
- **`roundi(0.49999999999999994)` on 64-bit Windows** gives 1, as Godot's
  own Windows build does; it gave 0. Its negative likewise.
- **A plain `[...]` in a constant Array or Dictionary typed with packed
  arrays** (`const T: Dictionary[int, PackedInt32Array] = {1: [1, 2]}`)
  arrived empty when passed to a function, or set on a script's or an engine
  object's property. Godot keeps it an Array and converts it there, and so
  does GDNC now. Reported by [easymod0](https://github.com/easymod0).
- **A class of another GDExtension that answers an engine property itself** is
  asked for it at every line, also when the game loads the extension while it
  runs: a line that had read the property before got the engine's own value.
  Found with [dmsmaxim](https://github.com/dmsmaxim).
- **A `_get()` of an extending script is asked for the signals and functions
  of the script it extends**, where that script uses one by its bare name
  (`changed.emit()`), as Godot asks it.

### Optimisations

- **`front()`, `back()`, `has()` and `find()` on an Array** read it without
  calling the engine: about 2.5× as fast as in rc7.2 in our benchmark of short
  arrays.
- **`begins_with()` and `ends_with()` on a String or StringName**, and
  `is_empty()` and `length()` on a StringName, read the text in place.
- **`floorf()`, `ceilf()` and `roundf()`** are computed without calling the
  engine.
- **A variable with only a setter is read directly by other scripts**
  (`if enemy.health > 0`, where setting `health` emits a signal), and one with
  only a getter is set directly: 44 % less time in a benchmark that mostly
  reads such variables. Suggested by [easymod0](https://github.com/easymod0)
  ([#25](https://github.com/anomaleigh/gdnc/issues/25)).
- **Code that uses many properties runs faster the first time**: each place in
  a script that reads or sets a property of an engine class searched all of
  Godot's classes on its first run, and no longer does: the first call of a
  function that sets properties of a `Resource` in 200 places takes under 1 ms
  instead of 10.8 ms. Found and first solved by
  [dmsmaxim](https://github.com/dmsmaxim).

The average is now 6.5× over 115 benchmarks (6.6× over 112 in rc7.2): two of
the three new ones are below the average.

## 1.0.0-rc7.2 for Godot 4.8 (2026-12-31)

### Fixed

- **Untyped code keeps its speed after an `if` that is not taken**: the
  statement after it now takes the fast way there too. Untyped packed arrays
  written through `self.` (`self.positions[i] = x`) cost the same as without
  it, and a loop counting in an untyped packed array (`if health[i] > 2:`)
  runs up to 40 times as fast as before. Reported and measured by qpeq
  (github, [#16](https://github.com/anomaleigh/gdnc/issues/16)).
- **`script.is_tool()` gives `true` for a `@tool` script**: it always gave
  `false` in a compiled game, so add-ons that ask it refused their own
  scripts (Gaea loaded none of its graphs' nodes).
- **A constant Array or Dictionary of classes compiles everywhere**: with
  `const ALL = [Sword, Shield]` in an inner class, or another file's inner
  classes in such a constant, the C++ made from the script did not compile.
  Reported by William Lehmus (Facebook).
- **`has_script_method()` tells only of the functions the script itself
  declares**, as in Godot: it gave `true` for those of its base scripts too.

### Optimisations

- **Untyped `-x`, `+x` and `~x` on numbers** no longer call the engine:
  `if place < -wall:` in untyped code runs up to 2.5 times as fast as before (5 % on a
  benchmark that does more than that).
- **Loops over a packed array fresh from `duplicate()`** (`var px :=
  points.duplicate()`, then `px[i] *= scale` in a loop) take the fast way from
  the first pass, about 6 times as fast as before.
- **Comparing a StringName with a String** (`node.name == "Door"`,
  `id == &"door"`) no longer calls the engine, and an untyped value compared
  with a StringName literal takes a shorter way: loops of untyped comparisons
  take about a quarter less time, typed ones about a tenth.

## 1.0.0-rc7.1 for Godot 4.8 (2026-12-30)

### Fixed

- **The compiler no longer crashes on some projects** ("corrupted
  double-linked list" or signal 11 when building or exporting, mostly on
  Linux): from 1.0.0-rc7 it could use memory it had freed when a project has
  lambdas or functions whose names start with `_`. On every platform the same
  mistake left a few functions of a release build without the check that
  stops endless recursion as GDScript does. Reported by qpeq (github,
  [#20](https://github.com/anomaleigh/gdnc/pull/20)) and gitshipdone (github,
  [#21](https://github.com/anomaleigh/gdnc/issues/21)), each with its cause
  and fix.
- **The compiler no longer crashes on scenes that use each other** (two
  levels with a door to each other) where a script of theirs preloads one of
  them, as it did in 1.0.0-rc7.
- **Untyped packed arrays reached through `self.` cost less to change**:
  `self.heights[i] += self.speeds[i] * self.delta`, with none of them typed,
  took a second reference to the array on every pass and now changes it in
  place, as it does without `self.`. Reported and measured by qpeq (github,
  [#16](https://github.com/anomaleigh/gdnc/issues/16)).
- **Everyday code that gained little from compiling now gains more**: a
  Dictionary's String keys used as fields (`item.count += 1`, on save data
  and JSON), `body is Enemy` and `node as Control` on nodes that are
  something else, a property set through an untyped variable, and `load()`
  of a file that is loaded already.
- **`state in [State.RUN, State.JUMP]` is much faster**: a list of constants
  written in place is made once, not at every test.
- **A text's characters read by index are faster**: `line[i] == "#"`, as in
  level files and small parsers.
- **An untyped value put into a typed variable costs no call again**
  (`var item: String = items[i]`), as before 1.0.0-rc7. Found by qpeq
  (github, [#16](https://github.com/anomaleigh/gdnc/issues/16)), who counted
  the instructions.
- `minf(x, 0.0)` and `maxf(0.0, x)` give the zero GDScript gives when `x` is
  the other zero (`-0.0` beside `0.0`): on 64-bit ARM they could give the
  wrong one, which `1.0 / x` and `atan2()` show.
- **Loops over packed arrays that use `absf()`, `clampf()`, `maxf()`, `sqrt()`
  and the like, negation or float division** can now compute several elements
  at a time in release builds, as those with plain arithmetic do. So can
  loops over a `PackedColorArray` or `PackedVector4Array`, and those that
  make a vector or colour from numbers.
- **`x in packed_array` is faster** for a packed array of numbers, the more so
  the longer the array: several elements are compared at a time.
- **Texts made with `%d` and `%s` are faster**, with several values
  (`"%s: %d" % [name, count]`) or a width (`"%02d:%02d" % [minutes, seconds]`).

## 1.0.0-rc7 for Godot 4.8 (2026-12-28)

### Fixed

- **A mod can await the game's coroutines**: `await item.open()` in a mod went
  on at once with an object as the result, where the function waits. The
  same went for static functions, lambdas and other Callables given to a mod.
- **A release build finds the methods the engine calls on any object**: a
  script's own `get_rid()` (its object used as a RID), `_set_text()` (text
  typed into a Control with the focus) and `get_meshes()` (a `VoxelGI` being
  baked) were not called in a release build, whose names are stripped.
- **A release build no longer crashes after a script error** on a value of a
  built-in type: with a null `enemy`, `enemy.items.has("key")` used the null
  as a Dictionary. The step now gives an empty one, after the error. The same
  for a new variable: `var items: Array = enemy.items`. Godot's own release
  build can crash there.
- **A failed cast no longer ends the function in a release build**: after
  `null as Array` or `5 as Enemy` the rest of the function was skipped, where
  Godot's release build goes on. It now goes on too, after the error.
- **`str` used as a value no longer gives broken strings**: `",".join(
  numbers.map(str))`, or `var to_text := str` and `to_text.call(5)`, gave
  values that crashed the game when used, in debug and release builds.
- **A release build no longer waits forever for a signal of null**: after
  `await enemy.died` with a null `enemy`, the rest of the function never ran.
  It now goes on after the error, as in Godot.
- **A project with an empty `str()` in a script exports again**: the C++ made
  from it did not compile. As in Godot, the line now reports an error when it
  runs.
- **A script's `resource_path` is its file again** where the script has a
  constant or static variable of that name. The same for its other names that
  are also members of Godot's `Script`, such as `resource_name`.
- **`Animation.method_track_get_params()` no longer crashes the game**, in
  debug and release builds. Reported by frozenwill (#17).
- **Resources in a static list load when their own script uses the list**:
  with `static var items: Array[Item] = [load("a.tres"), ...]` in a script
  that `item.gd` preloads, each of them failed to load ("Can't load
  dependency"). Reported by dmsmaxim, with a fix (#18).
- **A constant Array or Dictionary typed with an engine class keeps its
  type**: `const NONE: Dictionary[String, Material]` was refused by a
  parameter of that type. Reported by dmsmaxim, with the fix (#18).
- **An engine method called on an object of the wrong class no longer crashes
  a release build**: after `var node: Node = made` with an object that is no
  `Node`, which GDNC reports there, `node.queue_free()` used it as one. The
  call is now refused, with an error. The same for `free()` of a `RefCounted`,
  which was deleted while still in use. Godot's own release build can crash
  at both.
- **An error printed while a value is converted now names its line**: with
  `return value` in a function returning a `Color` and a text that names no
  colour, the backtrace said line 0, or the line before.
- **Calling a function of a freed object no longer crashes the game**, as in
  an `_exit_tree()` that calls an autoload while the game closes: it reports
  the error and goes on. The same for a second `free()` and a loop over a
  freed object. Godot checks these only with a debugger attached.
- **A freed object given to the engine** (`parent.add_child(freed)`,
  `node.owner = freed`) is no longer read: the engine gets null, and the
  script the error. It could crash or corrupt memory, as in Godot. One given
  as a RID gives an empty RID, and one freed by the loop over it ends the loop.
- **A resource loaded with `ResourceLoader.load_threaded_request()` no
  longer crashes the game** when its script preloads another resource with
  that same script and a setter reads it: the preload was loaded again,
  inside itself, without end.
- **A static variable made from a preloaded scene** (`static var pool =
  [SCENE.instantiate()]`) is no longer sometimes empty when the script is
  loaded with `load_threaded_request()` and the scene uses that script: a
  busy computer could set it before the scene had loaded.
- **A script's preloaded resource loads before its static variables are set**
  also where the resource's script is waiting for that script to load.
- **A base script that names a script extending it, and preloads its own
  scene**, has its static variables set before the scene's resources are
  made, as in Godot: such a resource read them empty as it loaded.
- **A scene whose script preloads the scene itself stays loaded**, as in
  Godot: loading it again read its file again until the script used the
  constant, and lost the changes the game had made to the scene's resources.
- **A preloaded scene whose scripts use the script that preloads it loads
  with that script**, as in GDScript, instead of at its first use, where it
  could cause a hitch: an enemy that preloads its bullet, whose script tests
  `is Enemy`, or a bullet script that preloads its own scene.
- **A parameter's default value of another type than the parameter is
  converted**, as in GDScript: `func delete(rows: PackedInt32Array = [1, 2])`
  called without its argument got an empty array in a release build, and an
  error in a debug build. The same went for the other types GDScript converts
  by itself, such as an Array default for any packed array, or a String made
  by a call for a StringName.
- **Objects are freed in the same order as in GDScript** when a function
  returns, an instance goes, a lambda or a waiting coroutine is dropped, and
  within a statement or when a later variable takes a finished loop's place. Code
  that runs as an object is freed (`NOTIFICATION_PREDELETE`) could run in the
  opposite order, and so find an object it uses already gone.
- **Objects held by static variables are told when the game quits**: their
  `NOTIFICATION_PREDELETE` code never ran then. Objects left in a reference
  cycle now lose their scripts in GDScript's order too.
- **`null as SomeScript` gives `null`** where the value was an empty object:
  `typeof()` gave `TYPE_OBJECT` for it. Casting a value that is no object to a
  script's class now gives GDScript's own error message.
- **A value put in a typed array or dictionary it does not fit is named in
  full in the error**, as in GDScript: `Array[String]` or
  `RefCounted (enemy.gd)`, where it said `Array` or `Object`.
- **A script error in a class with a name says so**, as in GDScript:
  `at: Enemy.hit (res://enemy.gd:12)`, in the output and the editor's error
  list. It gave the function's name alone.
- **An error while a default value is worked out names the function's line**
  in its backtrace, and `get_stack()` does; both said line 0.
- **A game that finds its scripts by listing a folder** (`DirAccess`) finds
  and loads them, as Dialogic does its text and portrait animations: the
  export left out the `.gdc` files such code looks for. Each is now there
  under its usual name, with no code in it.
- **A script that cannot load in an exported game has no functions there**, as
  in GDScript. One that names an editor class (`EditorInterface`), as many
  add-ons' scripts do, does not load in a game; other scripts could still call
  its static functions and use its static variables and inner classes, where
  GDScript reports an error. A script that extends such a script now gives
  GDScript's own error too.
  The scenes and resources such a script preloads are loaded before it fails,
  as in GDScript, with the code and errors of their own scripts.
  A script that extends one naming itself (as most with a `class_name` do)
  fails with it too; it stayed usable.
  Its errors are all there now: one was left out where a script used a
  constant list or dictionary made from such a script's constants.
- **`assert()` runs nothing in a release build**, as in GDScript. GDNC left out
  the test alone: a call in the condition or the message still ran, as in
  `assert(map.add_monster(player))`, and cost its time.
- **Exporting a project with a resource that leads back to itself no longer
  crashes the editor**, as Pixelorama's panel layouts do, whose halves know
  the layout they are in. Godot follows such a resource without end when an
  export plugin looks through resources, which GDNC did in every export. It
  now does so only in a project with built-in scripts, to replace them.
- **A function that calls itself without end no longer crashes the game**: it
  stops at 2048 calls within each other, as in GDScript, with GDScript's
  "Stack overflow" error in a debug build.
- **A script printed or made a String reads as in GDScript**,
  `(res://enemy.gd):<GDScript#123>`: code that looks for `<GDScript#`, as the
  Gut add-on does, took a compiled script for something else.
- **Asking a script value about signals no longer crashes the game**:
  `some_script.has_signal("x")`, `get_signal_list()` and connecting to a
  signal it does not have.
- A script value made a String was now and then empty; its `get_script()` was
  a null object rather than null; and `set_script(null)` on it stopped calls
  of its static functions by name.
- **Writing a variable through `self.` is as fast as writing it alone** in a
  loop such as `self.buffer[i] = self.buffer[i] * 0.5`, now up to nine times
  as fast as before. Each write looked the variable up by name. After a call,
  which may free the object or give it another script, a check takes the
  lookup's place. Packed arrays and typed arrays of plain values are changed
  in place, also ones in an untyped variable, instead of through a second
  reference to them. Reported and measured by qpeq (github,
  [#16](https://github.com/anomaleigh/gdnc/issues/16)).
- **The rest of what `self.` reaches costs about what it does without it**:
  variables with a setter or getter, the engine's own properties and methods
  (`self.rotation = 0.5`, `self.set_z_index(1)`), signals
  (`self.hit.emit()`). Writing a Dictionary's key by name (`stats.hp = 5`)
  is faster too.
- **A function that goes on after its own object is freed** reports GDScript's
  error at `self.some_signal`, `self.some_method`, `await self.some_signal`
  or `self` given to a call, instead of reading freed memory.
- **A preloaded resource passed where an RID is wanted compiles**, as in
  `RenderingServer.canvas_item_add_texture_rect(item, rect, ICON)`: GDNC
  refused the script ("unsupported constant of type RID").
- **`free()` called by a script on its own object compiles**: GDNC refused a
  script calling it by that name alone.
- **A function that gives its own object another script** (`set_script()`)
  and then calls one of its functions by name calls the new script's, as in
  GDScript, or reports that it has none. It called the old one's.
- **A parameter written over no longer frees the object the caller passed**
  before the call ends, where the caller made it for the call: `f(Item.new())`.
- **A signal of a script or another constant object** (`Signal(MyScript,
  "grabbed")`, the usual way to make a static signal) compiles. It failed
  the export with "unsupported constant of type Signal".
- **Endless recursion through a constant Callable** (`Callable(MyScript,
  "go").call()` inside `go()`) reports the error in a release build, as
  other recursion does. It crashed.
- **A project with an empty built-in script exports**: a scene or resource
  that names a built-in script without any code, which the editor can leave
  behind, failed the export with "cannot load the built-in script". Godot
  ignores such a script, and now GDNC does.
- **A project with templates for new scripts** in `script_templates` exports:
  the template (`extends _BASE_`) failed the export, as no script can.
- **A failed export shows Godot's error first**, not only where it is.

## 1.0.0-rc6.10 for Godot 4.8 (2026-12-25)

### Fixed

- **A resource whose own script preloads it no longer crashes the game**, or
  stays null in that script for the rest of the run. It happened when code
  that runs while the resource loads, such as a setter, read the constant.
  The same goes for a script preloaded by one it uses while its static
  variables are set up.
- **A script that uses one that cannot load keeps the values given to its
  static variables**, as in GDScript: they were emptied again when the
  script itself failed.
- **A build no longer waits for a program that is no build.** After a build
  was cut off (a crash, a power cut), the next one could wait without end
  when the system had given the old build's process number to another
  program.
- **A full disk stops the build with an error** instead of leaving generated
  code or a library cut short.
- **No more "Resource file not found: res://2" while compiling** a project
  with a scene that has a built-in script and instances another scene.
- **A method name built at run time and given to
  `Animation.track_set_key_value()` is reported** as one a release build may
  strip, as for `track_insert_key()`.

## 1.0.0-rc6.9 for Godot 4.8 (2026-12-24)

### Fixed

- **Reading a missing key of an untyped Dictionary gives null in release
  builds**, as in GDScript. After a line that made a typed Array, a typed
  Dictionary or a packed array, `d["missing"]` could give that container
  instead, and so could a missing key or an index out of range read in the
  same line as a new container (`print([1], d["missing"])`). GDNC reports the
  error either way, and debug builds always stopped there.
- **A failed read of a typed Array or Dictionary leaves the value GDScript
  leaves in release builds**: `names[99]` of an `Array[String]` is `""`, not
  null.
- **Debug builds report the same error as Godot where two apply**: using the
  result of a method that returns nothing, called with wrong arguments
  (`x = list.clear(1)`), is about the missing result.
- **Static variables of scripts that preload each other in a circle are set
  up as GDScript sets them up**: in the same order, and a typed one read
  before its turn (an Array, a Dictionary, a packed array) is empty instead
  of null.

## 1.0.0-rc6.8 for Godot 4.8 (2026-12-23)

### Fixed

- **Exporting a game, or Run Compiled, no longer runs the game's code on
  your computer.** The compiler ran every script's static variable
  initialisers and `_static_init()`, and the autoloads' `_init()` and
  variable initialisers: they could write files or open connections during
  an export, and one that waits for something could make the export hang.
  Godot's own export runs none of them, and now GDNC's does not either. Only
  the script of a resource that your scripts `preload()` still runs, with the
  static variables it uses: GDScript takes constants from such a resource
  (`const SPEED = preload("res://data.tres").speed`) as its script leaves it.
- **A constant read from a preloaded resource with a script has the value the
  game gives it, not your computer's.** With `var demo := OS.has_feature("demo")`
  or `OS.get_name()` in the resource's script,
  `const DEMO = preload("res://data.tres").demo` kept the value it had while
  exporting: wrong wherever the game differs from the editor. It is now read
  as the game loads the script, as in GDScript.
- **A script that lists its own properties or methods indirectly sees their
  real names in release builds.** With `call("get_property_list")`,
  `names.map(get)` or `call("set", key, value)`, GDNC did not notice that the
  game finds names as it runs, and stripped them: a save system written so
  could store or look for the wrong ones. Such a project now keeps its
  names, as with `get_property_list()` called directly, and the export log
  says where.
- **An export after updating GDNC saves scenes again** where they hold a
  built-in script. Godot kept using the copies an earlier GDNC release had
  prepared, so a fix to them reached such a project only once the scene
  changed. The first export after this update takes a little longer.
- **Run Compiled no longer keeps the keyboard focus after a click**, as Godot's
  own run buttons do not: pressing Space or Enter in a script could compile
  and run the game again. Screen readers now read the button's name.
- **With Compile Scripts off, the export options that then do nothing are
  hidden** (Keep Public Names, Strip Names Aggressively, Protect Strings and
  Keep Symbols). They keep their values.

## 1.0.0-rc6.7 for Godot 4.8 (2026-12-23)

### Fixed

- **An object of the wrong class given to an engine method no longer
  corrupts memory in release builds.** After `var child: Node = other` with
  an object that is no `Node`, which GDNC reports there and Godot's release
  builds let pass, `add_child(child)` used the object as a `Node`, and could
  crash the game. The method now gets null, and reports it as in GDScript
  ("Required object ... is null"). rc6.6 fixed the same for properties.
  Debug builds always stopped at the assignment.
- **Such an object no longer reaches a script function's typed parameter
  or another object's typed variable in release builds.** `take(child)` with
  `func take(node: Node)` ran the function with it, and `other.node = child`
  stored it; the call is now refused and the variable left as it was, as
  Godot's release builds do.
- **A static variable that reads its own inner class's no longer crashes
  the game as it starts.** With `static var names := Inner.list.size()`,
  where `list` is a typed Array, Dictionary, String or other such value of
  the inner class, which is set up after, GDNC read a value that was not
  there yet. It is now empty, as in GDScript.
- **Connecting signals on several threads at once no longer crashes the
  game.** `some_signal.connect(func(): ...)` with a lambda that does not use
  `self`, or with a static function, run by two threads at the same moment
  could corrupt memory even when each thread had its own objects, as could
  several threads connecting to one waiting coroutine.

## 1.0.0-rc6.6 for Godot 4.8 (2026-12-22)

### Fixed

- **An array indexed by a loop's variable plus itself is checked again.**
  In `for i in range(...)`, `array[i + i]` on a local `Array[int]`,
  `Array[float]`, `Array[bool]` or `Array[Vector2i]` could read or write
  past the array's end, giving wrong values or a crash, where GDScript
  reports the index (since rc6.2).
- **A loop over a variable that was never set no longer crashes the game.**
  With `var items` given `[]`, text or an empty packed array only inside an
  `if` that did not run, `for item in items:` now reports "Unable to
  iterate on object of type 'Nil'" as GDScript does (since rc6.3).
- **A typed variable that holds the wrong object no longer corrupts memory
  in release builds.** After `var sprite: Sprite2D = other` with a node that
  is no `Sprite2D`, which GDNC reports there and Godot's release builds let
  pass, `sprite.offset` used the object as a `Sprite2D`, and could crash the
  game. It now fails as an unknown property does; so does such an object as
  a property's value (`sprite.texture = not_a_texture`), which sets null as
  Godot does. Debug builds always stopped at the assignment.
- **The call stack after an `await` is complete.** `get_stack()` and the
  backtrace under an error now also list the finished function that
  resumed the current one, with its line, as GDScript's do.
- **A Windows game named as a system library Godot uses** (`hid.exe`,
  `version.exe`) keeps the `libgdnc...` name for its library, so that
  Windows cannot load it in the system one's place.
- **Starting a game no longer reads memory past the end of an engine
  object.** The start-up check that finds where Godot keeps reference
  counts looked further than the object reaches. No crash from it is
  known, but a system that guards memory strictly could stop the game.

## 1.0.0-rc6.5 for Godot 4.8 (2026-12-21)

### Changed

- **Release libraries are smaller.** They no longer carry the editor's
  code, which only the editor uses (a test project's release library went
  from 1.43 MB to 1.11 MB).
- **The Mac stays responsive while GDNC compiles.** Compiling now runs at
  macOS's low "utility" priority rather than `nice`, which macOS barely
  heeds: builds take the same time, and other apps got 2.6 times the
  processor time during a test build.
- **A Windows or Linux game's library is named after the game.** An
  export to `Game.exe` ships `Game.dll` beside it, and one to `Game.x86_64`
  ships `Game.x86_64.so`, in place of `libgdnc...` (raised by Barugon on
  GitHub). `gdnc symbolize` reads crash logs under either name.
- **Dictionary reads with int and StringName keys are faster** in
  compiled untyped code: `for key in dict`, `dict[key]`, `has()` and
  `get()` look the key up inline (a benchmark counting keys took a third
  less time).

### Fixed

- **Run Compiled runs your latest edits.** It now saves scripts and scenes
  before it compiles, as the editor's Play does, so a change not yet saved
  is part of the build.
- **Release exports build when a script breaks a warning the project
  treats as an error.** A release game raises no GDScript warnings, so it
  loads such a script; the release build now compiles it too, where it
  stopped the export with no library. A debug build still fails on it,
  as a debug game fails to load it.
- **A failed command-line export now exits with an error** when the editor
  runs with a window too (for example in CI under a virtual display), not
  only with `--headless`.

## 1.0.0-rc6.4 for Godot 4.8 (2026-12-20)

### Changed

Compiled code is now 6.4× faster than interpreted on average, up from 6.2×
([benchmarks](docs/benchmarks.md)). Release-export timings on macOS,
compared with rc6.3:

- **Joining numbers into text is much faster.** `str()` of an integer
  writes its digits directly. A loop that appends integer strings to a
  local `PackedStringArray` and joins it once now writes straight into
  the final string, with no array in between (56 % less time).
- **Sieve-style loops and dictionary updates are faster.** Packed-array
  writes at a fixed step are grouped (sieves of primes 31 % less time),
  an array element read more than once is read once (8 %), and
  `counts[key] += 1` on a local dictionary looks the key up once
  (dictionary benchmarks 12 to 25 % less).
- **Engine properties are read and written directly** on objects that have
  no script (property benchmarks 9 to 16 % less time).
- **Numbered node names are formatted directly.** `"Enemy%d" % i` with a
  single plain `%d` no longer goes through the general formatter, and
  duplicating a node skips its script's property table for names the
  script doesn't have (spawning numbered nodes 26 % less time).
- **`await` on a script's own signal is quicker to set up** (7 % less
  time).

### Fixed

- **The editor finds a new GDNC release even when the last one is still
  waiting.** A release downloaded in the background is put in place by the
  next export or Run Compiled. Until then, opening the editor didn't look
  for anything newer, so a later release (and its addon update) went
  unnoticed until something was exported. It now checks against the
  waiting release and replaces it with a newer one.

## 1.0.0-rc6.3 for Godot 4.8 (2026-12-20)

### Changed

Compiled code is now 6.2× faster than interpreted on average, up from 5.1×
([benchmarks](docs/benchmarks.md)).

- **Loops over packed arrays are much faster in release exports.** A loop
  that reads and writes a function's own packed array position by position
  is checked once before it starts instead of at every step, so the C++
  compiler can process several elements at a time: 90 % less time for an
  integer update and 11 % less for a sieve of primes. Loops that wrap
  around with `i % array.size()`, loops over arrays of `Vector2` and
  `Vector3`, and `for value in packed_array` loops benefit too.
- **Untyped variables are faster where their type can be worked out.** An
  untyped local that starts as an empty packed array or holds text and is
  only appended to and looped over, loop variables that reuse one slot for
  different types, and a variable that holds an int or a float on every
  path through an `if` now use typed code. Benchmarks of these patterns take
  69 to 74 % less time.
- **Loops of independent number crunching run several steps at once.** A
  Mandelbrot set takes 70 % less time. Floating-point sums in such loops
  still add their terms in exactly the order the script does.
- **These loop speed-ups now reach web exports too.** A Mandelbrot set
  takes 60 % less time in Chrome, and packed-array loops up to 87 % less.
- **Calls between your own scripts are faster.** Small integer functions in
  another script can be inlined (33 % less time), overridden methods are
  called directly (25 %), and `call("method")` on a compiled script's own
  method finds it sooner (29 %).
- **Passing a packed array to a function that only reads it no longer copies
  it** (85 % less time), and arrays held across an `await` are moved rather
  than copied (25 %).
- **Members read on both sides of a call to a small helper are looked up
  once** (47 % less time), and engine properties read on `self` are 9 %
  faster.
- **Untyped arrays built with `append()` and number recurrences are
  faster.** An untyped array a function builds and keeps to itself is looped
  over natively (an untyped sieve of primes takes 81 % less time), loops of
  independent integer sequences run side by side (Collatz steps 39 % less),
  a helper that returns one of its number arguments keeps its type at the
  caller, small float functions in other scripts can be inlined, and
  engine calls on `self` reuse their cached method (typed loops 50 % less,
  casts 52 % less).

### Fixed

- **Exports work in projects that treat any GDScript warning as an error.**
  GDNC's command-line script ran under the project's own warning settings,
  so a project that made `inferred_declaration` (or `return_value_discarded`)
  an error stopped it loading, and the export failed with hundreds of
  “implicitly inferred static type” errors and no game library. It now
  ignores every GDScript warning, whatever the project sets. Reported by
  [BLAZEPunky](https://github.com/BLAZEPunky).
- **Crash reports name the exact line again at engine calls.** `gdnc
  symbolize` gave the function's first line instead for a crash at a call
  into the engine, as the tools it reads line numbers with named GDNC's own
  inlined helper; it now asks them for inlined frames and takes the
  script's line.
- **Exports with Compile Scripts off no longer fail for want of GDNC's
  library.** A compiled export adds every platform's library to GDNC's
  `.gdextension`, so an interpreted export for a platform it never built a
  library for (or whose compile failed) stopped in Godot's own export with
  “Failed to copy shared object”. Such an export now takes those lines out
  first; a compiled export that needs one puts them all back. Reported by
  [BLAZEPunky](https://github.com/BLAZEPunky).

## 1.0.0-rc6.2 for Godot 4.8 (2026-12-19)

### Added

- Exported games can read the **Compile Scripts** choice and the GDNC
  add-on version from [`gdnc/compiled` and `gdnc/version`](docs/exporting.md#checking-the-build-at-runtime).

### Fixed

- **The “Compiling scripts…” window stays in front during export.** Clicking
  the Export window or file dialog just as compilation started could hide
  the progress window and its Cancel button. Reported by
  [AntzGames](https://youtube.com/@AntzGames).

## 1.0.0-rc6.1 for Godot 4.8 (2026-12-18)

### Changed

Compiled code is now 5.1× faster than interpreted on average, up from 4.8×
([benchmarks](docs/benchmarks.md)).

- **Loops over a function's own arrays are faster.** A packed array that
  only its function holds is read and written in place for a whole loop of
  plain arithmetic, and an untyped packed array's type is checked once per
  loop. An untyped Array filled only with `append()` of ints is looped over
  as ints. A sieve of primes takes 61 % less time on macOS typed and 72 %
  less untyped, and 40 % and 66 % less in Chrome.
- **Array literals in a function are built directly.** `var a: Array[int] =
  [1, 2, 3]` and the like, where the array stays in its function, fill it
  without building a typed Array first: 43 % less time on macOS.
- **Typed local arrays of `Vector2i` are held as plain values**, as arrays
  of bools, ints and floats already were: 19 % less time on macOS, 56 to
  60 % in Chrome.
- **Members of objects taken from a typed Array are read faster**, when
  the variable holding them is untyped: 40 % less time on macOS.
- **Calls to engine methods are faster**: 8 to 10 % less time on macOS.
- **Comparing an untyped value with text (`state == "run"`) is faster.**
- **Text passed to your own functions is copied less**, when the function
  only calls read-only methods on it, such as `text.length()`.
- **`Rect2.has_point()` is faster in release exports**, which now leave
  the negative-size check to debug builds, as Godot's own release builds do.

## 1.0.0-rc6 for Godot 4.8 (2026-12-17)

### Changed

- **`==` on untyped numbers is faster.** It is now computed in place, as
  `+`, `<` and the other operators already were. The benchmarks that use it
  most take 4 to 6 % less time on macOS.
- **Passing constant text to your own functions is faster.** In calls such as
  `amount_of(stock, "wood")` or `in_state(state, &"run")`, the text is no
  longer copied when the function only reads it. A benchmark made of such
  calls takes 40 % less time on macOS.
- **Debug builds are faster with the debugger attached**, as when run from
  the editor: the benchmarks take about 28 % less time on macOS.
- **Debug builds check the arguments of `absi()`, `floori()` and the like
  faster**, when untyped code calls them with numbers.
- **Loops over typed local arrays are faster.** Where a `range()` loop
  indexes an `Array[bool]`, `Array[int]` or `Array[float]` that stays in its
  function, the bounds are checked once before the loop instead of at every
  element. A segmented sieve takes 27 % less time in Chrome and 9 % less on
  macOS. Found with antzGames' (github) comparison with C++.

### Fixed

- **`self[key]` finds every member in release exports.** Where a name built
  at run time was used in `object[key]`, `key in object`, an animation
  track's path, `rpc_config()` or `get_node_and_resource()`, and nothing else
  in the project named the member, the name was left out of the export and
  the code read `null`. The export now keeps every name of such a project,
  as it already did for `call()` and `get()`.
- **Calls to other GDExtensions no longer log an error.** Each typed call to
  a method or property of an add-on's class that returns a Dictionary
  printed `Parameter "_p" is null`. The value was right. Found and traced by
  Captain7seven (github).
- **Built-in scripts are compiled however the scene is written.** One whose
  `[sub_resource]` header does not read as Godot's editor saves it (the ID
  first, a number as the ID, as in scenes from older versions or tools) was
  left out of the export, and its node did nothing. An export also keeps a
  built-in script's `resource_name` and metadata.
- **`gdnc emit` and `emit-all` leave your files alone.** They deleted every
  `.cpp` and `.h` file in the output folder. Only files GDNC wrote are now
  replaced, and it refuses to write over any other.
- **`gdnc emit-all` works on a project never opened in the editor** that has
  built-in scripts.
- **`gdnc report` exits with code 1 when a script does not compile.**
- **Symbol files of replaced Linux and Android exports are deleted.** They
  stayed in `.godot/gdnc/symbols`, one set for every export.
- **Loading a script again behaves as in Godot in every cache mode.**
  `ResourceLoader.load()` with `CACHE_MODE_IGNORE` reloads the script in
  place, so its static variables start again; it gave a second script that
  kept them. `CACHE_MODE_REPLACE` leaves them alone; it reset them.
- **The first export of a project no longer ends in a crash.** On Windows,
  an export from the command line could finish and then exit with
  0xC0000005, as Godot called GDNC's library after closing it. The exported
  game was complete. Reported and traced by Captain7seven (github).
- **`is_same()` on constant arrays and dictionaries answers as in Godot.**
  Two constants with equal contents were one object in compiled code, and a
  constant inside another, or read from an inner class, was a copy.
- **Debug builds of scripts with very long functions compile quickly.** A
  function of hundreds of lines with dozens of variables could take minutes
  to compile. Found in Pixelorama. Release builds were not affected.
- **The debugger lists only the variables in scope**, in GDScript's order.
  It also listed ones whose block had ended or not started.
- **A vector type's `INF` given to an integer vector compiles.** A script
  with `var cell: Vector2i` and `cell = Vector2.INF` was refused with "GDNC
  bug: this constant...", which stopped the whole export. Found in
  Pixelorama.

## 1.0.0-rc5 for Godot 4.8 (2026-12-16)

### Added

- **Web exports.** Games export compiled for the web through Godot's normal
  Export button, with or without threads. A release export links the
  compiled scripts into Godot's web engine: a real game's
  computer-against-computer matches run 5.3× faster than interpreted. Debug
  exports, and games that use another GDExtension on the web, ship them beside
  the engine instead and need Extensions Support on in the preset; there the
  same matches run 4.4× faster in a release export. Long loops are built so
  that the browser's optimised code takes over while they run, so the first
  run of heavy code is fast too. You install Emscripten
  yourself, in the version Godot's templates are built with
  ([how](docs/exporting.md#web-exports),
  [figures](docs/benchmarks.md#web-exports)).
- **An export to a template of another Godot build is refused.** A compiled
  game is made for the exact Godot the editor is, and could crash on
  another, such as a custom template built from other sources. The export
  now fails and says so. Godot's official templates are not affected; a
  template you build yourself must come from a git checkout of the
  editor's commit ([more](docs/exporting.md#export-templates)).

### Changed

- **Engine methods and properties that return an Array, a Dictionary or a
  NodePath are faster.** The engine now writes such a result straight into
  place, with no empty value made and thrown away first. The benchmark of
  these results takes about 21 % less time on macOS, and about the same
  less on the web.
- **`await` on a signal is faster**, by about 5 % on macOS and on the web:
  each wait sets up its state with less work.
- **Untyped variables holding an object are faster to use.** After
  `var enemy = Enemy.new()`, `var sprite = get_node("Sprite")` or
  `var body = other as Node2D`, the object's properties and its script's
  variables are read and written directly, as with `var enemy := ...`. The
  benchmark of such a loop takes 43 % less time on macOS, and runs about
  1.8× as fast on the web.
- **Methods called by name on untyped objects are faster** where the object
  is reference-counted or `self`: calls to Object's own methods take about
  7 % less time on macOS, the cheapest up to 16 %.

### Fixed

- **A script naming an engine class the game's platform lacks fails to load,
  as in Godot.** Godot's iOS and visionOS export templates have no OpenXR
  classes, visionOS's has no `WebXRInterface`, and none has `LightmapperRD`.
  Interpreted, a script naming one fails to load there with a parse error;
  compiled, it loaded and ran, with null for what was missing.

## 1.0.0-rc4.5.2 for Godot 4.8 (2026-12-15)

### Fixed

- **32-bit x86 Linux release exports use the fast path for
  objects.** There GDNC did not find where the engine keeps an object's ID,
  so methods returning objects, and `self` used as a value, went through
  slower engine calls. Games behaved correctly; debug exports and other
  platforms were not affected.
- **`floori()`, `ceili()` and `roundi()` of very large ints match Godot
  everywhere.** Given a constant at the top of int's range (such as
  `floori(9223372036854775807)`), a game built on an ARM machine had ARM's
  result on x86 too. And 32-bit x86 Linux release exports rounded ints
  past 2^53, which Godot's release build returns unchanged there.
- **The progress window has its full size on Linux.** Exports and Run
  Compiled showed it as a tiny square with one letter in it, whatever the
  screen's resolution. Reported by antzGames (github).

### Changed

- The dialog offering to update the add-on is shorter.

## 1.0.0-rc4.5.1 for Godot 4.8 (2026-12-15)

### Fixed

- **Windows release exports no longer print an engine error at every
  run.** A compiled Windows game exported for release printed "Cannot find
  instance binding callbacks for class 'RefCounted'" (and other classes),
  where the interpreted game printed nothing. Linking the release DLL
  removed the code that registers Godot's classes with godot-cpp, the
  library GDNC is built on. The DLL now keeps it, as debug DLLs and other
  platforms always did, which makes a release DLL somewhat larger.
- **Windows debug exports no longer leave a `.pdb` file in the project.**
  Each one wrote a 6 MB debug-symbols file next to GDNC's library in
  `addons/gdnc/bin/`, and the add-on shipped two for its Windows editor
  libraries. Symbol files are now written only when asked for
  (docs/debugging.md); those earlier exports left can be deleted.

## 1.0.0-rc4.5 for Godot 4.8 (2026-12-14)

### Changed

- **Typed containers of script classes are checked faster.** Assigning,
  returning, passing or testing with `is` an `Array[Enemy]` or a
  `Dictionary[String, Enemy]`, whose elements are a script's class, now
  compares the container's type in one engine call where it took four or
  more: 79 % less time in the typed-check benchmark.
- **Comparing two objects with `==` or `!=` is faster.** The objects are
  compared directly, as the engine's own comparison does, instead of through
  a general engine call; and `self`, read as a value (compared, stored,
  passed), is made once per function run instead of at every read, which
  cost two engine calls each. Together: 43 % less time in the new
  object-comparison benchmark, where `x == self` now runs twice as fast
  as interpreted.
- **More object work is faster.** Values typed as objects compared with
  each other, with `null` or with `self`; `get_class()` and `is_class()`
  on a Node or a value of a script's class; and engine methods returning a
  StringName (`get_name()`), or properties holding one (`name`), now make
  fewer engine calls: 32 % less time in the validity benchmark, 15 % less
  in the object-comparison one, 3 to 6 % less in the UI one.
- **Static functions called through a script held in a variable are
  faster.** `var kind = Enemy` then `kind.make()` calls the function
  directly, as GDScript does, where it went into the engine and back:
  17 % less time in the script-values benchmark.
- **Engine results held on the heap make fewer engine calls.** An Array,
  Dictionary, NodePath or packed array returned by an engine method or
  read from a property (`line.points`, `Time.get_datetime_dict_from_unix_time()`)
  is written into its Variant as the interpreter writes it, where it was
  built, copied and destroyed through three more engine calls.

### Added

- **The addon names only the files it ships.** Its `gdnc.gdextension` now
  lists the editor's libraries only, as Godot's Asset Library requires, and
  the first compiled export adds the lines for the export libraries to its
  `[libraries]` section, changing nothing else in the file. An export that
  cannot write the file fails and lists the lines to add by hand
  ([exporting.md](docs/exporting.md)).
- **A clean export, with nothing from GDNC.** With Compile Scripts off,
  Godot still ships GDNC's `.gdextension` (and a library an earlier export
  left), so the game loads GDNC's library, or reports it missing. Excluding
  `addons/gdnc/*` in the preset's filters gives a clean export; the GDNC
  options now say so while the addon is still exported, and an export that
  compiles with the addon excluded fails with a clear message instead of
  making a game that cannot load its compiled scripts
  ([exporting.md](docs/exporting.md#a-clean-export)).

### Fixed

- **A `for` loop with `continue` before a node property change exports.**
  Where a loop's `continue` came before a line that reads and then sets a
  property of the same object (`node.position += Vector3.UP`), the
  generated C++ did not compile ("cannot jump from this goto statement to
  its label") and the export failed. Reported by frozenwill (github).
- **A Windows game using `Time`, `IP` or `ResourceUID` no longer crashes
  when it quits.** Compiled code left a godot-cpp object bound to each
  engine singleton it read. Godot frees these three after unloading
  GDNC's library, and on Windows that called into the unloaded library.
  Compiled code now reads every singleton as the engine's own object.
  Reported by frozenwill (github,
  [#10](https://github.com/anomaleigh/gdnc/issues/10)).
- **Scripts naming an add-on missing on the export platform fail as in
  GDScript.** A script naming a class or singleton of a GDExtension that
  has no library for the platform exported to (a Steam or voice add-on in a
  web export) fails to load there with GDScript's errors, as it fails
  interpreted, where compiled it ran. A script that depends on one that
  fails (a `preload()`, a `class_name` it names) now fails with it, as in
  GDScript: "Failed to compile depended scripts.", with its static
  variables left at their defaults, where compiled it loaded and ran its
  static initialisers. This also covers scripts naming the editor's classes.

- **A non-static function named like a Script method is refused.** A
  script held in an untyped variable, called by a name its engine class
  also has (`script.get_path()`, for a script with its own non-static
  `get_path()`), ran the engine's method in a compiled build; as
  interpreted, it now stops with "Can't call non-static function". Calls
  made through a Callable or by interpreted code still reach the engine's
  method, which only a GDScript object can intercept
  ([requirements.md §5](requirements.md#5-language-support)).
- **A script answers `is_class()` as a GDScript.** In a compiled build,
  `script.is_class("ScriptExtension")` and `script is ScriptExtension` were
  true for a project script, where an interpreted GDScript answers false.

## 1.0.0-rc4.4 for Godot 4.8 (2026-12-13)

### Changed

- **Reading a typed Array's elements is faster.** Reading an element
  into an int, a float, a bool, a vector, a Color or another value type
  (`var n: int = counts[i]`, `var p: Vector2 = points[i]`) now converts
  it where it is, with no temporary copy: twice as fast as in rc4.3 in
  the typed-array benchmark, and particle-style loops take about 13 %
  less time.
- **`for i in range(from, to, step)` is faster when the step is a
  variable.** Each pass now checks the end with one comparison, as with
  a constant step. With the faster Array reads, a segmented sieve of
  Eratosthenes takes 16 % less time than in rc4.3.
- **Int and float utility functions are faster on untyped values.**
  `absi()`, `mini()`, `maxf()`, `clampf()`, `lerpf()`, `floori()`,
  `sqrt()`, `wrapi()` and the others already computed in compiled code
  for typed values now are for untyped ones too, where they called into
  the engine: about twice as fast.
- **Reading a Dictionary value into a typed variable is faster.**
  `var gems: int = inventory["gem"]` now converts the value where it is
  found, one copy fewer.
- **`Rect2.has_point()`, `Rect2.grow()`, `Basis.scaled()` and
  `Vector2.orthogonal()` are faster**, computed in compiled code where
  they called into the engine: hit tests against grown rectangles take
  under half the time they did in rc4.3.

## 1.0.0-rc4.3 for Godot 4.8 (2026-12-13)

### Fixed

- **A compiler no longer runs on after its editor is killed.** If the
  editor was killed or crashed during an export or Run Compiled, the
  compiler it had started could keep running, holding the addon's files
  so that they could not be deleted or replaced. It now ends, with the compiles it
  started, as soon as the editor is gone. Reported by
  [AntzGames](https://youtube.com/@AntzGames).

## 1.0.0-rc4.2 for Godot 4.8 (2026-12-13)

### Changed

- **A clearer message when the addon can be updated.** The editor now
  says "A new version of GDNC is ready" and asks to update the addon,
  with **Update and Restart** or **Later**, rather than naming releases
  and toolchains; the Output panel's note and its manual steps read the
  same way.
- **StringNames are faster in `in` and `String(name)`.** Compiled code now
  reads a StringName's text directly, where the engine makes a String of
  it each time: `name in other_name`, `name in text` and
  `name in packed_strings` take a half to four fifths of the interpreted
  time, and `String(name)` about a third.
- **Writing a String into a PackedStringArray (`names[i] = s`) is
  faster**, now done in place, about 0.7-0.8x the interpreted time.
- **Untyped `for` loops are faster over Strings and PackedStringArrays**:
  each element is made straight in the loop's variable, one copy fewer
  per element.
- **`for c in text` loops are faster.** Where the loop doesn't keep its
  characters (`if c == " "`), each one is written over the last, with no
  new String: a fifth of the interpreted time typed, under half untyped.
  Kept characters are made with one copy fewer.
- **Untyped division of a Transform2D, Basis or Transform3D
  (`t / 2.0`) is faster**, computed in compiled code where it went
  through the engine, and a transform, Basis, AABB or Projection stored
  into a variable that held another type takes one engine call fewer.

### Fixed

- **Threads stopping in the debugger at once each show their own
  reason.** Compiled code kept one stop reason for every thread, as an
  error or "Breakpoint", where Godot keeps one per thread: two threads
  stopping together could show each other's, or crash the game writing
  it at once. Each thread now has its own.
- **`Callable.create(object, name)` with a name built at run time keeps
  names.** A release build strips the names nothing looks up, and must
  keep them all where a script builds a method name at run time, as
  `Callable(object, name)` already did. `Callable.create()` was missed,
  so the method it named was stripped and the call failed.
- **More lines with two equal constants compile.** Where a line held two
  constants equal here, one of them computed on the device (a math
  function, `**`), such as `d[1.0] = cos(0)` or
  `TURNED.slerp(Quaternion(), t)`, the build stopped and asked for one
  of them in a variable. GDNC now knows which is which for an assignment
  to a key and for a call on a value, as Godot reads them in a set order.
- **A constant member that makes a NaN has the device's NaN.** A constant
  like `Rect2(INF, 0, -INF, 0).end` or `Color(INF, INF, 0).h` makes a NaN
  whose sign comes from the CPU; compiled code kept the sign of the
  machine that built it, so a game built on an ARM Mac printed another
  `var_to_bytes()` on x86 than the interpreter. It is now computed on the
  device, as other such constants are.
- **A Run Compiled game that crashes no longer leaves a file behind.**
  Each run with built-in scripts copies them to the temporary folder and
  deletes the copy at exit; a crash, or a stop from the editor, left it
  there. The next Run Compiled now deletes the copies of runs that have
  ended.
- **Backtraces name the right line.** The backtrace printed under an
  error named, for the function that failed, the last line that called
  out of it rather than the failing line; and an engine error raised by
  an operator or a built-in call named a line before it too. Now each
  frame names its line, as interpreted.
- **Preloaded resources load when their script loads**, as in an
  interpreted game, not when the code first uses them: what loading them
  does (their scripts' `_init()`, the time a big scene takes) now happens
  at the same point. The scripts a script uses also load in the same
  order as interpreted, each with its load errors and its static
  initialisation, where these ran in path order and a used script's load
  errors could be missing.
- **Two command-line builds of one project can no longer both run after
  a killed one.** `gdnc build` takes over the lock a killed build left;
  two builds waiting for it could both take it, and then write the same
  generated code and objects. Now only one can. Exports from the editor
  already ran one at a time.
- **A toolchain download no longer hangs if its file cannot be read
  back.** Checking a downloaded pack's SHA-256 went on for good when a
  read failed (a disk unplugged), and Cancel could not stop it; the
  export now fails, saying the download is damaged.

## 1.0.0-rc4.1 for Godot 4.8 (2026-12-12)

### Changed

- **Untyped `for` loops over packed arrays, Strings, numbers and vectors
  no longer go through the engine for each element.** A loop such as
  `for sample in samples` where nothing says `samples` is a
  PackedFloat32Array now reads each element natively, as typed code does,
  and `for i in n` over an untyped count counts natively: an untyped loop
  over a packed array of ints runs about 30 % faster, now faster than
  interpreted; game_untyped_packed_loops (new) −24 %, untyped_len −25 %.
  Loops over Strings and PackedStringArrays gain less: each element is
  still a String copied as the interpreter copies it.
- **`char()`, `convert()`, `range()` and `ord()` are faster.** Compiled
  code now calls each GDScript utility function directly instead of
  finding it by name; their int arguments are read natively, and
  `char()`, `convert()` and `range()` write their result in place instead
  of through a temporary.
- **Untyped `in` is faster**: it calls the engine's check directly,
  skipping tests meant for other operators (`value in list` and
  `key in dict` on untyped vectors, transforms, packed arrays and other
  values, and `in` between Strings and StringNames).
- **String formatting with `%` is faster.** The formatted String is built
  straight into its destination, and on untyped values `%` goes to the
  engine's formatter without the tests for other operators.
- **`==` and `!=` between untyped packed arrays are faster**: they compare
  the elements natively, as the engine compares them.
- **`Color.to_html()` is faster**: it calls the engine's method directly
  when the Color is typed, as other value types' methods do, instead of
  a call by name.
- **Typed operators that make a packed array are faster**: a typed
  transform times a PackedVector2Array or PackedVector3Array (either
  order) and packed arrays joined with `+` call the engine's operator
  directly, instead of the untyped path, which put each typed operand in
  a Variant first.
- **A String result is moved into an untyped variable or temporary
  natively**, faster than before: it was copied into a Variant through the
  engine and the original then destroyed by another engine call
  (`String(StringName)` and others).
- **`text[i] = character` on a String is faster**: it writes the
  character natively when the String is not shared with a copy, as the
  engine writes it.
- **A typed `PackedStringArray` variable takes a temporary by moving it**,
  as the other packed array types already did, instead of copying it:
  `PackedStringArray()`, `PackedStringArray(other)` and typed `clear()`,
  `reverse()`, `slice()` and `sort()` are faster.

### Fixed

- **An export no longer hangs on a project whose autoloads start work
  when ready.** The compiler created the project's autoloads, as Godot
  does for any script it runs, and readied them once its work was done:
  their `_ready()` ran inside the compiler, and one that started a thread
  could keep it from exiting, leaving the export
  waiting with no way to cancel. The compiler still creates the autoloads
  (it reads a scene autoload's type from its instance) but no longer
  readies them: only their `_init()` and member initialisers run there,
  not `_ready()`, `_process()` or anything later. Reported by
  [AntzGames](https://youtube.com/@AntzGames).
- **Cancel always ends a compile.** It asked the compiler to stop between
  compiler runs, which a compiler stuck anywhere else never saw, so the
  export window could not be closed. A compiler still running ten seconds
  after Cancel is now ended, and the export fails as cancelled. Reported
  by [AntzGames](https://youtube.com/@AntzGames).
- **An untyped local passed to a utility function of another type no
  longer breaks the build.** Where the compiler typed the local itself
  (`var v = Vector2(4, 9)` changed in a loop, then `sqrt(v)`), the
  generated C++ did not compile; it now fails as GDScript does: an error
  in debug builds, the engine's conversion in release.
- **A String format (`"%d" % n`) with an untyped local stops at a format
  error again in debug builds**, as GDScript does; where the compiler had
  typed the local, the error was an engine error and the function went
  on. A value written by index from such a local (`packed[i] = n`) fails
  with GDScript's "Invalid assignment of index" message again.
- **The debugger shows a compiled caller's current locals when a stop is
  reached through `"name" in object` or a String format (`"%s" % object`)**,
  which run the object's script (`_get()`, `_to_string()`): it could show
  their values from an earlier line.
- **The debugger shows a typed local as null until its declaration runs**,
  as GDScript does, where compiled code showed `0`, `false` or an empty
  Array for a local declared later in the block.
- **An addon update that fails part way puts the addon back fully**: a
  file being written when the copy failed, and folders the update made,
  are removed; if a file cannot be put back, the warning names it instead
  of saying nothing was changed, and the editor's next start puts back an
  old copy left set aside rather than deleting it.
- **Release builds: a typed variable given a value its type refuses keeps
  its old value**, as in Godot's release interpreter, where compiled code
  stored null or zero (`var s: String = "a"; s = untyped_int`). A typed
  `-> String` or `-> Vector2` return of the wrong type gives `""` or
  `Vector2(0, 0)` there, not null. Debug builds stop at the error, as
  before.

## 1.0.0-rc4 for Godot 4.8 (2026-12-11)

This release is for Godot 4.8 stable. The editor downloads the toolchain
built for its own Godot release, so an editor still on 4.8 rc3 keeps
using rc3's: update Godot to get this one.

### Added

- **The editor offers to update an outdated addon.** When the project's
  addon is from another GDNC release than the toolchain, the editor asks
  once per start; **Update and Restart** downloads the new
  `gdnc-addon-<version>.zip`, checks it against its `.sha256` and that
  it is from the toolchain's release, replaces the addon's files and
  restarts the editor. If anything fails, nothing is changed and the
  Output panel says how to update by hand. (Updating from rc3 to this
  release is still by hand: rc3's addon has no dialog.)
- **GDNC's source is skipped by Godot.** A `.gdignore` at the root of the
  repository keeps the editor from parsing GDNC's own tests when the
  source (GitHub's green Code → Download ZIP) is unzipped into a project
  by mistake, which gave parse errors. The README's install step now says
  to use the release's addon zip.

### Changed

- **Untyped locals holding only ints, floats or bools are compiled as
  typed** (`var count = 0`, `var x = a * 0.5`, loop counters and loop
  counts), as if declared with `:=`, wherever GDScript's own rules give
  the same result. An untyped audio-style filter runs about 9× faster
  (game_untyped_filter), loops over untyped counts indexing a packed
  array about 17× faster (game_untyped_counts), `match` on an untyped
  value 15 % faster (game_match). Errors keep the interpreter's messages,
  and the debugger shows such a local as unset before its first write.
- **Untyped locals holding one vector, Rect2, Color, Plane or Quaternion
  are compiled as typed too**, and so are the results of `max()`, `min()`
  and `clamp()` of one number type and of `lerp()` (`var health =
  clamp(h, 0.0, 100.0)`, `var velocity = Vector2.ZERO`). Their methods,
  members and arithmetic run natively: untyped movement code is about
  2.6× faster (game_untyped_vectors −62 %), clamped game state about 14×
  (game_untyped_clamps −93 %), `max()`, `min()` and `clamp()` of untyped
  values about 2.8× (game_variant_utilities −64 %).
- **Typed local arrays of bools, ints or floats are native buffers** when
  they never leave their function (`var sieve: Array[bool] = []`): about
  2.8× faster to fill and index (game_sieve_array −64 %,
  game_typed_arrays −68 %, indexing −57 %).
- **Hundreds of operations on builtin values are faster**, found by
  `tools/matrix_check.py`, which times each operator, constructor, method
  and index of every builtin type, typed and untyped.
  Among the fixes: vectors, colours and matrices indexed natively
  (`v[i]`, `basis[i] = c`); integer vector `/` and `%`; untyped float
  vector, Color and Quaternion division; `in` on packed arrays and
  Strings; typed bool comparisons; untyped indexed writes; String method
  results; transform columns read and written as fields (game_vectors
  −31 %); Transform2D, Basis, AABB, Transform3D and
  Projection inside Variants read in place; value-type literals and
  results stored into Variants in place; packed array results and
  constructed packed arrays released without engine calls;
  `type_exists()`; `Plane.intersect_3()` and the other value-type
  methods returning a Variant.
- **`ord()`, `Color8()` and four more utility functions** no longer go
  through the engine.
- **Untyped int `&`, `|` and `^`** are computed inline, as the engine's
  operator evaluators do (game_callables −12 %).
- **A known difference is documented** (requirements.md): in release
  builds, where a step whose value GDScript types fails (an index out of
  range, a method given an argument of the wrong type) and the code
  carries on, the interpreter leaves null and compiled code the type's
  zero (`0`, `0.0`, `false`). Debug builds stop at the error in both.

### Fixed

- **A failed compile no longer breaks the next export**: zig left an
  empty object for macOS targets, which the next build linked and failed
  with "unknown cpu architecture".
- **The first editor start no longer prints an error** (`Couldn't open
  directory at path ".../gdnc/update"`): the update check listed folders
  before any download had made them. Reported by Barugon.

## 1.0.0-rc3.2 for Godot 4.8 rc3 (2026-12-10)

### Changed

- **The compiling window looks like Godot's export progress window**: the
  editor theme's popup panel, title, progress bar and a centred Cancel
  button. It used the editor's background colour and blended into it.
- **Engine properties of a scripted node are faster** to read and write
  through a variable of its engine class (`body.position`, where `body`
  has a compiled script without `_get`/`_set`): about 19 % on such
  access (game_scripted_props).
- **Steadier speed from release to release**: the runtime's functions
  start on 64-byte boundaries, so a change to one no longer makes
  unrelated code a few per cent slower or faster by moving it. The
  library is about 32 KB larger.
- **Engine methods returning nodes are faster** (`get_child()`,
  `get_parent()`, `get_node()`): the result is stored without an engine
  call, about 7 % on such calls (engine_object_calls).
- **Untyped packed arrays are faster to index**: `values[i]` on a
  `PackedByteArray`, `PackedInt32Array`, `PackedInt64Array`,
  `PackedFloat32Array` or `PackedFloat64Array` held in an untyped variable
  no longer goes through the engine for each element: an untyped sieve of
  Eratosthenes runs about 25 % faster (game_sieve_untyped).
- **`len()` is faster**: it read a container's size by calling `size()`
  by name through the engine. Sizes are now read natively: about ten
  times as fast as before (untyped_len).
- **Vectors, colours and transforms in untyped variables are faster**:
  storing a Vector2, Color, Rect2 or another value held in place into an
  untyped variable took three engine calls, and a Transform2D, Basis, AABB,
  Transform3D or Projection was freed and allocated again each time; both
  are now written directly, as the interpreter does (game_untyped_values
  about 9 % faster). Constructing a value with typed arguments
  (`Plane(a, b)`, `Basis(q)`, `float(text)`, `Array(packed)`) calls the
  engine's constructor directly instead of looking it up by argument
  types each time, and `T(x)` of an untyped `x` already of type T copies
  it. `tools/matrix_check.py`, a new check generated from the engine's
  API, found these patterns.
- **Static methods of builtin types are faster**: `Color.hex()`,
  `Vector2.from_angle()`, `String.num()`,
  `Projection.create_perspective()` and the others are called through the
  engine's method pointer when their arguments have the parameter types,
  as the interpreter's validated call is, instead of by name (up to 3.4×
  as fast as before). Untyped arguments are checked at the call.
- **The release build pins its zig installer** (mlugg/setup-zig) to a
  commit rather than a tag that can be moved: the zig it installs is the
  one every host pack ships.

### Fixed

- **Compiled code is much faster under the editor's debugger** (Run
  Compiled, or any debug build with a debugger attached). Each line
  copied every local for the debugger and asked the engine about
  breakpoints. Compiled code now asks only when a stop,
  a new frame, a breakpoint change or a poll every 64 lines may have
  changed the answer, and records the locals only where a stop may read
  them; every benchmark is now faster than interpreted with a debugger
  attached (the sieve about 1.5×), and `tools/bench.py --debugger`
  checks it. Breakpoints, stepping, the locals view and the profiler
  behave as before. Debug builds also skip the argument checks of
  `max()`, `clamp()`, `lerp()` and the other utility functions taking any
  value where typed numbers always pass them. Reported by
  [AntzGames](https://youtube.com/@AntzGames).
- **Cancel while waiting for another editor's GDNC export** no longer
  goes on without the toolchain lock. It could apply a downloaded GDNC
  update to the toolchain folder that other editor was building from,
  mixing two releases' headers and runtime in its library.

## 1.0.0-rc3.1 for Godot 4.8 rc3 (2026-12-09)

### Fixed

- **A coroutine resumed by its signal emits `completed` before its local
  variables are released**, as interpreted: a caller awaiting it ran
  after objects the function held had already been freed.
- **A signal emitted on another thread can resume a coroutine safely.**
  An `await` now finishes its bookkeeping before it connects, so a
  signal emitted at once on another thread no longer races with it.
- **A script's `reload()` cancels its coroutines waiting at an `await`**,
  its inner classes' too, newest first, with GDScript's warning
  "Canceling suspended execution of ... due to a script reload." in debug
  builds. They used to resume.
- **Constants built with `type_exists()` or with `convert()` of an
  out-of-range number** are computed on the device the game runs on, as
  interpreted; they were computed when compiling, which can differ on
  another CPU or with another engine build.
- **Calling a coroutine state's `_signal_callback` by hand** checks its
  arguments, resumes only the `await` the state stands for, returns the
  function's result, and reports a state whose function has gone on, as
  interpreted. A function resumed that way can await the same signal
  again (it failed to connect). An `await`'s connection reports
  `get_method()` and `get_argument_count()` as interpreted, to compiled
  code. The one remaining difference is listed in
  [debugging.md](docs/debugging.md#engine-messages).
- **A release build's function ended by a runtime error returns null**,
  as Godot's release interpreter does; debug builds keep returning the
  type's empty value, as Godot's debug builds do. A release build also no
  longer calls the typed variable left behind such an error a GDNC bug.
- **Freeing an object while one of its coroutines resumes on another
  thread, or while the state of one it awaited is released there**, no
  longer races (the second could crash).
- **Two threads each first loading one of two scripts that refer to each
  other** no longer wait on each other forever: static initialisation runs
  on one thread at a time, as interpreted.
- **An engine class used as a value (`Node`) for the first time on two
  threads at once** is one value, as interpreted, and no longer corrupts
  GDScript's parser.
- **The profiler counts functions running on several threads** without
  losing calls.
- **A cached toolchain is never left half-deleted** when a newer release
  or a re-download replaces it: it is moved aside whole, and what cannot
  be removed yet goes on a later export. If it cannot be moved (on
  Windows, a file in it held open), it is kept whole, with a warning, and
  the next export tries again. Before, the export failed with part of it
  deleted.
- **A full disk while downloading or unpacking the toolchain** fails the
  export saying the disk may be full, and leaves nothing half-written;
  it was reported as a damaged download, or could leave truncated files.
- **Run Compiled while the game still runs** stops that game before
  building, as the editor's Play does, so on Windows the build can replace
  the library the game held.
- **An export waiting for the editor's own background download** says so,
  not that another editor is busy.

## 1.0.0-rc3 for Godot 4.8 rc3 (2026-12-09)

For Godot 4.8 rc3: update the editor and export templates with it, as
each GDNC release supports one Godot release.

### Faster

- Functions that use `await` run 2× faster: a call runs on the stack
  until it first suspends, and `await` of a value that is not a signal
  or object costs no call. Constants of vector, colour and other value
  types are used as plain values (grid maths 1.9× faster), and Color's
  `lerp()`, `blend()`, `darkened()`, `lightened()`, `inverted()`,
  `get_luminance()` and `is_equal_approx()` compute in place (colour
  maths 2.4× faster). See the [benchmarks](docs/benchmarks.md).

### New

- **Installing without an internet connection** is documented: download
  the addon, the host pack and the runtime packs elsewhere, unzip them,
  and point the editor at the folder
  ([exporting.md](docs/exporting.md#without-an-internet-connection)).
  With no connection, the editor warns and carries on, cached packs keep
  working, and an export that needs a pack fails naming it. Raised by
  Cheese_Grinder on the Godot Forums.

### Fixed

- **An `await` on a signal that cannot be connected behaves as
  interpreted in release builds.** The interpreter reports nothing there
  and the function never resumes: a call returns the function's state
  object, and an awaiting caller waits forever. Compiled code reported an
  error and returned the empty value. In debug builds the error names
  `GDScriptFunctionState::_signal_callback`, as interpreted, and so do the
  signal's connections while a compiled function waits.
- **A project compiles to the same C++ every time.** Which lines record
  their number for a call's backtrace could depend on leftover memory,
  so an unchanged script could compile to different code.

## 1.0.0-rc2.5 for Godot 4.8 rc2 (2026-12-08)

### Fixed

- **A script calling its own `_ready()` runs its `@onready` initialisers
  first, as interpreted.** GDScript runs them whenever `_ready` is
  called on the object, so `_ready()`, `self._ready()` and
  `await _ready()` inside a script set its `@onready` variables again
  before the function runs. Compiled code called the function directly
  and skipped them. Reported by danielsnd on Reddit.
- **A compiled release game could crash as it started**, rarely and at
  random: a check of the engine's memory layout read a few bytes before
  a String, which could be past the start of the memory the game had.
  It now reads only the String's own header.
- **No "returns void" error from an engine virtual method's result.**
  In debug builds, `var result = node._ready()` (or another virtual
  method, such as `_process`) on an untyped value stopped with "Trying
  to get a return value of a method that returns void". The interpreter
  raises it only for the engine's bound methods, and gives `null` here.
- **Saved scenes and resources store every script variable, as
  interpreted.** An exported game's GDScript knows no default values for
  script variables (the editor alone does), so `PackedScene.pack()` and
  `ResourceSaver.save()` store each one, even one still at its default,
  and `Script.get_property_default_value()` returns `null`. Compiled
  games reported the defaults and left such variables out, so a save
  loaded by a later version of the game took the new version's default
  instead of the saved value.

### Faster

- `new()` on a preloaded class, and assigning a value to a typed Array of
  a script class, no longer take a lock in the engine on every call:
  objects made and dropped run 11 % faster, typed Arrays taken from an
  untyped value 16 % faster. See the [benchmarks](docs/benchmarks.md).

## 1.0.0-rc2.4 for Godot 4.8 rc2 (2026-12-08)

### Fixed

- **A script naming the editor's classes fails to load, as it does
  interpreted.** Export templates have no editor classes
  (`EditorInterface`, `EditorPlugin`...), so in an exported game such a
  script fails to load with GDScript's errors, and `load()` returns a
  script that cannot be instantiated. Compiled games loaded it. They now
  fail it the same way, with the same errors, wherever the engine lacks
  the classes, and still load it in a game run from the editor.
- **Built-in scripts in compressed binary scenes are compiled.** The
  editor saves `.scn` and `.res` files compressed by default, and GDNC
  missed the built-in scripts inside them, so a compiled game had no code
  for them. GDNC now asks Godot which classes such a file holds.
- **Exports build the library file Godot ships**, picked from the
  project's GDNC `.gdextension` by Godot's own rule. GDNC looked for its
  own key names only, so a `.gdextension` edited to keys Godot accepts
  (`macos.template_release`, say) failed the export, or GDNC could build
  one file while Godot shipped another.
- **Toolchain downloads go through the editor's proxy** (Editor Settings
  > Network > HTTP Proxy) when one is set, as Godot's Asset Library's do.
  Before, GDNC ignored it, so behind a proxy the downloads failed.
- **Debug builds report using the result of a void method on any
  object**, as GDScript does, also on classes the build machine did not
  have (a GDExtension with no library for it). GDNC decided at build
  time which method names could be void, so a class unknown then skipped
  the "Trying to get a return value of a method that returns \"void\""
  error; it now asks the engine the game runs on.
- **Run Compiled runs the game as the editor's Play button does**: its
  output goes to the Output panel, the Stop button stops it, and Godot's
  debugger stops at breakpoints, as the documentation said. Before, GDNC
  started the game itself, so the debugger never connected and the
  output went to the terminal the editor was started from. In a project
  without a valid main scene it says so and runs nothing.
- **Closing the editor while GDNC unpacks its toolchain in the
  background** now stops the unpack at once, as it already stopped a
  download, and leaves nothing behind. Before, the editor stayed open,
  looking stuck, until the unpack had finished.
- **Scripts inside another Godot project are no longer compiled**, such
  as an add-on's demo project in its own folder. Godot skips such a
  folder, so its scripts are never in the game, but GDNC compiled them,
  and one with an error failed the export. GDNC now skips the folders
  the editor skips, asking Godot itself, including folders whose name
  starts with a dot.
- **Files an export leaves out are hidden from the compile before it
  looks for built-in scripts**, so a left-out scene is never loaded, and
  what it refers to never reaches the cache, where a shipped script could
  have found a left-out one.
- **Scripts an export preset leaves out stay out of the compiled game**,
  as they do from an interpreted one. Before, every script of the
  project was compiled into the game, whatever the preset's filters said:
  a script left out could still be loaded and its `class_name` used, and
  one with an error failed the export. Now a left-out script is not
  compiled and cannot be loaded, with the interpreter's errors, and a
  shipped script that needs one fails the export with the interpreter's
  error for it.
- **Constants computed from math functions hold the player's device's
  value**, as interpreted scripts do. Godot computes constant expressions
  such as `sin(0.5)`, `pow(x, 2.5)` or `7 ** 19` when it compiles a
  script, and their last bit comes from the machine's math library, so
  compiled code held the value of the machine that built the game: a game
  built on a Mac and played on Windows or Linux could differ in the last
  digit, and a calculation or comparison built on it could differ more.
  The same goes for a NaN made from constants (its sign), a float
  constant converted to an int out of range (`const LIMIT: int = 1e19`),
  a shift by 64 or more, and Color's `ok_hsl_h`, `ok_hsl_s` and
  `ok_hsl_l`.
- **A negative NaN constant** (`-NAN`) lost its sign in compiled code.
- **Release builds compute constants that debug builds refuse**, as
  interpreted scripts do. Debug builds of Godot check some operations that
  release builds do not: a rotation about an axis that is not normalized
  (`Basis(Vector3(1, 1, 0), 0.5)`), a quaternion that is not normalized.
  A debug build prints an error and gives "no rotation"; a release build
  computes the rotation. GDNC compiles in the editor, a debug build, so
  compiled release games held "no rotation" and printed the error when the
  script loaded. Compiled games now match interpreted ones in both kinds of
  build. In the rare case GDNC cannot do that (such a step whose inputs
  depend on the machine, or two such constants Godot stores together), the
  export stops at the line, saying what to change.
- **A typed member set on another object converts the value**, as
  interpreted scripts do: `piece.cells = some_array` into a
  `PackedInt32Array` member, or a StringName into a `String` member, kept
  the value's own type in compiled code.
- **A chained read such as `unit.def.range` reads `def` before releasing
  an earlier value of the same line**, as interpreted scripts do. When
  that earlier value's release ran script code (an object's
  `NOTIFICATION_PREDELETE`) that changed `def`, compiled code read the
  changed member, which could be a freed object.
- **Two exports of one project at once take turns** (command-line exports
  run in parallel, or one from the editor during another): they shared
  the generated code and object files, so one could build the other's
  code, and keep a wrong object for later exports.
- **Exports ignore a developer's own zig and C compiler settings** in
  the environment (`ZIG_LIB_DIR`, `ZIG_LIBC`, `CPATH`, `LIBRARY_PATH`,
  `CCC_OVERRIDE_OPTIONS` and the like), which could break the build or
  change what it built.
- **Two Godot editors open at once share the GDNC toolchain safely.**
  Every editor keeps the toolchain, and a newer release it downloads, in
  the same folder; two editors downloading at once, or one switching to a
  newer release while the other exported, could break an export or mix
  two releases. Editors now take turns with the toolchain, and download a
  newer release into a folder of their own. An export of several
  architectures uses one release for all of them, an editor keeps the
  release its project's addon is from until the addon is updated, and the
  background download no longer replaces an export's progress text.
- **Command-line exports download only what their targets need.** A CI
  export also downloaded the runtime for the machine it ran on, in the
  background, and the export waited for it.
- **Windows editors export large projects.** A project of a few hundred
  scripts made a link command longer than Windows allows (32767
  characters), so the export failed. The link now names its object files
  from the project's folder, which keeps the command short, and reads
  them from a file when it would still be too long, wherever the project
  is (a folder path with an apostrophe included).

### Changed

- **Integer division by constants such as `2 ** 10` is twice as fast**
  again. These constants are computed on the player's device; compiled
  code now checks once per call that the device's value is the one the
  compiler saw, and then divides by it as a written-out number
  (`game_folded_divisors`: 4.0 ms to 2.0 ms).

- **Universal macOS libraries are written by Godot's own code** (the
  `LipO` its macOS export uses), which aligns each slice as its library
  asks and as Apple's `lipo` does, instead of GDNC's own writer.

- **The busy bar in GDNC's progress window** is half as wide, and moves
  back and forth, reaching both ends of the bar.
- **GDNC's progress window has a Cancel button** (Escape works too), as
  Godot's own export progress window does, and no close or minimise
  buttons, which did nothing. Cancel stops a download at once and a
  compile once the files already compiling finish; the export then fails
  as cancelled, or Run Compiled runs nothing.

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
