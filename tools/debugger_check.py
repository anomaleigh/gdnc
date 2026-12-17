#!/usr/bin/env python3
"""End-to-end check for GDNC: Godot's debugger and profiler on compiled code.

Runs tests/projects/debugger twice, interpreted and compiled (a debug
build, `-- --gdnc`), each time attached to a stand-in for the editor's
debugger (tools/remote_debugger.py), and runs the same session:

1. stop where _ready() gives a Node a script for Sprite2D (refused, as
   GDScript::instance_create() refuses it: a stop that cannot continue,
   whose stack is the script's file at line 1), read it and continue;
2. stop at the `breakpoint` statement after it, read it and continue;
3. stop at a breakpoint in add_up() (adder.gd:18, main.gd's base, running
   for main.gd's object), then read the stack and the variables of the
   innermost frame, and inspect `self` as the editor's remote scene tree
   does (scene:inspect_objects);
4. step into square(), then step over, reading the stack each time, and
   in square() the variables of its caller, add_up();
5. clear the breakpoint, set one on a plain line of plain_sum()'s loop
   (no call there: compiled code takes the locals snapshot only when it
   stops), and read the stack and variables on the loop's second pass;
6. clear that one and continue to the runtime error plain_sum() makes on
   the next frame, on another plain line, and read its stack and
   variables;
7. set a breakpoint in the script of an object release_sum() frees on that
   frame, by writing over the member holding it, and read the stack and
   the variables of release_sum(), set on the plain line before;
8. set breakpoints in the _to_string() and the _get() of an object
   shown_sum() formats with `%` and asks with `in`, in turn, reached on
   its loop's odd passes: the first, where a typed local declared later
   in the loop is still null, and the others, each after a pass with no
   stop (so the lines have run since a stop, which refreshes every
   frame's snapshot; the poll that does so every 64 lines falls elsewhere
   on some passes); read the stack and shown_sum()'s variables each
   time, set on the plain lines before;
9. stop on three lines of scoped_sum(), in a `match` pattern's block, in a
   later loop and after it, and read the variables each time;
10. start the script profiler and continue to the end, collecting the
   functions the profiler reports.

Compiled must match interpreted:
- the refused script's and the breakpoint statement's stops (whether they
  can continue, their errors, their stacks);
- the stacks (source, line, function per level);
- the locals, those in scope at the line and no others, and the members,
  with the same values in the same order (group entries included). Object
  IDs are not compared, nor the hidden variables the interpreter's bytecode
  adds for a loop ("@counter_pos");
- the inspected object's properties ("Members/..." and "Constants/..."
  per class among them), but for class categories: the editor binary the
  check runs adds one per script class for GDScript and one for an
  extension's script, a tools-only difference (exported games have none),
  and the script's class (GDNCScript), a known difference;
- the profiled functions' signatures;
- the printed output: expected_output.txt, which includes get_stack() and
  print_stack().

Usage:
    python3 tools/debugger_check.py
"""

import difflib
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from package_toolchain import package  # noqa: E402
from remote_debugger import DebuggerServer, ObjectID, TypedArray  # noqa: E402
from spike1_check import GODOT, CheckFailed, expect_output, remove_exports, run, import_project  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
PROJECT = REPO / "tests" / "projects" / "debugger"
SOURCE = "res://adder.gd"
BREAKPOINT = 18  # sum += square(i)
PLAIN_LINE = 36  # sum += last, in plain_sum()
RELEASED = ("res://held.gd", 13)  # In the freed object's _notification()
FORMATTED = ("res://shown.gd", 13)  # In _to_string(), run by `"%s" % shown`, on odd passes
ASKED = ("res://shown.gd", 20)  # In _get(), run by `"size" in shown`, on odd passes
SCOPED_LINES = (91, 95, 96)  # In scoped_sum()
HIDDEN_LOCALS = ("@counter_pos", "@container_pos", "@range_from", "@range_to", "@range_step", "@iterator_temp")
TIMEOUT = 60
PROPERTY_USAGE_CATEGORY = 128


def build(toolchain):
    """The project's debug library, built with `gdnc build`."""
    library = PROJECT / "bin" / "libgdnc.macos.template_debug.dylib"
    # gdnc opens the project, so it must not load an old, possibly broken, library.
    library.unlink(missing_ok=True)
    import_project(PROJECT)
    result = run([str(toolchain / "gdnc"), "--headless", "--path", str(PROJECT), "--script", str(toolchain / "gdnc_cli.gd"), "--",
                  "build", "--target", "macos-arm64", "--config", "template_debug", str(library)], timeout=600)
    if "gdnc: built" not in result.stdout:
        raise CheckFailed(f"build failed\n{result.stdout}\n{result.stderr}")


def stack(server):
    """The stopped thread's stack, as (source, line, function) per level."""
    server.send("get_stack_dump")
    dump = server.wait_for("stack_dump", TIMEOUT)
    return [tuple(dump[i:i + 3]) for i in range(1, len(dump), 3)]


def variables(server, level=0):
    """A frame's variables (level 0 the innermost), in order: [(kind, name, value)], kind 0 local, 1 member, 2 global."""
    server.send("get_stack_frame_vars", [level])
    (count,) = server.wait_for("stack_frame_vars", TIMEOUT)
    result = []
    for _ in range(count):
        name, kind, _, value, _ = server.wait_for("stack_frame_var", TIMEOUT)
        result.append((kind, name, value))
    return result


def comparable(value):
    """``value`` with object IDs, which differ between runs, made equal."""
    if isinstance(value, ObjectID):
        return "<object>"
    if isinstance(value, TypedArray):
        return TypedArray(value.element_type, [comparable(item) for item in value])
    if isinstance(value, list):
        return [comparable(item) for item in value]
    return value


def inspect(server, object_id):
    """The properties the editor's remote scene tree shows for ``object_id``,
    as (name, type, hint, hint string, usage, value), class categories left out."""
    server.send("scene:inspect_objects", [[object_id], False])
    (inspected,) = server.wait_for("scene:inspect_objects", TIMEOUT)
    properties = [[comparable(field) for field in prop] for prop in inspected[2] if not prop[4] & PROPERTY_USAGE_CATEGORY]
    for prop in properties:
        if prop[0] == "script" and prop[3] == "GDNCScript":
            prop[3] = "GDScript"  # The engine's own get_class() of a script, a known difference (README.md).
    return [tuple(prop) for prop in properties]


def resume(server, command):
    """Send a step command; wait until the game stops again."""
    server.send(command)
    if server.wait_for("debug_enter", TIMEOUT) is None:
        raise CheckFailed(f"the game did not stop after '{command}'")


def session(label, compiled):
    """Run the debugger session; return what it saw and the game's output."""
    server = DebuggerServer()
    command = [GODOT, "--headless", "--path", str(PROJECT), "--remote-debug", f"tcp://127.0.0.1:{server.port}",
               "--breakpoints", f"{SOURCE}:{BREAKPOINT}"] + (["--", "--gdnc"] if compiled else [])
    game = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    seen = {}
    try:
        server.accept(TIMEOUT)
        refused = server.wait_for("debug_enter", TIMEOUT)
        if refused is None:
            raise CheckFailed(f"{label}: no stop for the refused script")
        seen["refused"] = (refused[0], refused[1], stack(server))
        server.send("continue")
        statement = server.wait_for("debug_enter", TIMEOUT)
        if statement is None:
            raise CheckFailed(f"{label}: no stop at the breakpoint statement")
        seen["statement"] = (statement[0], statement[1], stack(server))
        server.send("continue")
        if server.wait_for("debug_enter", TIMEOUT) is None:
            raise CheckFailed(f"{label}: the breakpoint at {SOURCE}:{BREAKPOINT} was never hit")
        seen["breakpoint"] = stack(server)
        seen["variables"] = variables(server)
        seen["inspected"] = inspect(server, next(value for kind, name, value in seen["variables"] if (kind, name) == (1, "self")))
        resume(server, "step")
        seen["step"] = stack(server)
        seen["caller variables"] = variables(server, 1)
        resume(server, "next")
        seen["next"] = stack(server)
        server.send("breakpoint", [SOURCE, BREAKPOINT, False])
        server.send("breakpoint", [SOURCE, PLAIN_LINE, True])
        resume(server, "continue")
        resume(server, "continue")  # The loop's second pass.
        seen["plain line"] = stack(server)
        seen["plain line variables"] = variables(server)
        server.send("breakpoint", [SOURCE, PLAIN_LINE, False])
        server.send("continue")
        error = server.wait_for("debug_enter", TIMEOUT)
        if error is None:
            raise CheckFailed(f"{label}: no stop for plain_sum()'s division by zero")
        seen["error"] = (error[0], error[1], stack(server))
        seen["error variables"] = variables(server)
        server.send("breakpoint", [*RELEASED, True])
        resume(server, "continue")
        seen["released"] = stack(server)
        seen["released caller variables"] = variables(server, 1)
        server.send("breakpoint", [*RELEASED, False])
        for key, location in (("formatted", FORMATTED), ("asked", ASKED)):
            server.send("breakpoint", [*location, True])
            for n in (1, 3, 5, 7):
                resume(server, "continue")
                seen[f"{key} {n}"] = stack(server)
                seen[f"{key} {n} caller variables"] = variables(server, 1)
            server.send("breakpoint", [*location, False])
        for line in SCOPED_LINES:
            server.send("breakpoint", [SOURCE, line, True])
            resume(server, "continue")
            seen[f"scoped {line}"] = stack(server)
            seen[f"scoped {line} variables"] = variables(server)
            server.send("breakpoint", [SOURCE, line, False])
        server.send("profiler:servers", [True])
        server.send("continue")
        signatures = set()
        while (message := server.receive(TIMEOUT)) is not None:
            if message[0] == "servers:function_signature":
                signatures.add(message[1][0])
        seen["profiled"] = signatures
        stdout, stderr = game.communicate(timeout=TIMEOUT)
    finally:
        # Never leave a game waiting in the debugger.
        game.kill()
        server.close()
    expect_output(label, subprocess.CompletedProcess(command, game.returncode, stdout, stderr), project=PROJECT)
    return seen


def compare(interpreted, compiled):
    """Compiled code must show the debugger what interpreted code does."""
    for key in ("refused", "statement", "error"):
        if interpreted[key] != compiled[key]:
            raise CheckFailed(f"{key}: stops differ\n  interpreted {interpreted[key]}\n  compiled    {compiled[key]}")
    passes = [f"{key} {n}" for key in ("formatted", "asked") for n in (1, 3, 5, 7)]
    scoped = [f"scoped {line}" for line in SCOPED_LINES]
    for key in ("breakpoint", "step", "next", "plain line", "released", *passes, *scoped):
        if interpreted[key] != compiled[key]:
            raise CheckFailed(f"{key}: stacks differ\n  interpreted {interpreted[key]}\n  compiled    {compiled[key]}")
    for key in ("variables", "caller variables", "plain line variables", "error variables", "released caller variables", *[f"{key} caller variables" for key in passes], *[f"{key} variables" for key in scoped]):
        # Members are compared below; globals: the interpreter lists its own, e.g. native classes.
        listed = [[(name, comparable(value)) for kind, name, value in seen[key] if kind == 0 and name not in HIDDEN_LOCALS] for seen in (interpreted, compiled)]
        # As text: in Python 1 == 1.0 == True.
        if repr(listed[0]) != repr(listed[1]):
            raise CheckFailed(f"{key}: locals differ\n  interpreted {listed[0]}\n  compiled    {listed[1]}")
    members = {label: [(name, comparable(value)) for kind, name, value in seen["variables"] if kind == 1] for label, seen in (("interpreted", interpreted), ("compiled", compiled))}
    if members["interpreted"] != members["compiled"]:
        raise CheckFailed(f"variables: members differ\n  interpreted {members['interpreted']}\n  compiled    {members['compiled']}")
    if interpreted["inspected"] != compiled["inspected"]:
        diff = "\n".join(difflib.unified_diff([repr(p) for p in interpreted["inspected"]], [repr(p) for p in compiled["inspected"]], "interpreted", "compiled", lineterm=""))
        raise CheckFailed(f"inspected self: properties differ\n{diff}")
    if interpreted["profiled"] != compiled["profiled"]:
        raise CheckFailed(f"profiler: functions differ\n  interpreted {sorted(interpreted['profiled'])}\n  compiled    {sorted(compiled['profiled'])}")


def main():
    try:
        build(package(link_zig=True, targets=["macos-arm64"]))
        interpreted = session("interpreted", compiled=False)
        compiled = session("compiled", compiled=True)
        compare(interpreted, compiled)
        for key in ("plain line variables", "error variables", "released caller variables", "formatted 7 caller variables", "asked 7 caller variables"):
            print(f"{key}: {[(name, value) for kind, name, value in compiled[key] if kind == 0]}")
        print(f"PASS debugger (stopped at {compiled['breakpoint'][0]}, stepped to {compiled['step'][0]} and {compiled['next'][0]}; "
              f"{len(compiled['variables'])} variables; profiled {len(compiled['profiled'])} functions)")
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        remove_exports()
    return 0


if __name__ == "__main__":
    sys.exit(main())
