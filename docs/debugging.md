# Debugging compiled builds with a native debugger

Development is interpreted, but players run the compiled build, so GDNC lets
you debug that build itself (requirements.md §8.7, level 1). A native debugger
(lldb, gdb, or VS Code and Visual Studio on top of them) breaks on GDScript lines,
steps through them and shows call stacks with your scripts' function names.

Godot's own debugger and profiler also work on compiled debug builds; see
the next section.

## Godot's debugger and profiler (debug builds)

A compiled debug build (an export with "Export With Debug", or Run
Compiled) works with Godot's script debugger the way GDScript does
(requirements.md §8.7, level 2):

- breakpoints set in the editor stop on the `.gd` line;
- the Stack Trace panel shows the stack in GDScript terms (script, line,
  function);
- the inspector shows the frame's locals and parameters, the instance's
  member variables with `self`, and the autoload singletons;
- Step Into, Step Over, Step Out and Continue behave as with GDScript;
- the Profiler's script functions list compiled functions with call counts
  and self and total times;
- the `breakpoint` statement stops as it does in GDScript;
- `get_stack()`, `print_stack()` and `print_debug()` report the call stack;
- runtime errors carry the GDScript call stack in the debugger's error list.

How it works: generated code keeps a small frame per running function and
records the current line (`bridge/src/gdnc_debugger.h`). With no debugger
attached, a line costs a test of one flag, plus a store on lines that call
out of the function or run engine code (so an error or a backtrace from
there names the line); a runtime error stores its own. Release builds
compile none of it, unless the project keeps call stacks in release
(below).

With a debugger attached, compiled code asks the engine about breakpoints
and stepping only when something may have changed the answer: after a
stop, on a new frame, at a poll every 64 lines (which also reads the
editor's messages, a pause or a breakpoint set while the game runs), and,
in a game with a third script language such as C#, after every call out of
the function. A function's locals are copied for the debugger only where a
stop may read them: at a stop, before a runtime error, and on lines that
may run other code (a call, or freeing an object whose script runs).
`tools/bench.py --debugger` checks that every benchmark stays faster than
interpreted this way.

Known limit: GDScript the game runs interpreted (a script made at run
time with `GDScript.new()`, or one in a folder Godot ignores) stops in the
debugger as usual, but a breakpoint set or a step started while stopped
there reaches the compiled function it returns to only at that
function's next poll: up to 64 lines later, or on the next frame.

## Call stacks in release builds

Godot's release interpreter keeps the call stack only when the project
turns on **Always Track Call Stacks**
(`debug/settings/gdscript/always_track_call_stacks`, off by default), for
example so that an error reporter can send `Engine.capture_script_backtraces()`
home. Compiled release builds do the same:

- with the setting off, the export compiles no stack tracking at all, and
  `get_stack()`, `print_stack()` and `print_debug()` report no frames, as
  interpreted;
- with it on (for every build, or through a feature tag such as
  `always_track_call_stacks.release`), the export compiles a light frame per
  function, and those functions, `Engine.capture_script_backtraces()` and the
  backtrace under errors report the stack with its lines.
  The game reads the setting at start-up, with feature tags applied, as the
  interpreter does.

Keeping the stack costs a little on every call, most in code that mostly
calls small functions. Frames name their functions, so a project with the setting on
keeps its function names in the library even where release builds strip
them ([exporting.md](exporting.md#names-in-release-builds)). Backtraces in
release builds list no local variables.

Differences from GDScript:

- The locals view lists every local of the function, including ones whose
  block has not started or has ended. Compiled locals are function-wide;
  one is null until its declaration first runs, as GDScript shows a
  block's locals before theirs.
- Evaluating expressions in the debugger is not supported.
- The remote scene tree's inspector names a compiled script's class
  `GDNCScript`.

`tools/debugger_check.py` runs the same debugger session on the
interpreted and the compiled project and checks that they agree.

## Build with a line map and debug info

Every export already does this: `gdnc build --symbols` writes the
line-mapped debug info of each build to `.godot/gdnc/symbols/<fingerprint>/`
(see [Release builds](#release-builds-crash-reports-and-symbol-files)
below), and the debugger examples below work with that folder (or its
target's subfolder, such as `macos-arm64/`, for a preset that builds
several). To build by hand from this repository
instead:

1. **Emit with `--line-map`.** Each generated function's code is then
   attributed to its `.gd` line with `#line` directives:

   ```sh
   gdnc --headless --path <project> --script compiler/tools/gdnc_cli.gd -- emit-all --line-map <out_dir>
   ```

   The directives name your scripts by their absolute path on the build
   machine. That path ends up only in the debug info, which stays in a
   separate file (step 2), so builds you ship carry no paths.

2. **Build the library with debug info.** Call `tools/zig_build.py`'s
   `build(target, config, compiled, out, debug_info=True)`, where `compiled`
   is step 1's `<out_dir>` and `out` is the library. The generated
   code and the bridge are compiled with debug info (godot-cpp is not). The
   debug info then goes into a separate file and the library is stripped:

   | Platform | Debug file |
   | --- | --- |
   | macOS | `<library>.dSYM`, next to the library (`dsymutil`) |
   | Linux | `.build-id/<xx>/<rest>.debug` in the library's directory, found by the library's build ID |
   | Windows | `<library>.pdb`, with `gdnc build --symbols` (below) |

   Godot exports only resources and skips dot-directories, so these files
   never ship. Keep them with your release, for crash reports.

`tools/debug_check.py` does both steps for `tests/projects/phase3` and checks
that the debuggers stop on a `.gd` line.

## Linux: gdb

```sh
gdb --args ./MyGame.x86_64 --headless
(gdb) set debug-file-directory /path/to/project/.godot/gdnc/symbols/<fingerprint>
(gdb) set breakpoint pending on
(gdb) break item.gd:17
(gdb) run
Thread 1 hit Breakpoint 1, gdnc_script_731855530::fn0__init (p_self=..., ...) at tests/projects/phase3/item.gd:17
(gdb) bt
#0  gdnc_script_731855530::fn0__init (...) at tests/projects/phase3/item.gd:17
#1  ... in gdnc_script_731855530::$_0::operator() (...) at script_731855530.cpp:463
#2  ... in gdnc::create_script_instance (...) at bridge/src/gdnc_instance.cpp:450
```

- The breakpoint is pending until the game loads the GDNC library.
- To see the source lines, run gdb where the paths resolve, or map them with
  `set substitute-path <build path> <your path>`.

## macOS: lldb

The official Godot editor binary uses the hardened runtime and cannot be
debugged. Debug an exported game instead:

1. In the export preset, enable `codesign/entitlements/debugging` (see the
   `macOS-gdnc-debuggable` preset in `tests/projects/phase3`).
2. Allow debugging on the machine: run `sudo DevToolsSecurity -enable` once.
   Otherwise macOS asks for an administrator password at every attach.

```sh
lldb -- MyGame.app/Contents/MacOS/MyGame --headless
(lldb) settings append target.debug-file-search-paths /path/to/project/.godot/gdnc/symbols/<fingerprint>
(lldb) breakpoint set --file item.gd --line 17
(lldb) run
```

VS Code (CodeLLDB) and Xcode use the same settings.

## Reading the generated code in a debugger

- **Functions:** `gdnc_script_<n>::fn<k>_<name>`. `<n>` is the script's
  id, a number taken from its path (`script_<n>.cpp`, whose first line
  names the `.gd` file); `<name>` is the GDScript function's name, so
  `fn0__init` is `_init`.
- **Locals:** C++ names. `l<slot>_<kind>` are local variables and
  `t<slot>_<kind>` temporaries, where kind is `i` (int), `f` (float), `b`
  (bool), `v` (Variant), or a value type's suffix. `p<n>` are parameters.
  Members are `self->m<index>`.
- **Comments:** each generated function starts with its GDScript signature,
  and each source line with its text (`// L17: made += 1`). Opening the
  generated `.cpp` maps C++ names back to GDScript ones.
- **Optimisation:** debug builds use `-O2`, so the debugger may say a
  variable is `<optimized out>`. Stepping by line still follows the `.gd`
  lines.

## Release builds: crash reports and symbol files

A release library keeps no names: no symbol names its functions, and only
the entry point is exported. Every export instead writes the build's symbol
files into `.godot/gdnc/symbols/<fingerprint>/`, where `<fingerprint>` is
the build's fingerprint, which the export log prints. They are made by `gdnc
build --symbols <dir>`, which compiles with a line map and debug info,
keeps both out of the library, and writes:

- the debug info: a `.dSYM` (macOS, iOS, visionOS), a
  `.build-id/<xx>/<rest>.debug` file (Linux, Android) or a `.pdb` (Windows);
- `functions.json`: each compiled function's address range in the library,
  with its `.gd` file, name and first line, and the library's ID.

A preset that builds several libraries (macOS universal, iOS, visionOS,
Android) gets a subfolder of these for each, named by target.

Each build's folder holds a record of its export, `export.txt`: the
targets (platform and architecture, comma-separated for a preset with
several), configuration, preset, path, date, and
`shipped=true` if the preset's **Keep Symbols** option was on. Turn that
on for every build you publish: an export not marked is replaced by the
next one for the same target and configuration, so the folder of a build you shipped without the option is
gone once you export again. Setting `shipped=true` in a folder's record by
hand keeps it too. Folders written by GDNC before records existed are
never deleted; delete the ones you no longer need. See also
[profiling.md](profiling.md).

When a release game crashes, Godot prints a backtrace whose GDNC frames
read `[4] 7f3a2b1c (Game.x86_64.so+43510) - ???` (a Windows or Linux
game's library has the export's name; elsewhere it is `libgdnc...`).
Save the log and run:

```sh
gdnc --headless --path <project> --script <toolchain>/gdnc_cli.gd -- symbolize /absolute/path/crash.txt
[4] res://main.gd:19 in crash_now
```

(Give the log's absolute path: `--path` makes the project folder the
working directory.) `symbolize` uses `--symbols <dir>` if given; else the
build named by the fingerprint in the log (run the game with `--verbose`
to print it: `GDNC: build key 1a2b3c4d`); else the build of the game's
library (`--library <path>`, matched by its ID); and with none of those,
the newest, with a warning. A fingerprint or library that matches no
folder is an error.
Exact lines come from `atos` (macOS) or `addr2line` (Linux); without them,
and for Windows builds, a frame gets its function's first line.

Godot's crash handler cannot be made to print the fingerprint, so a crash
log from a player names its build only if the game ran with `--verbose`;
otherwise use `--library` with the copy of the game you shipped.

Runtime errors in release builds (such as calling a method on `null`)
already name `res://file.gd:line` without any symbol files.

## Release builds after a runtime error

A debug build stops the function at a runtime error, as the interpreter
does. Godot's release interpreter mostly does not: its checks are
debug-only, so it reports nothing and goes on with whatever the operation
gave. A compiled release build does the same, and still prints the error
with its location:

- an operator gives the engine's result: `1 / 0` is 0 and `1 % 0` is 1,
  as on ARM (x86 crashes there), and `"%d" % "x"` is the message
  "a number is required";
- a failed call, property read, constructor or `GDScript.new()` gives the
  value the engine left: null, the callee's empty return value, or a
  message ("Instance base is null."); a variable or result of a built-in
  type gets the type's empty value instead (below);
- an assignment to a typed variable converts the value unchecked, as the
  variable type's constructor does (`"12"` into an `int` is 12), and
  leaves the variable as it was where no constructor takes the value (an
  `int` into a `String`);
- a failed cast gives null for a script's class (`5 as Enemy`), the value
  itself for an engine class (`5 as Node` is 5), and a built-in type's empty
  value (`null as Array` is `[]`);
- a failed set changes nothing, and a read out of bounds gives whatever the
  place for its result held before, which can differ from the interpreter's.

Where Godot's release interpreter leaves the function (a typed return of
the wrong type, a typed array or dictionary of the wrong element type, an
operator with no meaning for its operands, a call through `super`) or
crashes (an engine method called on `null`, a freed object
cast to a class, a failed iterator), a compiled release build reports the error and
leaves the function, which returns its return type's empty value (`0`, `""`,
`[]`, `{}`), as in every debug build.

Freed objects: a call by name on one, a second `free()` of it and a loop
over it report the error and go on. Godot checks these only with a debugger
attached; otherwise it can crash, in debug builds too. A freed object given
to an engine method or property that takes an object
(`parent.add_child(freed)`) reports the error, and the engine gets null for
it: Godot reads the freed object to find out, and can crash. Neither release
build checks for a freed object before an engine method called through a
variable of a known class (`node.get_path()` with `var node: Node`), nor as
a value put into a typed Array: only debug builds report those, and a release
build may crash.

An object of another class kept in a typed variable after the error: an engine
method of the variable's class called on it, and `free()` of a `RefCounted`,
report the error, where Godot's release interpreter uses the object as what it
is not, and can crash. The method call leaves the function, as one on null.

Two differences remain. A compiled variable or function result of a
built-in type (`int`, `Vector2`, `String`, `Array`, `Dictionary`...) only
ever holds that type: after an error it has the type's empty value, where the
release interpreter can leave null or an error message in it, and crash when
the code goes on to use it (`enemy.items.has("key")` with a null `enemy`).
A function given such a value runs, where the release interpreter, which
cannot pass null as an `int` or a `String`, leaves the call out in silence.
And where a failed read changes nothing (an index out of range, a
missing key of a typed Array or Dictionary, or a cast to a built-in type), its result is what an earlier
operation left in the same place: compiled code can have the type's empty
value (`""`, 0) or a condition's `false` there where the interpreter has an
earlier line's value or null.

The printed error reaches every logger, a script's `Logger` too, which the
release interpreter never calls there. Compiled code allows for that
logger's code: anything it frees or changes is seen by the rest of the
line, through the slower lookup by name.

## Engine messages

Errors the engine itself prints (`ERROR: ...`, as opposed to script
errors) read the same compiled as interpreted, with these exceptions, which
the engine's own code imposes and no extension can change:

- A message naming a script's class says `GDNCScript` where the
  interpreter's says `GDScript` (for example "Attempted to push_back an
  object into a TypedArray of incompatible type 'GDNCScript'"): the engine
  uses the script object's class, and compiled scripts are GDNC's. In the
  same way a message naming a coroutine's state says `GDNCFunctionState`
  where the interpreter's says `GDScriptFunctionState`.
- A script error on an engine class held as a value (`var c = Node`) names
  the class, as the interpreter's does, unless a script the game runs
  interpreted made the value (`GDScript.new()`, a mod): then it says
  `GDScriptNativeClass`, as the engine gives an extension no way to ask
  such a value for its class.
- A message naming a lambda shows no name where the interpreter's shows
  `<anonymous lambda>` (for example a signal calling a lambda with the
  wrong number of arguments): the engine asks the callable for its method,
  which a callable made by an extension cannot give. For the same reason
  interpreted code (a mod) calling `get_method()` on a compiled lambda, or
  on the connection a compiled `await` made, gets an empty name; compiled
  code gets the interpreter's.
- A static function held as a value (`var make := Enemy.make`) says `true`
  to `is_custom()` and `false` to `is_standard()`, the other way round than
  interpreted: the engine calls a standard callable by asking the script
  object, which cannot answer for a script made by an extension.
- The backtrace under an error is headed "GDNC backtrace" where the
  interpreter's says "GDScript backtrace", and a `ScriptBacktrace` from
  `Engine.capture_script_backtraces()` says "GDNC" from
  `get_language_name()`: the engine takes both from the script language,
  and it refuses a second language named GDScript. The frames, their
  functions, files and lines are the same.
- A `load()` that fails prints one more line compiled, after the same
  errors: "Error loading resource: 'res://...'.". The engine's
  ResourceLoader class, the only loader an extension can call, adds it;
  the interpreter calls the engine's internal loader, which does not.
- Emitting a signal that a script object does not have (`Signal(MyScript,
  "typo").emit()`) prints "Can't emit non-existing signal" compiled, and
  nothing interpreted: the engine checks it only for an object with a
  script of its own, which a compiled script is to it.

- A resource whose script preloads that same resource (`const BASE :=
  preload("stats.tres")` in the script of `stats.tres`): code that runs
  while the file loads, such as a setter, gets the resource being loaded
  from the constant, as in GDScript, when the file is binary. An export
  makes it so (`editor/export/convert_text_resources_to_binary`, on by
  default). Loaded from a text file (Run Compiled), or read by the script of
  a sub-resource or of a scene's node, the constant is null until the file
  has loaded: the engine does not let an extension reach it before. Such a
  file loads when the constant is first read, not with the script: Godot
  loads it then without its script. So does a scene whose node has the
  script that preloads it, if the script is being loaded by its path or for
  the scene; until the constant is read, or the script has an instance made
  after the load, it does not keep the scene loaded.
  Where the game loads that scene with another cache mode than usual
  (`CACHE_MODE_IGNORE`, `CACHE_MODE_REPLACE`), GDScript's constant stays an
  empty scene for good; compiled, it is the scene.
- A script in a circle of files (a button's script names the class of a
  panel, which preloads the button's scene): GDScript loads it or fails with
  "Could not preload resource file", depending on which of the files the game
  loads first. Compiled, it loads in either order.
- A script extending one that failed to load and names itself (as most with a
  `class_name` do): in an exported game GDScript fails the first such script
  it loads, and lets later ones load in part, with "Failed to compile depended
  scripts", their static functions working and `new()` giving an object without
  a script. Compiled, each of them fails as the first does.
- An inner class extending an inner class of a script that failed to load:
  GDScript's `new()` can print an engine error ("p_script->implicit_initializer"
  is null) and give null. Compiled, it gives the object.
- A script that fails to load because it uses another that failed: both report
  why, but the compiled one may repeat fewer of the errors that follow from
  the first.
- An object given another script (`set_script()`) by a function the running
  one calls: the running function's later calls to its own functions go to
  the old script's, where GDScript looks each up in the new script. Where the
  running function calls `set_script()` itself, they go to the new one's.
- A `RefCounted` that is being destroyed (`NOTIFICATION_PREDELETE`): `self` is
  null by then in GDScript, so that calling one of the object's own functions,
  or anything through `self.`, is a script error; in an exported game GDScript
  leaves the call out, or crashes. Compiled, the function is called. Nodes
  and other objects that are freed have their `self` in both.
- Two threads that load scripts sharing a dependency at the same moment: the
  second does not wait until the first has loaded all that the shared script
  preloads, so its static variables may be set before a setter of such a
  resource runs, and are set even if a script it uses then fails to load.
  Godot makes the second thread wait, which can hang the game when each
  thread needs a file the other is loading.

The C++ location after `at:` differs too, where GDNC reports the error
from its own code.

The engine's report of what was still alive at exit can count more
objects interpreted, when a game leaks a reference cycle. One such cycle
is a lambda using `self` connected to its own object's signal. An
interpreted lambda that does not use `self` keeps its script alive, so the
script leaks with the cycle, along with an internal object the
interpreter keeps for the script's native base class. A compiled script
stays loaded until exit anyway, so its lambdas do not hold it. Holding it
would change nothing while the game runs, and every lambda would pay for
it.

A compiled coroutine keeps one state object for the whole call, where the
interpreter makes a new one at each `await`, which would cost an object
at every `await`. Code sees the difference only by taking the state that
a later `await`'s connection binds (`Signal.get_connections()`), or the
one a hand call of `_signal_callback` returns when the function waits
again, and calling `_signal_callback` on it by hand: the interpreter
resumes the function, a compiled build prints `Parameter "function" is
null.` as for a state whose function has gone on.

## Profiling

Native profilers (Instruments, `perf`, VTune) resolve release builds'
samples through the same symbol files: see [profiling.md](profiling.md).
Debug builds keep their symbol names, so profilers show
`fn<k>_<name>` functions there without them.
