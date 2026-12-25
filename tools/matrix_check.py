#!/usr/bin/env python3
"""The never-slower and parity check over everything a script can do with
the engine's built-in values: generated, not hand-picked.

The benchmarks (bench.py) time patterns someone thought to write. This
check generates its cases from the engine's own description of its API
(thirdparty/godot-cpp/gdextension/extension_api-<version>.json), so a type,
operator, method or utility function nobody thought of is covered too, and
an engine upgrade adds its new ones: every operator on every pair of
operand types, every built-in method, member, index, constructor and
utility function, iteration over every iterable type, and GDScript's own
utility functions, each written untyped (`var a = ...`) and typed
(`var a: Vector2 = ...`). Objects get cases of their own (object_*): every
operator the engine registers for an object, every method of Object, the
utility functions taking one, and what GDScript does with one (`is`, `as`,
truth, `== null`, `self`, storing and passing), each with every kind of
object in OBJECTS (a Node, a RefCounted, the script's own instance, null,
a freed object). Cases needing a Callable or a typed container are left
out, and so are those whose result changes from run to run (random
numbers, hashes, addresses); EXCLUDED names the rest.

Each case is one function: a loop doing the operation four times per
pass on values passed in as arguments (so no compiler can fold it). The
project is exported for macOS interpreted and compiled, in debug and in
release, and run:

- **Parity.** Every case's result (its value after the loop, and the
  value it changes if it changes one, as var_to_str() writes them; an
  object as its class) must be identical interpreted and compiled, in
  debug and in release, and so must whether it raised an engine error on
  its trial run (a Logger counts them). A case raising one in both builds
  is not timed: its time would be the error's printing.
- **Never slower.** In release, each case's time per pass is measured in
  every run (the loop sized to take about 3 ms), the two builds
  alternating; a case whose compiled median is above its interpreted one
  is measured again, alone, nine more times each, and fails if it is still
  more than TOLERANCE slower. Cases within TOLERANCE either way are listed
  as level: compiled code should be faster, so each is worth a look.
- **Known slower.** tests/matrix/known_slower.txt lists the cases still
  slower, each with the highest ratio measured and why. A listed case
  fails only if it gets clearly worse (above KNOWN_MARGIN times its
  ratio); one no longer slower is named, to be taken off the list.

Usage:
    python3 tools/matrix_check.py [--runs 5] [--only PATTERN[,PATTERN...]] [--keep]
    python3 tools/matrix_check.py --self-test
"""

import argparse
import fnmatch
import json
import shutil
import statistics
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bench  # noqa: E402
import godot_version  # noqa: E402
import re  # noqa: E402
from spike1_check import EXPORTS, GODOT, CheckFailed, app_binary  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
WORK = REPO / "build" / "matrix"
OUT_NAME = "matrix"
TOLERANCE = 0.03
CONFIRM_RUNS = 9
KNOWN_SLOWER = REPO / "tests" / "matrix" / "known_slower.txt"
KNOWN_MARGIN = 1.15
CASES_PER_SCRIPT = 120

# A value of each type the cases use, as GDScript. Strings hold a `%s`, so
# that `%` formats them; containers are small, and built anew by every
# call (a constant would be read-only).
SAMPLES = {
    "bool": "true",
    "int": "3",
    "float": "1.5",
    "String": '"ab%sc"',
    "StringName": '&"name"',
    "NodePath": '^"a/b:c"',
    "Vector2": "Vector2(1.5, -2.25)",
    "Vector2i": "Vector2i(3, -4)",
    "Rect2": "Rect2(1.0, 2.0, 3.5, 4.5)",
    "Rect2i": "Rect2i(1, 2, 3, 4)",
    "Vector3": "Vector3(1.5, -2.25, 0.5)",
    "Vector3i": "Vector3i(3, -4, 5)",
    "Transform2D": "Transform2D(0.5, Vector2(2.0, 3.0))",
    "Vector4": "Vector4(1.5, -2.25, 0.5, 2.0)",
    "Vector4i": "Vector4i(3, -4, 5, 6)",
    "Plane": "Plane(Vector3(0.0, 1.0, 0.0), 2.0)",
    "Quaternion": "Quaternion(Vector3(0.0, 1.0, 0.0), 0.5)",
    "AABB": "AABB(Vector3(1.0, 2.0, 3.0), Vector3(4.0, 5.0, 6.0))",
    "Basis": "Basis(Vector3(0.0, 1.0, 0.0), 0.5)",
    "Transform3D": "Transform3D(Basis(Vector3(0.0, 1.0, 0.0), 0.5), Vector3(1.0, 2.0, 3.0))",
    "Projection": "Projection(Transform3D(Basis(Vector3(0.0, 1.0, 0.0), 0.5), Vector3(1.0, 2.0, 3.0)))",
    "Color": "Color(0.25, 0.5, 0.75, 1.0)",
    "Dictionary": '{"k": 1, 2: "b", &"n": 1.5}',
    "Array": "[3, 1.5, \"ab\", Vector2(1.0, 2.0)]",
    "PackedByteArray": "PackedByteArray([1, 2, 3, 4, 5, 6, 7, 8])",
    "PackedInt32Array": "PackedInt32Array([3, 1, 2])",
    "PackedInt64Array": "PackedInt64Array([3, 1, 2])",
    "PackedFloat32Array": "PackedFloat32Array([1.5, 0.25, 2.0])",
    "PackedFloat64Array": "PackedFloat64Array([1.5, 0.25, 2.0])",
    "PackedStringArray": 'PackedStringArray(["ab", "c", "de"])',
    "PackedVector2Array": "PackedVector2Array([Vector2(1.0, 2.0), Vector2(3.0, 4.0)])",
    "PackedVector3Array": "PackedVector3Array([Vector3(1.0, 2.0, 3.0), Vector3(4.0, 5.0, 6.0)])",
    "PackedColorArray": "PackedColorArray([Color(0.1, 0.2, 0.3), Color(0.4, 0.5, 0.6)])",
    "PackedVector4Array": "PackedVector4Array([Vector4(1.0, 2.0, 3.0, 4.0)])",
    "Variant": "3",
}
# Values the same type can also take, for a second operand or argument
# where the first would make the operation meaningless or an error (a
# division by zero is not one: the samples are not zero).
CONTAINERS = {"Dictionary", "Array"} | {name for name in SAMPLES if name.startswith("Packed")}
# GDScript's operators as the API names them; `xor` has no GDScript syntax.
BINARY = {"==": "==", "!=": "!=", "<": "<", "<=": "<=", ">": ">", ">=": ">=", "+": "+", "-": "-", "*": "*", "/": "/", "%": "%",
          "**": "**", "<<": "<<", ">>": ">>", "&": "&", "|": "|", "^": "^", "and": "and", "or": "or", "in": "in"}
UNARY = {"unary-": "-", "unary+": "+", "not": "not ", "~": "~"}
# Each operator's word in case names.
WORDS = {"==": "eq", "!=": "ne", "<": "lt", "<=": "le", ">": "gt", ">=": "ge", "+": "add", "-": "sub", "*": "mul", "/": "div", "%": "mod",
         "**": "pow", "<<": "shl", ">>": "shr", "&": "band", "|": "bor", "^": "bxor", "and": "and", "or": "or", "in": "in",
         "unary-": "neg", "unary+": "pos", "not": "not", "~": "bnot", "xor": "xor"}
# Left out, with why: their result differs from run to run (random,
# addresses, time), they print or wait, or they need what the cases do not
# make (objects, resources).
EXCLUDED = {
    "utility": {"print", "print_rich", "printerr", "printraw", "prints", "printt", "print_verbose", "push_error", "push_warning",
                "randf", "randi", "randf_range", "randi_range", "randfn", "rand_from_seed", "randomize", "seed",
                "instance_from_id", "is_instance_id_valid", "is_instance_valid", "weakref", "rid_allocate_id", "rid_from_int64",
                "bytes_to_var_with_objects", "var_to_bytes_with_objects", "is_same", "error_string", "type_string"},
    "method": {"Array.shuffle", "Array.pick_random", "Dictionary.get_typed_script", "Array.get_typed_script", "String.hash",
               "StringName.hash", "NodePath.hash", "Array.hash", "Dictionary.hash", "Callable.hash", "Signal.hash"},
}


# The kinds of object the object cases use: (sample, static type in typed
# cases). The helpers are in each cases script (CASES_HELPERS).
OBJECTS = {
    "node": ("_node()", "Node"),
    "counted": ("_counted()", "RefCounted"),
    "self": ("self", "RefCounted"),
    "null": ("null", "Node"),
    "freed": ("_freed()", "Object"),
}
# Object's methods left out: they change from run to run (ids,
# addresses), queue work never run, or break the object.
EXCLUDED_OBJECT_METHODS = {"get_instance_id", "to_string", "notification", "set_script", "call_deferred", "set_deferred", "free"}
CASES_HELPERS = """\
var made: Array[Node] = []
var held = null


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE:
		for node in made:
			node.free()


func _node() -> Node:
	var node := Node.new()
	made.append(node)
	return node


func _counted() -> RefCounted:
	return RefCounted.new()


func _freed():
	var object := Object.new()
	object.free()
	return object


func _same(x):
	return x


# What Object's methods returning nothing can change.
func _state(object):
	if object == null:
		return null
	return [object.get_meta_list(), object.get_signal_list().size(), object.is_blocking_signals(), object.can_translate_messages(),
		object.get_translation_domain(), object.get("name")]
"""


def sample(type_name):
    """The sample for a type the API names, or None if the cases cannot make one."""
    if type_name.startswith(("enum::", "bitfield::")):
        return "0"
    return SAMPLES.get(type_name)


def typed(type_name):
    """GDScript's static type for a type the API names (none for Variant)."""
    if type_name in ("Variant", "Nil") or type_name.startswith(("enum::", "bitfield::")):
        return "int" if type_name.startswith(("enum::", "bitfield::")) else None
    return type_name


def function(name, params, body, result_type=None, mutating_receiver=None, changed=None):
    """A case's GDScript function: `body` (a statement, with `r =` where it
    has a value) four times a pass, `n` passes, returning r, and with it
    ``changed``, the expression `body` changes, if any."""
    signature = ", ".join(["n: int"] + [f"{p}: {t}" if t else p for p, t in params])
    lines = [f"func {name}({signature}):", f"\tvar r{': ' + result_type if result_type else ''}" + ("" if result_type else " = null")]
    lines.append("\tfor i in n:")
    for _ in range(4):
        if mutating_receiver:
            lines.append(f"\t\t{mutating_receiver}")
        lines.append(f"\t\t{body}")
    lines.append(f"\treturn [r, {changed}]" if changed else "\treturn r")
    return "\n".join(lines)


def cases(api):
    """[(name, GDScript function, [argument samples])], every case of the matrix."""
    out = []
    classes = {c["name"]: c for c in api["builtin_classes"]}

    seen = set()

    def add(name, params, args, body, result_type=None, mutating=None, flavours=("u", "t"), changed=None):
        if name in seen:
            return  # `==` with a Variant, made the same type as an entry of its own.
        seen.add(name)
        for flavour in flavours:
            ps = [(p, t if flavour == "t" else None) for p, t in params]
            rt = result_type if flavour == "t" else None
            receiver = mutating(flavour) if mutating else None
            out.append((f"{name}_{flavour}", function(f"{name}_{flavour}", ps, body, rt, receiver, changed), args))

    for c in classes.values():
        left = c["name"]
        if sample(left) is None:
            continue
        for op in c.get("operators", []):
            right = op.get("right_type")
            if right == "Variant":
                right = left  # Compared with its own type: another is an error.
            result = typed(op["return_type"])
            label = f"op_{left}_{WORDS[op['name']]}" + (f"_{right}" if right else "")
            if right is None:
                if op["name"] in UNARY:
                    add(label, [("a", typed(left))], [sample(left)], f"r = {UNARY[op['name']]}a", result)
                continue
            if op["name"] not in BINARY or sample(right) is None:
                continue
            add(label, [("a", typed(left)), ("b", typed(right))], [sample(left), sample(right)], f"r = a {BINARY[op['name']]} b", result)
        for member in c.get("members", []):
            if sample(member["type"]) is None:
                continue
            add(f"get_{left}_{member['name']}", [("a", typed(left))], [sample(left)], f"r = a.{member['name']}", typed(member["type"]))
            add(f"set_{left}_{member['name']}", [("a", typed(left)), ("v", typed(member["type"]))], [sample(left), sample(member["type"])],
                f"a.{member['name']} = v", None, changed="a")
        element = c.get("indexing_return_type")
        if element and not c.get("is_keyed") and sample(element) is not None:
            add(f"index_get_{left}", [("a", typed(left)), ("k", "int")], [sample(left), "1"], "r = a[k]", typed(element))
            add(f"index_set_{left}", [("a", typed(left)), ("k", "int"), ("v", typed(element))], [sample(left), "1", sample(element)], "a[k] = v", None, changed="a")
        if c.get("is_keyed"):
            add(f"key_get_{left}", [("a", typed(left)), ("k", None)], [sample(left), '"k"'], "r = a[k]", None)
            add(f"key_set_{left}", [("a", typed(left)), ("k", None), ("v", None)], [sample(left), '"k"', "2"], "a[k] = v", None, changed="a")
        for index, method in enumerate(c.get("methods", [])):
            qualified = f"{left}.{method['name']}"
            if method.get("is_vararg") or qualified in EXCLUDED["method"]:
                continue
            arguments = method.get("arguments", [])
            if any(sample(a["type"]) is None for a in arguments):
                continue
            names = [f"x{i}" for i in range(len(arguments))]
            params = [(p, typed(a["type"])) for p, a in zip(names, arguments)]
            args = [sample(a["type"]) for a in arguments]
            result = typed(method["return_type"]) if "return_type" in method else None
            call = f"{method['name']}({', '.join(names)})"
            label = f"method_{left}_{method['name']}"
            if method.get("is_static"):
                body = f"{left}.{call}"
                add(label, params, args, f"r = {body}" if result is not None or "return_type" in method else body, result)
                continue
            mutating = None
            if not method.get("is_const") and left in CONTAINERS:
                # A method changing a container changes a fresh one each
                # time, or the loop would grow it.
                mutating = lambda flavour, left=left: f"a = {sample(left)}"
            body = f"r = a.{call}" if "return_type" in method else f"a.{call}"
            add(label, [("a", typed(left))] + params, [sample(left)] + args, body, result, mutating, changed=None if method.get("is_const") else "a")
        for constructor in c.get("constructors", []):
            arguments = constructor.get("arguments", [])
            if any(sample(a["type"]) is None for a in arguments):
                continue
            names = [f"x{i}" for i in range(len(arguments))]
            add(f"new_{left}_" + ("_".join(a["type"].replace("::", "") for a in arguments) or "empty"), [(p, typed(a["type"])) for p, a in zip(names, arguments)], [sample(a["type"]) for a in arguments],
                f"r = {left}({', '.join(names)})", typed(left))
        if left in CONTAINERS | {"String", "int", "float", "Vector2", "Vector2i", "Vector3", "Vector3i"}:
            add(f"iterate_{left}", [("a", typed(left))], [sample(left)], "for x in a: r = x", None)

    for utility in api["utility_functions"]:
        name = utility["name"]
        if name in EXCLUDED["utility"] or utility.get("category") == "random":
            continue
        arguments = utility.get("arguments", [])
        if utility.get("is_vararg"):
            arguments = arguments or [{"type": "Variant"}, {"type": "Variant"}]
            if len(arguments) < 2:
                arguments = arguments + [{"type": "Variant"}]
        if any(sample(a["type"]) is None for a in arguments):
            continue
        names = [f"x{i}" for i in range(len(arguments))]
        result = typed(utility["return_type"]) if "return_type" in utility else None
        body = f"r = {name}({', '.join(names)})" if "return_type" in utility else f"{name}({', '.join(names)})"
        add(f"utility_{name}", [(p, typed(a["type"])) for p, a in zip(names, arguments)], [sample(a["type"]) for a in arguments], body, result)

    # GDScript's own utility functions (gdscript_utility_functions.cpp).
    for name, arguments, result in [
        ("len_String", ["String"], "int"), ("len_Array", ["Array"], "int"), ("len_Dictionary", ["Dictionary"], "int"),
        ("len_PackedInt32Array", ["PackedInt32Array"], "int"), ("char", ["int"], "String"), ("ord", ['"a"'], "int"),
        ("range", ["int"], "Array"), ("convert", ["float", "TYPE_INT"], None), ("type_exists", ['&"Node"'], "bool"),
        ("Color8", ["int", "int", "int"], "Color"),
    ]:
        function_name = name.split("_")[0] if name.startswith("len_") else name
        args = [SAMPLES[a] if a in SAMPLES else a for a in arguments]
        params = [(f"x{i}", typed(a) if a in SAMPLES else None) for i, a in enumerate(arguments)]
        if function_name == "char":
            args = ["65"]
        add(f"gdscript_{name}", params, args, f"r = {function_name}({', '.join(p for p, _ in params)})", result)

    # Objects: each case with each kind of object.
    for kind, (object_sample, object_type) in OBJECTS.items():
        # The operators the API lists with an object on the right.
        for c in classes.values():
            left = c["name"]
            for op in c.get("operators", []):
                if op.get("right_type") != "Object" or op["name"] not in BINARY or op["name"] == "%" or sample(left) is None:
                    continue  # `%` writes the object's address.
                add(f"object_op_{left}_{WORDS[op['name']]}_{kind}", [("a", typed(left)), ("b", object_type)], [sample(left), object_sample],
                    f"r = a {BINARY[op['name']]} b", typed(op["return_type"]))
        # Those the engine registers with one on the left (variant_op.cpp),
        # which the API does not list: Object is not a built-in class.
        for other, (other_sample, other_type) in OBJECTS.items():
            for op in ("==", "!=", "and", "or"):
                add(f"object_op_{WORDS[op]}_{kind}_{other}", [("a", object_type), ("b", other_type)], [object_sample, other_sample], f"r = a {op} b", "bool")
        for right in ("bool", "int", "float"):
            for op in ("and", "or"):
                add(f"object_op_{WORDS[op]}_{kind}_{right}", [("a", object_type), ("b", right)], [object_sample, sample(right)], f"r = a {op} b", "bool")
        for container in ("Array", "Dictionary"):
            add(f"object_op_in_{kind}_{container}", [("a", object_type), ("b", container)], [object_sample, sample(container)], "r = a in b", "bool")
        add(f"object_op_not_{kind}", [("a", object_type)], [object_sample], "r = not a", "bool")
        if kind == "freed":
            # A method or property of a freed object, untyped, is the freed
            # memory's, unless the debugger is on (Variant::callp()): exported
            # builds crash, interpreted as compiled. Typed, the argument is
            # refused before the call.
            continue
        # Release interpreters call a typed null's method unchecked, and
        # crash (OPCODE_CALL_METHOD_BIND): null's are untyped only.
        flavours = ("u",) if kind == "null" else ("u", "t")
        # Object's methods.
        for method in next(c for c in api["classes"] if c["name"] == "Object")["methods"]:
            arguments = method.get("arguments", [])
            if method.get("is_vararg") or method["name"] in EXCLUDED_OBJECT_METHODS or any(sample(a["type"]) is None for a in arguments):
                continue
            names = [f"x{i}" for i in range(len(arguments))]
            returned = method.get("return_value", {}).get("type")
            result = "Array" if returned and returned.startswith("typedarray::") else typed(returned) if returned else None
            call = f"a.{method['name']}({', '.join(names)})"
            add(f"object_method_{method['name']}_{kind}", [("a", object_type)] + [(p, typed(a["type"])) for p, a in zip(names, arguments)],
                [object_sample] + [sample(a["type"]) for a in arguments], f"r = {call}" if returned else call, result, flavours=flavours,
                changed=None if returned else "_state(a)")
        add(f"object_method_call_{kind}", [("a", object_type)], [object_sample], 'r = a.call(&"get_class")', None, flavours=flavours)
        add(f"object_get_name_{kind}", [("a", object_type)], [object_sample], "r = a.name", None)
        add(f"object_set_name_{kind}", [("a", object_type)], [object_sample], 'a.name = &"n"', None, changed="a.name")
    for kind, (object_sample, object_type) in OBJECTS.items():
        # What GDScript does with one.
        for label, body, result in [
            ("is_Node", "r = a is Node", "bool"), ("is_RefCounted", "r = a is RefCounted", "bool"), ("as_Node", "r = a as Node", None),
            ("truth", "r = 1 if a else 0", "int"), ("eq_null", "r = a == null", "bool"), ("ne_null", "r = a != null", "bool"),
            ("typeof", "r = typeof(a)", "int"), ("is_instance_valid", "r = is_instance_valid(a)", "bool"),
            ("weakref", "r = weakref(a)", None), ("store", "held = a", None), ("pass", "r = _same(a)", None),
            ("eq_self", "r = a == self", "bool"), ("self_ne", "r = self != a", "bool"), ("is_same_self", "r = is_same(self, a)", "bool"),
        ]:
            if label == "as_Node" and kind == "freed":
                continue  # Release interpreters cast the freed memory, and crash.
            add(f"object_{label}_{kind}", [("a", object_type)], [object_sample], body, result, changed="held" if label == "store" else None)
        add(f"object_is_same_{kind}", [("a", object_type), ("b", object_type)], [object_sample, object_sample], "r = is_same(a, b)", "bool")
    for label, body in [("self", "r = self"), ("self_get_class", "r = self.get_class()"), ("implicit_get_class", "r = get_class()")]:
        add(f"object_{label}", [], [], body, None)
    return out


HARNESS = '''\
# Generated by tools/matrix_check.py: runs every case of the matrix.
extends Node

const SCRIPTS = [%SCRIPTS%]
var errors := 0


class ErrorCount extends Logger:
	var target: Node

	func _log_error(_function: String, _file: String, _line: int, _code: String, _rationale: String, _editor_notify: bool, _error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		target.errors += 1


func _ready() -> void:
	var counter := ErrorCount.new()
	counter.target = self
	OS.add_logger(counter)
	var timed := not OS.get_cmdline_user_args().has("--untimed")
	var only := []
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--only="):
			only = argument.trim_prefix("--only=").split(",")
	for path in SCRIPTS:
		var cases = load(path).new()
		for entry in cases.cases():
			var name: String = entry[0]
			if not only.is_empty() and not only.has(name):
				continue
			var arguments: Array = entry[1]
			errors = 0
			var result = cases.callv(name, [1] + arguments)
			var failed := errors > 0
			var nanoseconds := 0
			if timed and not failed:
				var passes := 1
				while true:
					var start := Time.get_ticks_usec()
					cases.callv(name, [passes] + arguments)
					var elapsed := Time.get_ticks_usec() - start
					if elapsed >= 1000 or passes >= 1 << 24:
						break
					passes *= 2
				passes *= 3
				var start := Time.get_ticks_usec()
				result = cases.callv(name, [passes] + arguments)
				nanoseconds = (Time.get_ticks_usec() - start) * 1000 / passes
			print("%s %s%s %d" % [name, "error:" if failed else "", shown(result).replace("\\n", "\\\\n").replace(" ", ""), nanoseconds])
	OS.remove_logger(counter)
	get_tree().quit()


# A result as text: an object as its class (or "freed"), since var_to_str()
# would write its properties, some of them run to run different.
static func shown(value) -> String:
	if typeof(value) == TYPE_OBJECT:
		return "<%s>" % (value.get_class() if is_instance_valid(value) else "freed")
	if typeof(value) == TYPE_ARRAY:
		return "[%s]" % ",".join(value.map(shown))
	return var_to_str(value)
'''


def write_project(selected):
    """The matrix project, in WORK/project: tests/bench's settings and
    library, the harness as bench.gd (main.tscn runs it), the cases split
    over scripts."""
    project = WORK / "project"
    shutil.rmtree(project, ignore_errors=True)
    project.mkdir(parents=True)
    for name in ("project.godot", "main.tscn"):
        shutil.copy2(bench.PROJECT / name, project / name)
    shutil.copytree(bench.PROJECT / "bin", project / "bin", ignore=shutil.ignore_patterns("*.dylib", "*.dSYM", "*.so", "*.dll"))
    settings = (project / "project.godot").read_text()
    start = settings.find("[autoload]")
    if start >= 0:
        end = settings.find("\n[", start + 1)
        settings = settings[:start] + settings[end + 1:]
    (project / "project.godot").write_text(settings)
    scripts = []
    for first in range(0, len(selected), CASES_PER_SCRIPT):
        chunk = selected[first:first + CASES_PER_SCRIPT]
        path = f"res://cases_{first // CASES_PER_SCRIPT:03d}.gd"
        listing = ",\n\t\t".join(f'["{name}", [{", ".join(args)}]]' for name, _, args in chunk)
        source = f"# Generated by tools/matrix_check.py.\nextends RefCounted\n\n{CASES_HELPERS}\n\nfunc cases() -> Array:\n\treturn [\n\t\t{listing},\n\t]\n\n\n"
        source += "\n\n\n".join(code for _, code, _ in chunk) + "\n"
        (project / path.removeprefix("res://")).write_text(source)
        scripts.append(path)
    (project / "bench.gd").write_text(HARNESS.replace("%SCRIPTS%", ", ".join(f'"{s}"' for s in scripts)))
    return project


def rejected(project):
    """The cases GDScript's parser rejects in ``project``'s scripts (the API
    lists some forms the analyzer refuses, e.g. a Quaternion indexed by a
    typed int), by function name."""
    names = set()
    for script in sorted(project.glob("cases_*.gd")):
        checked = subprocess.run([GODOT, "--headless", "--path", str(project), "--check-only", "--script", f"res://{script.name}"],
                                 capture_output=True, text=True, timeout=600)
        lines = script.read_text().splitlines()
        for line in re.findall(rf"res://{re.escape(script.name)}:(\d+)\)", checked.stdout + checked.stderr):
            for number in range(int(line) - 1, -1, -1):
                if match := re.match(r"func (\w+)\(", lines[number]):
                    names.add(match.group(1))
                    break
    return names


def parse(stdout):
    """{case: (result, nanoseconds per pass)}; the result of a case that
    raised an engine error on its trial run starts "error:" (and it is not
    timed)."""
    return bench.parse(stdout)


def run(app, arguments=()):
    result = subprocess.run([str(app_binary(app)), "--headless", "--", *arguments], capture_output=True, text=True, timeout=3600, cwd=EXPORTS)
    parsed = parse(result.stdout)
    if result.returncode != 0 or not parsed:
        raise CheckFailed(f"{app.name} failed (exit code {result.returncode})\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    return parsed


def differences(interpreted, compiled, build):
    """Lines naming each case whose result differs, or in debug whether it
    raised an engine error. (Godot's release interpreter reports no
    errors; a compiled release build still prints them, by design:
    docs/debugging.md, "Release builds after a runtime error".)"""
    lines = []
    for name, (value, _) in interpreted.items():
        other = compiled.get(name, ("missing", 0))[0]
        if build == "release":
            value, other = value.removeprefix("error:"), other.removeprefix("error:")
        if other != value:
            lines.append(f"{build}: {name}: interpreted {value[:120]}, compiled {other[:120]}")
    return lines


def verdicts(interpreted, compiled):
    """(slower, level): cases whose compiled median time per pass is above
    the interpreted one, and those within TOLERANCE either way (both
    sorted, worst first, as (ratio, name))."""
    slower, level = [], []
    for name, (value, _) in interpreted[0].items():
        if any(run[name][0].startswith("error:") for run in interpreted + compiled):
            continue  # Not timed.
        a = statistics.median(run[name][1] for run in interpreted)
        b = statistics.median(run[name][1] for run in compiled)
        if a == 0:
            continue
        ratio = b / a
        if ratio > 1:
            slower.append((ratio, name))
        elif ratio >= 1 - TOLERANCE:
            level.append((ratio, name))
    return sorted(slower, reverse=True), sorted(level, reverse=True)


def known_slower(text):
    """{case name: highest ratio measured} from known_slower.txt's text."""
    known = {}
    for line in text.splitlines():
        line = line.split("#", 1)[0].split()
        if line:
            known[line[0]] = float(line[1])
    return known


def judge(slower, known):
    """(failing, tolerated): confirmed slower cases not listed or clearly
    worse than listed, and the listed ones within their margin."""
    failing = [(ratio, name) for ratio, name in slower if ratio > known.get(name, 0) * KNOWN_MARGIN]
    return failing, [case for case in slower if case not in failing]


def self_test():
    api = json.loads(godot_version.api_file().read_text())
    all_cases = cases(api)
    names = [name for name, _, _ in all_cases]
    assert len(names) == len(set(names)), "case names repeat"
    by_name = {name: code for name, code, _ in all_cases}
    assert "r = a + b" in by_name["op_Vector2_add_Vector2_t"] and "func op_Vector2_eq_Vector2_u(n: int, a, b):" in by_name["op_Vector2_eq_Vector2_u"]
    assert "r = -a" in by_name["op_Vector2_neg_t"] and "new_Vector2_float_float_u" in by_name
    assert any(name.startswith("method_Array_append") for name in names) and any(name.startswith("utility_lerp") for name in names)
    assert by_name["gdscript_len_Array_u"].count("r = len(x0)") == 4
    assert "a = [" in by_name["method_Array_append_u"], by_name["method_Array_append_u"]
    # What a case changes is part of its result: r alone would be null, or only what the method returned.
    for name in ("set_Vector2_x_t", "index_set_Array_u", "key_set_Dictionary_u", "method_Array_append_u", "method_Array_pop_back_t"):
        assert by_name[name].endswith("\n\treturn [r, a]"), by_name[name]
    assert by_name["object_set_name_node_u"].endswith("\n\treturn [r, a.name]") and by_name["object_store_node_t"].endswith("\n\treturn [r, held]")
    assert not [name for name, code in by_name.items() if not re.search(r"\br = (?!null)|return \[r, ", code)], "cases comparing nothing"
    assert by_name["method_Array_size_u"].endswith("\n\treturn r") and by_name["get_Vector2_x_t"].endswith("\n\treturn r")
    assert "func get_Vector2_x_t(n: int, a: Vector2):" in by_name["get_Vector2_x_t"]
    assert "func object_op_eq_node_self_t(n: int, a: Node, b: RefCounted):" in by_name["object_op_eq_node_self_t"]
    assert "r = a.get_class()" in by_name["object_method_get_class_node_u"] and "r = a in b" in by_name["object_op_in_counted_Array_t"]
    assert "object_op_bool_and_null_u" in by_name and "object_method_get_class_null_t" not in by_name and "object_method_get_class_null_u" in by_name and "object_method_get_instance_id_node_u" not in by_name and "object_method_get_class_freed_u" not in by_name
    interpreted = [{"a": ("1", 100), "b": ("1", 100), "c": ("error:null", 0), "d": ("1", 100)}] * 3
    compiled = [{"a": ("1", 150), "b": ("1", 99), "c": ("error:null", 0), "d": ("error:1", 0)}] * 3
    assert verdicts(interpreted, compiled) == ([(1.5, "a")], [(0.99, "b")])
    assert differences({"a": ("1", 0), "b": ("null", 0)}, {"a": ("1", 0), "b": ("error:null", 0)}, "debug") == ["debug: b: interpreted null, compiled error:null"]
    assert differences({"b": ("null", 0)}, {"b": ("error:null", 0)}, "release") == []
    known = known_slower("# header\na 1.20  # why\n\nb 1.50\n")
    assert known == {"a": 1.2, "b": 1.5}
    assert judge([(1.3, "a"), (1.8, "b"), (1.1, "c")], known) == ([(1.8, "b"), (1.1, "c")], [(1.3, "a")])
    listed = known_slower(KNOWN_SLOWER.read_text())
    assert listed and set(listed) <= set(names), set(listed) - set(names)
    print(f"PASS self-test ({len(all_cases)} cases)")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--only", help="only the cases whose names match this glob (several, comma-separated)")
    parser.add_argument("--keep", action="store_true", help="keep the exported apps and the project (build/matrix)")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    selected = cases(json.loads(godot_version.api_file().read_text()))
    if args.only:
        selected = [case for case in selected if any(fnmatch.fnmatch(case[0], glob) for glob in args.only.split(","))]
    print(f"{len(selected)} cases")
    try:
        project = write_project(selected)
        dropped = set()
        for _ in range(20):  # The parser may stop at a script's first error.
            names = rejected(project)
            if not names:
                break
            dropped |= names
            selected = [case for case in selected if case[0] not in dropped]
            project = write_project(selected)
        else:
            raise CheckFailed("GDScript still rejects generated cases after 20 rounds")
        print(f"{len(dropped)} cases GDScript rejects, left out: {', '.join(sorted(dropped))}")
        failures = []
        debug = bench.export_apps(project, WORK / "export", OUT_NAME + "-debug", debug=True)
        failures += differences(run(debug["Interpreted"], ["--untimed"]), run(debug["Compiled"], ["--untimed"]), "debug")
        release = bench.export_apps(project, WORK / "export", OUT_NAME)
        interpreted, compiled = bench.alternate(args.runs, lambda: run(release["Interpreted"]), lambda: run(release["Compiled"]))
        failures += differences(interpreted[0], compiled[0], "release")
        slower, level = verdicts(interpreted, compiled)
        if slower:
            names = [name for _, name in slower]
            again = bench.alternate(CONFIRM_RUNS, lambda: run(release["Interpreted"], ["--only=" + ",".join(names)]),
                                    lambda: run(release["Compiled"], ["--only=" + ",".join(names)]))
            confirmed, still_level = verdicts(*again)
            slower = [(ratio, name) for ratio, name in confirmed if ratio > 1 + TOLERANCE]
            level = sorted(level + still_level + [(ratio, name) for ratio, name in confirmed if ratio <= 1 + TOLERANCE], reverse=True)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        if not args.keep:
            shutil.rmtree(EXPORTS / OUT_NAME, ignore_errors=True)
            shutil.rmtree(EXPORTS / (OUT_NAME + "-debug"), ignore_errors=True)
            shutil.rmtree(WORK, ignore_errors=True)
    known = known_slower(KNOWN_SLOWER.read_text())
    slower, tolerated = judge(slower, known)
    timed_names = {name for name, (value, _) in interpreted[0].items() if not value.startswith("error:") and not compiled[0][name][0].startswith("error:")}
    faster_now = sorted(name for name in known if name in timed_names and name not in {n for _, n in slower + tolerated})
    timed = sum(1 for name, (value, _) in interpreted[0].items() if not value.startswith("error:") and not compiled[0][name][0].startswith("error:"))
    errors = len(interpreted[0]) - timed
    print(f"{len(interpreted[0])} cases run: {timed} timed, {errors} raise an engine error (not timed)")
    for ratio, name in level:
        print(f"LEVEL {name}: compiled {ratio:.2f}x the interpreted time")
    for ratio, name in tolerated:
        print(f"KNOWN {name}: compiled {ratio:.2f}x the interpreted time (listed at {known[name]:.2f}x)")
    for name in faster_now:
        print(f"NO LONGER SLOWER {name}: take it off {KNOWN_SLOWER.relative_to(REPO)}")
    for ratio, name in slower:
        listed = f" (listed at {known[name]:.2f}x)" if name in known else ""
        print(f"SLOWER {name}: compiled {ratio:.2f}x the interpreted time{listed}")
    for line in failures:
        print(f"DIFFERS {line}")
    if slower or failures:
        print(f"FAIL {len(slower)} slower compiled, {len(failures)} results differ")
        return 1
    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
