#!/usr/bin/env python3
"""Differential fuzzing: random GDScript, interpreted and compiled, compared.

Each script is generated from a seed: random but valid code (the Godot
analyzer accepts it) that gives the same output on every run, printing
every value it assigns. The scripts run as conformance tests
(tools/conformance.py: exported games, interpreted and compiled, output,
script errors, engine errors and leaks compared), in debug, then in
release with names stripped, then in release with loops run in batches, as
on the web. Release runs only take the scripts whose debug run raised no
error but an index out of range (RELEASE_GOES_ON), since Godot's release
interpreter can crash after others (and a crash opens macOS's "quit
unexpectedly" dialog).

A script that differs is shrunk: statements, blocks, functions and parts
of expressions are taken out while the same difference remains, and the
smallest version is written to build/fuzz/failures/, ready to become a
conformance test with its fix.

The generator covers values: int and float edges (overflow, shifts,
division, conversions), bool, String and StringName, Vector2 and
Vector2i, Arrays and Dictionaries typed and untyped, typed and untyped
variables, members, helper functions, lambdas, if/elif/else, for, while
(with continue and break) and match; and objects: inner classes (members, methods, _init, static
variables and functions) used typed, untyped and by name (get(), call(),
`is`), Node2D objects, signals (emitted, connected to lambdas and to
methods, one-shot, disconnected), coroutines started and awaited, and
static variables and functions of the script; and parameters whose default
value has another type than theirs.

It also covers what the emitter optimises: loops of up to 40 passes over
typed Arrays that never leave their function and packed arrays (some
shared), indexed by arithmetic on the loop's variable that may go out of
range or past the end, sums whose order shows, packed arrays sharing their
elements, arguments their function changes, and locals given a container
only where a block runs. Typed variables are given objects of other
classes, freed ones and null (trust_function()), which a release build goes
on with. Classes extend each other, overriding methods, calling super,
with default and rest arguments, accessors and constants; 3D and 2D maths
works on typed and untyped values; and threads run both at once. The library
checks the compiler's proofs as it runs (test_targets.py, verify). A new
optimisation adds the code it takes here.

With --scripts each test is a group of scripts that use each other
(fuzz_scripts.py) instead of one script; with --resources, a small project
of scripts, resources and scenes (fuzz_resources.py). With --failing it is a
script full of operations that fail (fuzz_failing.py), and every one runs in
release, where the code goes on after them. With --lifetimes every object
prints as it is freed (fuzz_lifetimes.py). With --unloadable some scripts of
a group cannot load in an exported game (fuzz_unloadable.py).

The full regression runs a fixed set (--seed 1 --count 200), so it always
checks the same scripts, here and on 32-bit Linux; --minutes runs new seeds
until the time is up. --target runs the scripts elsewhere, as
tools/conformance.py does (tools/test_targets.py): debug runs only except on
ARM, as the scripts divide by zero, which crashes Godot's release
interpreter on x86.

Usage:
    python3 tools/fuzz.py [--seed N] [--count N] [--only I] [--no-release] [--target T] [--keep]
    python3 tools/fuzz.py --minutes 60
    python3 tools/fuzz.py --scripts|--resources|--failing|--lifetimes [any of the above]
    python3 tools/fuzz.py --print SEED I     (the script, without running it)
    python3 tools/fuzz.py --self-test
"""

import argparse
import copy
import hashlib
import json
import os
import random
import re
import shutil
import sys
import time
from collections import namedtuple
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import conformance  # noqa: E402
import fuzz_failing  # noqa: E402
import fuzz_lifetimes  # noqa: E402
import fuzz_resources  # noqa: E402
import fuzz_scripts  # noqa: E402
import fuzz_unloadable  # noqa: E402
import test_targets  # noqa: E402
from spike1_check import CheckFailed  # noqa: E402

# Every fuzz script is new, so its objects are never reused: caching them only
# fills build/scons-cache (an 8-hour run added 11 GB).
os.environ.pop("SCONS_CACHE", None)

REPO = Path(__file__).resolve().parent.parent
WORK = REPO / "build" / "fuzz"
FAILURES = WORK / "failures"
SHRINK_ROUNDS = 30
SHRINK_CANDIDATES = 200  # scripts per shrinking round: one build and one export
SCRIPTS = None  # fuzz_scripts (--scripts: groups of scripts that use each other), fuzz_resources (--resources), fuzz_failing (--failing) or fuzz_lifetimes (--lifetimes)
TARGET = "host"  # where the scripts run (--target)
# Godot, asked by a static initialiser for a script in the circle it has yet
# to compile: compiled code gives the value, as every script is there already
# (requirements.md, "a script still loading").
UNCOMPILED = re.compile(r"(Invalid access to property or key|Nonexistent function) '\w+' (on a base object of type|in base) 'GDScript'")
# The scripts divide by zero, which crashes Godot's release interpreter on x86.
RELEASE_TARGETS = ("host", "ios-simulator", "linux-arm64", "linux-arm32")
# Errors after which Godot's release interpreter goes on, the read or write
# having done nothing (docs/debugging.md, "Release builds after a runtime error").
# Not "Invalid access of index", an untyped read: it gives null, and the code
# after it may crash the interpreter.
RELEASE_GOES_ON = re.compile(r"SCRIPT ERROR: (Out of bounds [gs]et index '|Invalid assignment of index '-?\d+' \(on base: '(Array|Packed))")
# Each optimisation of the emitter and what its generated C++ holds: the fixed
# set must take every one (check_reached()), as a pass says nothing of code
# the scripts never reach.
BATCHES = {"loops in batches": r"gdnc::run_loop<"}  # The same, in the batches run.
OPTIMISATIONS = {
    "local Arrays held natively": r"NativeArray<",
    "a range loop's bounds checked once": r"range_fits\(",
    "a range loop over packed arrays": r"PackedLoop<\w+> span",
    "a range loop of maths over packed arrays": r"PackedLoop<\w+> span(?:(?!endfor)[^\n]*\n){1,14}?[^\n]*gdnc::utility::(?:abs|max|min|clamp|lerp|sqrt)",
    "a range loop over packed colours": r"PackedLoop<PackedColorArray> span",
    "a number searched for in a packed array": r"gdnc::packed_has<",
    "a value searched for in an Array": r"gdnc::array_find\(",
    "an Array's first or last element read": r"const Variant \*element = gdnc::array_element\([^\n]*, (?:0|-1)\)",
    "a float rounded to a float": r"gdnc::utility::(?:floorf|ceilf|roundf)\(",
    "a text's beginning or end compared": r"gdnc::text_has_edge\(",
    "a name's length read": r"gdnc::name_length\(",
    "a text formatted from its values": r"gdnc::format_text\([^\n]*&t\d",
    "a shared packed array copied before a loop": r"PackedLoop<\w+> span\d+\([^\n]*more \? ",
    "a shared packed array read in a loop": r"PackedLoop<\w+> span\d+\([^\n]*PackedReads",
    "a packed array indexed in a loop": r"PackedLoop<\w+> packed",
    "sums in order": r"gather = ",
    "an index wrapped to the size": r"int64_t period",
    "stores a step apart": r"uint64_t stride",
    "a loop over a packed array's elements": r"const uint8_t \*data = ",
    "an element read again": r"loaded\d+ = true",
    "a Dictionary's number added to": r"dictionary_add\(",
    "numbers joined into text": r"DecimalJoin",
    "a number formatted": r"format_decimal\(",
    "independent recurrences": r"bool all_active",
    "a script argument's class tested": r"is_native_argument\(",
    "results written in place": r"ResultSlot",
    "a variable's element written through self": r"// L\d+: self\.\w+\[[^\n]*\] = [^\n]*\n(?:(?!\s*// L)[^\n]*\n)*?[^\n]*packed_set<\w+>\(self->m",
    "a variable written through self after a call": r"is_running_self\(",
    "a class tested by its tag": r"(?:is|cast)_native\([^\n]*gdnc::ObjectClass &",
    "a plain value written by name": r"set_named\w*\([^\n]*gdnc::LocalVariant\(",
    "a list of constants made once": r"OP_IN, Variant::Type\(2\)[^\n]*\n[^\n]*array_has\([^\n]*constant_\d+\(\)",
    "an untyped number negated": r"evaluate_at\(Variant::OP_NEGATE",
    "an untyped int's bits inverted": r"evaluate_at\(Variant::OP_BIT_NEGATE",
    "a dynamic value compared with a text": r"gdnc::compare_string_literal\(",
    "a dynamic value compared with a name": r"gdnc::compare_name_literal\(",
    "a name compared with a text": r"gdnc::same_name_text\(",
    "a text's character read by index": r"// L\d+: letter = text\[[^\n]*\n(?:(?!\s*// L)[^\n]*\n)*?[^\n]*get_indexed\(",
    "an untyped variable's element changed in place": r"is_running_self\([^\n]*is_packed_array\([^\n]*is_packed_array\(",
}


# The program tree. Kept as a tree, not text, so the shrinker can take
# parts out and the result is still well formed.

class E:
    """An expression: ``form`` with a {} per kid. ``type`` is its value's
    type at run time; ``static`` whether the analyzer knows it is that
    type (untyped variables and by-name results are Variant to it);
    ``const`` whether it is made of literals only, which the analyzer
    folds, rejecting what would fail (a negative shift, a division by
    zero)."""

    def __init__(self, type_, form, kids=(), static=True, const=None):
        self.type, self.form, self.kids, self.static = type_, form, list(kids), static
        self.const = all(kid.const for kid in self.kids) if const is None else const

    def text(self):
        return self.form.format(*(kid.text() for kid in self.kids))


class S:
    """A statement: clauses of [head form, expressions, body or None]
    (if/elif/else has several). ``fixed`` ones are never taken out (a
    while loop's counter step)."""

    def __init__(self, clauses, fixed=False):
        self.clauses, self.fixed = clauses, fixed


def simple(head, *exprs, fixed=False):
    return S([[head, list(exprs), None]], fixed)


class Program:
    def __init__(self, header):
        self.header, self.members, self.funcs, self.test = header, [], [], []  # funcs: [head, body]
        self.end = []  # test()'s last lines, which the shrinker leaves alone.

    def text(self):
        out = [self.header]
        out += [line for member in self.members for line in lines([member], "")]
        for head, body in self.funcs:
            out += ["", "", head, *lines(body, "\t")]
        out += ["", "", "func test():", *lines(self.test, "\t"), *("\t" + line for line in self.end)]
        return "\n".join(out) + "\n"


def nested(stmts):
    """Statements whose heads are source lines, indented by tabs, as the tree
    they are: a line's deeper lines are its body."""
    out = []
    while stmts:
        stmt = stmts.pop(0)
        body = []
        while stmts and stmts[0].clauses[0][0].startswith("\t"):
            body.append(stmts.pop(0))
        for inner in body:
            inner.clauses[0][0] = inner.clauses[0][0][1:]
        clause = [stmt.clauses[0][0], [], nested(body) if body else None]
        if clause[0] == "else:":
            out[-1].clauses.append(clause)
        else:
            out.append(S([clause], fixed=clause[0].startswith("\t") or " += step" in clause[0]))
    return out


def lines(stmts, indent):
    """The statements' source lines. A match's patterns are clauses whose
    head starts with a tab (one level in from `match`), so their bodies go
    two levels in."""
    if not stmts:
        yield indent + "pass"
    for stmt in stmts:
        for head, exprs, body in stmt.clauses:
            yield indent + head.format(*(expr.text() for expr in exprs))
            if body is not None:
                yield from lines(body, indent + "\t" * (1 + head.startswith("\t")))


INT_LITERALS = ["0", "1", "-1", "2", "3", "7", "10", "255", "-128", "2147483647", "-2147483648", "4294967296",
                "9223372036854775807", "(-9223372036854775807 - 1)", "-9223372036854775807"]
FLOAT_LITERALS = ["0.0", "-0.0", "0.5", "1.5", "-2.25", "0.1", "1e10", "1e300", "-1e-300", "3.14159", "100.0", "INF", "-INF", "NAN"]
STRING_LITERALS = ['""', '"a"', '"ab"', '"Hello"', '"ünï"', '"12"', '"-3"', '"  x "', '"a,b,c"', '"1.5"']
KEYS = ['"a"', '"b"', '"c"', '"ab"']
SCALARS = ["int", "float", "bool", "String"]
TYPES = SCALARS + ["StringName", "Vector2i", "Vector2", "Array", "Array[int]", "Dictionary", "Dictionary[String, int]"]
ARRAYS = ("Array", "Array[int]")
DICTS = ("Dictionary", "Dictionary[String, int]")
SIMPLE_LITERAL = {"int": "1", "float": "1.0", "bool": "true", "String": '"a"', "StringName": '&"a"',
                  "Vector2i": "Vector2i(1, 2)", "Vector2": "Vector2(1.5, 2.0)", "Array": "[1]", "Array[int]": "[1]",
                  "Dictionary": '{{"a": 1}}', "Dictionary[String, int]": '{{"a": 1}}'}  # format strings: {{ is {


# Default values of another type than their parameter's, which GDScript converts.
CONVERTED = [("PackedInt32Array", "[1, {}]"), ("PackedFloat64Array", "[0.5, {}]"), ("PackedStringArray", '["a", "b{}"]'), ("PackedVector2Array", "[Vector2({}, 1)]"),
             ("Array", "PackedInt32Array([{}, 2])"), ("StringName", '"a{}"'), ("String", '&"a{}"'), ("NodePath", '"a/b{}"'), ("float", "{}"), ("int", "{}.0"),
             ("bool", "{}"), ("Vector2", "Vector2i({}, 2)"), ("Vector2i", "Vector2({}.5, 2)")]


class Var:
    def __init__(self, name, type_, typed, signature=None, static=False):
        self.name, self.type, self.typed, self.signature, self.static = name, type_, typed, signature, static


# A function: ``type`` is its return type, ``typed`` whether it is declared.
Func = namedtuple("Func", "name params type typed static")


class Klass:
    """An inner class: members ({name: Var}, the first not static), methods
    (Func) and _init's parameters. Its name is the type of its objects."""

    def __init__(self, name):
        self.name, self.members, self.methods, self.init = name, {}, [], []


class Generator:
    def __init__(self, seed, index):
        self.more = []  # Functions the made ones call.
        self.more_classes = []  # Classes they use.
        self.rng = random.Random(f"{seed}-{index}")
        self.count = 0
        # What the code being generated may call: inside a static function
        # only static ones, inside an inner class only its own.
        self.helpers = []  # Func
        self.classes = []  # Klass
        self.signals = []  # (name, [argument types])
        self.coroutines = []  # Func whose first parameter is `wait: bool`
        self.in_test = False  # signals are emitted and coroutines started from test() only

    def klass(self, type_):
        return next((klass for klass in self.classes if klass.name == type_), None)

    def name(self, prefix):
        self.count += 1
        return f"{prefix}{self.count}"

    # Expressions.

    def pick(self, scope, type_, assignable=False):
        found = [var for frame in scope for var in frame.values() if var.type == type_ and not (assignable and var.name.startswith(("i", "e")))]
        return self.rng.choice(found) if found else None

    def literal(self, type_):
        rng = self.rng
        if type_ == "int":
            return E("int", rng.choice(INT_LITERALS) if rng.random() < 0.6 else str(rng.randint(-1000, 1000)))
        if type_ == "float":
            return E("float", rng.choice(FLOAT_LITERALS) if rng.random() < 0.6 else repr(round(rng.uniform(-100, 100), rng.randint(0, 4))))
        if type_ == "bool":
            return E("bool", rng.choice(["true", "false"]))
        if type_ == "String":
            return E("String", rng.choice(STRING_LITERALS))
        if type_ == "StringName":
            return E("StringName", "&" + rng.choice(STRING_LITERALS[1:5]))
        return E(type_, SIMPLE_LITERAL[type_])

    def container_literal(self, type_, scope, depth):
        count = self.rng.randint(0, 4)
        if type_ in ARRAYS:
            kids = [self.expr(scope, "int", depth) for _ in range(count)]
            return E(type_, "[" + ", ".join(["{}"] * count) + "]", kids, all(kid.static for kid in kids))
        keys = self.rng.sample(KEYS, min(count, len(KEYS)))
        kids = [self.expr(scope, "int", depth) for _ in keys]
        return E(type_, "{{" + ", ".join(f"{key}: {{}}" for key in keys) + "}}", kids, all(kid.static for kid in kids))

    def leaf(self, scope, type_):
        var = self.pick(scope, type_)
        if var and self.rng.random() < 0.7:
            return E(type_, var.name, static=var.typed, const=False)
        if type_ in ARRAYS or type_ in DICTS:
            return self.container_literal(type_, scope, 0)
        if self.klass(type_):
            return self.new_object(scope, self.klass(type_), 0)
        return self.literal(type_)

    def new_object(self, scope, klass, depth):
        kids = [self.expr(scope, param.type, depth) for param in klass.init]
        return E(klass.name, klass.name + ".new(" + ", ".join(["{}"] * len(kids)) + ")", kids, const=False)

    def object_read(self, scope, type_, depth):
        """A member read or method call of an inner class, through an
        object or the class (static), or by name (Variant to the analyzer)."""
        rng = self.rng
        if type_ == "bool" and rng.random() < 0.2:
            klass = rng.choice(self.classes)
            return E("bool", "({} is " + klass.name + ")", [self.leaf(scope, klass.name)], const=False)
        items = [(klass, item) for klass in self.classes for item in (*klass.members.values(), *klass.methods) if item.type == type_]
        if not items:
            return None
        klass, item = rng.choice(items)
        method = isinstance(item, Func)
        kids = [self.expr(scope, param.type, depth) for param in item.params] if method else []
        args = f"({', '.join(['{}'] * len(kids))})" if method else ""
        if item.static:
            return E(type_, f"{klass.name}.{item.name}{args}", kids, item.typed, const=False)
        target = self.leaf(scope, klass.name)
        if rng.random() < 0.2:
            form = f'{{}}.call("{item.name}"' + "".join(", {}" for _ in kids) + ")" if method else f'{{}}.get("{item.name}")'
            return E(type_, form, [target, *kids], False, const=False)
        return E(type_, f"{{}}.{item.name}{args}", [target, *kids], target.static and item.typed, const=False)

    def nonzero(self):
        return E("int", self.rng.choice(["1", "-1", "2", "3", "7", "-7", "16", "255", "4294967296", "(-9223372036854775807 - 1)"]))

    def expr(self, scope, type_, depth=3):
        if depth <= 0 or type_ not in TYPES or self.rng.random() < 0.25:
            return self.leaf(scope, type_)
        for _ in range(10):
            built = self.composite(scope, type_, depth - 1)
            if built is not None:
                return built
        return self.leaf(scope, type_)

    def composite(self, scope, type_, depth):
        rng = self.rng

        def op(form, *types, static=None):
            kids = [self.expr(scope, t, depth) if isinstance(t, str) else t() for t in types]
            return E(type_, form, kids, all(kid.static for kid in kids) if static is None else static)

        def element(container):
            # A guarded read: posmod() keeps the index in range.
            base = self.expr(scope, container, depth)
            index = self.expr(scope, "int", depth)
            static = base.static and container == "Array[int]"
            return E("int", "({0}[posmod({1}, {0}.size())] if not {0}.is_empty() else 0)", [base, index], static) if base.form.isidentifier() else None

        if type_ in SCALARS and self.classes and rng.random() < 0.1:
            built = self.object_read(scope, type_, depth)
            if built is not None:
                return built
        if type_ == "int":
            choice = rng.randrange(30)
            if choice < 6:
                return op("({} " + rng.choice(["+", "-", "*", "&", "|", "^"]) + " {})", "int", "int")
            if choice < 8:
                return op("({} " + rng.choice(["/", "%"]) + " {})", "int", self.nonzero)
            if choice == 8 and rng.random() < 0.3:
                built = op("({} " + rng.choice(["/", "%"]) + " {})", "int", "int")  # may divide by zero: a runtime error
                if built.const:
                    built.kids[1] = self.nonzero()
                return built
            if choice < 11:
                count = rng.choice([lambda: E("int", str(rng.randint(0, 70))), lambda: op("({} & 63)", "int"), lambda: self.expr(scope, "int", depth)])
                built = op("({} " + rng.choice(["<<", ">>"]) + " {})", "int", count)
                if built.const:  # folded by the analyzer, which rejects negative operands
                    built.kids = [E("int", str(rng.randint(0, 1000))), E("int", str(rng.randint(0, 63)))]
                return built
            if choice == 11:
                return op(rng.choice(["(-({}))", "(~({}))", "absi({})", "signi({})"]), "int")
            if choice == 12:
                return op(rng.choice(["mini({}, {})", "maxi({}, {})"]), "int", "int")
            if choice == 13:
                return op(rng.choice(["clampi({}, {}, {})", "wrapi({}, {}, {})"]), "int", "int", "int")
            if choice == 14:
                return op("posmod({}, {})", "int", self.nonzero)
            if choice < 17:
                return op(rng.choice(["int({})", "floori({})", "ceili({})", "roundi({})"]), "float")
            if choice == 17:
                return op(rng.choice(["{}.length()", "{}.to_int()", "len({})", '{}.count("a")']), "String")
            if choice == 18:
                container = rng.choice(ARRAYS + DICTS)
                return op("{}.size()", container)
            if choice == 19:
                return element(rng.choice(ARRAYS))
            if choice == 20:
                return op("{}.get(" + rng.choice(KEYS) + ", {})", rng.choice(DICTS), "int", static=False)
            if choice == 21:
                return op(rng.choice(["{}.x", "{}.y"]), "Vector2i")
            if choice == 22:
                return op("({} if {} else {})", "int", "bool", "int")
            if choice == 23:
                return op("int({})", "bool")
            if choice == 24:
                return self.call_helper(scope, "int", depth)
            if choice == 25:
                lambdas = [var for frame in scope for var in frame.values() if var.signature]
                if lambdas:
                    return E("int", "{}.call({})", [E("Callable", rng.choice(lambdas).name, const=False), self.expr(scope, "int", depth)], False)
                return None
            if choice == 26:
                if rng.random() < 0.4:
                    return op("[0, 1, 2].find({} & 3)", "int")  # Found at every place, or not.
                if rng.random() < 0.3:
                    return op(rng.choice(["int(({} + [{}]).front())", "int(({} + [{}]).back())"]), "Array[int]", "int")
                return op(rng.choice(["{}.find({})", "{}.count({})"]), rng.choice(ARRAYS), "int")
            return op(rng.choice(["({} + {})", "({} * {})", "({} - {})"]), "int", "int")
        if type_ == "float":
            choice = rng.randrange(16)
            if choice < 4:
                return op("({} " + rng.choice(["+", "-", "*", "/"]) + " {})", "float", "float")
            if choice == 4:
                return op("({} " + rng.choice(["+", "-", "*", "/"]) + " {})", *rng.sample(["float", "int"], 2))
            if choice == 5:
                return op("float({})", "int")
            if choice == 6:
                return op(rng.choice(["absf({})", "signf({})", "floorf({})", "ceilf({})", "roundf({})", "(-({}))", "sqrt(absf({}))", "sin({})", "cos({})"]), "float")
            if choice == 7:
                return op(rng.choice(["minf({}, {})", "maxf({}, {})", "fmod({}, {})", "fposmod({}, {})", "snappedf({}, {})", "pow({}, {})"]), "float", "float")
            if choice == 8:
                return op(rng.choice(["clampf({}, {}, {})", "lerpf({}, {}, {})"]), "float", "float", "float")
            if choice == 9:
                return op(rng.choice(["{}.x", "{}.y", "{}.length()"]), "Vector2")
            if choice == 10:
                return op("{}.to_float()", "String")
            if choice == 11:
                return op("({} if {} else {})", "float", "bool", "float")
            if choice == 12:
                return self.call_helper(scope, "float", depth)
            return op("({} " + rng.choice(["+", "*"]) + " {})", "float", "float")
        if type_ == "bool":
            choice = rng.randrange(14)
            if choice < 3:
                return op("({} " + rng.choice(["<", "<=", ">", ">=", "==", "!="]) + " {})", "int", "int")
            if choice == 3:
                return op("({} " + rng.choice(["<", "==", "!="]) + " {})", "float", "float")
            if choice == 4:
                return op("({} " + rng.choice(["<", "==", "!="]) + " {})", "String", "String")
            if choice == 5:
                return op("(not {})", "bool")
            if choice == 6:
                return op("({} " + rng.choice(["and", "or"]) + " {})", "bool", "bool")
            if choice == 7:
                if rng.random() < 0.5:
                    return op("{}.has({})", rng.choice(ARRAYS), "int")
                return op("({} in {})", "int", rng.choice(ARRAYS))
            if choice == 8:
                return op(rng.choice(["(" + rng.choice(KEYS) + " in {})", "{}.has(" + rng.choice(KEYS) + ")"]), rng.choice(DICTS))
            if choice == 9:
                if rng.random() < 0.5:
                    edge = lambda: E("String", rng.choice(STRING_LITERALS))
                    return op("{}." + rng.choice(["begins_with", "ends_with"]) + "({})", rng.choice(["String", "StringName"]), rng.choice([edge, "String"]))
                return op("{}.is_empty()", rng.choice(["String", "StringName", *ARRAYS, *DICTS]))
            if choice == 10:
                return op(rng.choice(["is_equal_approx({}, {})", "is_nan({} + {})"]), "float", "float")
            if choice == 11:
                compared = rng.choice(["StringName", "Vector2i", "Vector2"])
                return op(rng.choice(["({} == {})", "({} != {})"]), compared, compared)
            if choice == 12:
                return op("bool({})", "int")
            return self.call_helper(scope, "bool", depth)
        if type_ == "String":
            choice = rng.randrange(14)
            if choice < 2:
                return op("({} + {})", "String", lambda: self.literal("String"))
            if choice < 4:
                return op("str({})", rng.choice([*SCALARS, "Vector2i", "Vector2", *ARRAYS, *DICTS, "StringName"]))
            if choice == 4:
                return op(rng.choice(["{}.left({})", "{}.right({})"]), "String", lambda: E("int", str(rng.randint(-3, 6))))
            if choice == 5:
                return op(rng.choice(["{}.to_upper()", "{}.to_lower()", "{}.strip_edges()", "{}.reverse()", "{}.capitalize()"]), "String")
            if choice == 6:
                return op("{}.repeat(({} & 3))", lambda: self.literal("String"), "int")
            if choice == 7:
                return op("{}.replace(" + rng.choice(STRING_LITERALS[1:]) + ", " + rng.choice(STRING_LITERALS) + ")", "String")
            if choice == 8:
                return op(rng.choice(["String.num_int64({})", "str({})"]), "int")
            if choice == 9:
                return op("String.num({})", "float")
            if choice == 10:
                return op('("%d|%s" % [{}, {}])', "int", "String")
            if choice == 11:
                return op("{}.get_slice(\",\", " + str(rng.randint(0, 3)) + ")", "String")
            if choice == 12:
                return op("String({})", "StringName")
            return self.call_helper(scope, "String", depth)
        if type_ == "StringName":
            return op("StringName({})", "String")
        if type_ == "Vector2i":
            choice = rng.randrange(5)
            if choice == 0:
                return op("Vector2i({}, {})", "int", "int")
            if choice == 1:
                return op("({} " + rng.choice(["+", "-"]) + " {})", "Vector2i", "Vector2i")
            if choice == 2:
                return op("({} * {})", "Vector2i", "int")
            if choice == 3:
                return op(rng.choice(["{}.abs()", "{}.sign()"]), "Vector2i")
            return op("Vector2i({})", "Vector2")
        if type_ == "Vector2":
            choice = rng.randrange(5)
            if choice == 0:
                return op("Vector2({}, {})", "float", "float")
            if choice == 1:
                return op("({} " + rng.choice(["+", "-"]) + " {})", "Vector2", "Vector2")
            if choice == 2:
                return op("({} * {})", "Vector2", "float")
            if choice == 3:
                return op(rng.choice(["{}.abs()", "{}.normalized()", "{}.rotated(0.5)"]), "Vector2")
            return op("Vector2({})", "Vector2i")
        if type_ == "Array":
            choice = rng.randrange(3)
            if choice == 0:
                return self.container_literal(type_, scope, depth)
            if choice == 1:
                return op("({} + {})", "Array", "Array")
            return op(rng.choice(["{}.duplicate()", "{}.slice(1)"]), "Array")
        if type_ == "Dictionary":
            return op("{}.duplicate()", "Dictionary") if rng.random() < 0.3 else self.container_literal(type_, scope, depth)
        return self.container_literal(type_, scope, depth)

    def call_helper(self, scope, type_, depth):
        found = [helper for helper in self.helpers if helper.type == type_]
        if not found:
            return None
        helper = self.rng.choice(found)
        kids = [self.expr(scope, param.type, depth) for param in helper.params]
        return E(type_, helper.name + "(" + ", ".join(["{}"] * len(kids)) + ")", kids, helper.typed, const=False)

    # Statements.

    def declare(self, scope, type_=None):
        rng = self.rng
        type_ = type_ or rng.choice(TYPES)
        name = self.name("v")
        if type_ in ("Array[int]", "Dictionary[String, int]"):
            value, typed = self.container_literal(type_, scope, 2), True
            head = f"var {name}: {type_} = {{}}"
        else:
            value = self.expr(scope, type_)
            style = rng.choice(["typed", "inferred", "untyped"])
            if style == "inferred" and not value.static:
                style = "typed"
            typed = style != "untyped"
            head = f"var {name}: {type_} = {{}}" if style == "typed" else f"var {name} := {{}}" if style == "inferred" else f"var {name} = {{}}"
        klass = self.klass(type_)
        shown = f"{name}.{next(iter(klass.members))}" if klass else name  # an object prints its id, which differs
        stmts = [simple(head, value), simple(f"print({shown})")]
        scope[-1][name] = Var(name, type_, typed)
        return stmts

    def object_statement(self, scope):
        rng = self.rng
        klass = rng.choice(self.classes)
        var = self.pick(scope, klass.name)
        if var is None or rng.random() < 0.3:
            return self.declare(scope, klass.name)
        member = rng.choice(list(klass.members.values()))
        target = f"{klass.name if member.static else var.name}.{member.name}"
        value = self.expr(scope, member.type)
        if not member.static and rng.random() < 0.2:
            return [simple(f'{var.name}.set("{member.name}", {{}})', value), simple(f"print({target})")]
        op = "+=" if member.type in ("int", "float", "String") and rng.random() < 0.3 else "="
        return [simple(f"{target} {op} {{}}", value), simple(f"print({target})")]

    def signal_statement(self, scope):
        rng = self.rng
        name, types = rng.choice(self.signals)
        choice = rng.randrange(6)
        if choice < 3:
            return [simple(f"{name}.emit(" + ", ".join(["{}"] * len(types)) + ")", *(self.expr(scope, type_) for type_ in types))]
        if choice == 3:
            params = {self.name("x"): type_ for type_ in types}
            inner = scope + [{param: Var(param, type_, True) for param, type_ in params.items()}]
            signature = ", ".join(f"{param}: {type_}" for param, type_ in params.items())
            flags = ", CONNECT_ONE_SHOT" if rng.random() < 0.3 else ""
            return [simple(f'{name}.connect(func({signature}): print("{name} ", {{}}){flags})', self.expr(inner, rng.choice(SCALARS), 2))]
        if choice == 4:
            return [S([[f"if not {name}.is_connected(on_{name}):", [], [simple(f"{name}.connect(on_{name})")]]])]
        return [S([[f"if {name}.is_connected(on_{name}):", [], [simple(f"{name}.disconnect(on_{name})")]]])]

    def coroutine_statement(self, scope):
        """A coroutine started (it waits for a signal) or awaited (it does
        not wait: test() would stop there), or a plain function awaited."""
        rng = self.rng
        choice = rng.randrange(4)
        func = rng.choice(self.helpers if choice == 3 and self.helpers else self.coroutines)
        kids = [self.expr(scope, param.type) for param in func.params]
        if func in self.coroutines:
            kids[0] = E("bool", "true" if choice < 2 else "false")
        call = f"{func.name}(" + ", ".join(["{}"] * len(kids)) + ")"
        if choice < 2:
            return [simple(call if choice == 0 else call.replace("(", ".call(", 1), *kids)]
        name = self.name("a")
        typed = func.typed and rng.random() < 0.5
        scope[-1][name] = Var(name, func.type, typed)
        return [simple(f"var {name}{': ' + func.type if typed else ''} = await {call}", *kids), simple(f"print({name})")]

    def node_statement(self, scope):
        name = self.name("n")
        return [simple(f"var {name}{': Node2D' if self.rng.random() < 0.6 else ''} = Node2D.new()"),
                simple(f"{name}.name = {{}}", self.expr(scope, "String")),
                simple(f"{name}.position {self.rng.choice(['=', '+='])} {{}}", self.expr(scope, "Vector2")),
                simple(f'{name}.set_meta("k", {{}})', self.expr(scope, "int")),
                simple(f"{name}.add_child(Node.new())"),
                simple(f'print({name}.name, " ", {name}.position, " ", {name}.get_meta("k"), " ", {name}.get_child_count())'),
                simple(f"{name}.free()", fixed=True)]

    def statement(self, scope, depth, frozen):
        rng = self.rng
        choice = rng.randrange(29)
        if choice < 5 or not any(scope[-1]):
            return self.declare(scope)
        if choice < 9:
            type_ = rng.choice(SCALARS + ["Vector2i", "Vector2", "StringName"])
            var = self.pick(scope, type_, assignable=True)
            if var is None:
                return self.declare(scope, type_)
            if type_ in ("int", "float") and rng.random() < 0.5:
                head = f"{var.name} {rng.choice(['+=', '-=', '*='])} {{}}"
            elif type_ == "String" and rng.random() < 0.5:
                return [simple(f"{var.name} += {{}}", self.leaf(scope, "String")), simple(f"print({var.name})")]
            else:
                head = f"{var.name} = {{}}"
            return [simple(head, self.expr(scope, type_)), simple(f"print({var.name})")]
        if choice == 9:
            var = self.pick(scope, "int")
            if var and rng.random() < 0.4:  # Exact halves, which random floats never hit: -2.5 or 0.5.
                return [simple(f"print(roundf(({var.name} & 1) * 3 - 2.5))")]
            return [simple("print({})", self.expr(scope, rng.choice(TYPES)))]
        if choice == 10:
            container = rng.choice(ARRAYS)
            var = self.pick(scope, container)
            if var is None or var.name in frozen:
                return self.declare(scope, container)
            action = rng.randrange(4)
            if action == 0:
                return [simple(f"{var.name}.append({{}})", self.expr(scope, "int")), simple(f"print({var.name})")]
            if action == 1:
                return [S([[f"if not {var.name}.is_empty():", [], [simple(f"{var.name}[posmod({{}}, {var.name}.size())] = {{}}", self.expr(scope, "int"), self.expr(scope, "int"))]]]),
                        simple(f"print({var.name})")]
            if action == 2:
                return [simple(f"{var.name}.{rng.choice(['sort()', 'reverse()', 'clear()'])}"), simple(f"print({var.name})")]
            return [simple(f"print({var.name}.pop_back())"), simple(f"print({var.name})")]
        if choice == 11:
            container = rng.choice(DICTS)
            var = self.pick(scope, container)
            if var is None or var.name in frozen:
                return self.declare(scope, container)
            if rng.random() < 0.7:
                return [simple(f"{var.name}[{rng.choice(KEYS)}] = {{}}", self.expr(scope, "int")), simple(f"print({var.name})")]
            return [simple(f"{var.name}.erase({rng.choice(KEYS)})"), simple(f"print({var.name})")]
        if choice in (19, 20) and self.classes:
            return self.object_statement(scope)
        if 21 <= choice <= 24 and self.in_test and self.signals:
            return self.signal_statement(scope)
        if choice in (25, 26) and self.in_test and self.coroutines:
            return self.coroutine_statement(scope)
        if choice == 27:
            return self.node_statement(scope)
        if depth <= 0:
            return [simple("print({})", self.expr(scope, rng.choice(SCALARS)))]
        if choice == 12:
            clauses = [["if {}:", [self.expr(scope, "bool")], self.block(scope, depth - 1, frozen)]]
            for _ in range(rng.randint(0, 2)):
                clauses.append(["elif {}:", [self.expr(scope, "bool")], self.block(scope, depth - 1, frozen)])
            if rng.random() < 0.5:
                clauses.append(["else:", [], self.block(scope, depth - 1, frozen)])
            return [S(clauses)]
        if choice == 13:
            loop = self.name("i")
            head = f"for {loop} in range({rng.randint(0, 4)}):" if rng.random() < 0.6 else f"for {loop} in ({{}} & 3):"
            exprs = [] if "{}" not in head else [self.expr(scope, "int")]
            locals_ = {loop: Var(loop, "int", not exprs or exprs[0].static)}  # `for i in v & 3`: Variant if v is
            body = self.jump(scope + [locals_], self.block(scope, depth - 1, frozen, locals_))
            return [S([[head, exprs, body]])]
        if choice == 14:
            container = rng.choice(ARRAYS)
            var = self.pick(scope, container)
            if var is None:
                return self.declare(scope, container)
            loop = self.name("e")
            locals_ = {loop: Var(loop, "int", container == "Array[int]")}
            body = self.jump(scope + [locals_], self.block(scope, depth - 1, frozen | {var.name}, locals_))
            return [S([[f"for {loop} in {var.name}:", [], body]])]
        if choice == 15:
            counter = self.name("w")
            body = [simple(f"{counter} += 1", fixed=True), *self.jump(scope, self.block(scope, depth - 1, frozen))]
            return [simple(f"var {counter} := 0"), S([[f"while {counter} < {rng.randint(1, 3)}:", [], body]])]
        if choice == 16:
            clauses = [["match {}:", [self.expr(scope, "int")], None]]
            patterns = rng.sample(["0", "1", "-1", "2", "7", "255"], rng.randint(1, 3))
            for pattern in patterns:
                clauses.append(["\t" + pattern + ":", [], self.block(scope, depth - 1, frozen)])
            if rng.random() < 0.6:
                clauses.append(["\t_:", [], self.block(scope, depth - 1, frozen)])
            return [S(clauses)]
        if choice == 17:
            name = self.name("f")
            param = self.name("x")
            body = self.expr(scope + [{param: Var(param, "int", True)}], "int", 2)
            scope[-1][name] = Var(name, "Callable", True, signature=("int", "int"))
            return [simple(f"var {name} := func({param}: int) -> int: return {{}}", body)]
        if choice == 18:
            type_ = rng.choice(SCALARS)
            call = self.call_helper(scope, type_, 2)
            return [simple("print({})", call)] if call else self.declare(scope, type_)
        return [simple("prints({}, {})", self.expr(scope, rng.choice(TYPES)), self.expr(scope, rng.choice(TYPES)))]

    def jump(self, scope, body):
        """The loop body, sometimes with an `if ...: continue` or `break`
        somewhere in it (a for loop's continue is a C++ goto, which may not
        jump past a declaration)."""
        if self.rng.random() < 0.5:
            word = self.rng.choice(["continue", "continue", "break"])
            body.insert(self.rng.randint(0, len(body)), S([["if {}:", [self.expr(scope, "bool")], [simple(word)]]]))
        return body

    def block(self, scope, depth, frozen, locals_=None):
        inner = scope + [dict(locals_ or {})]
        body = []
        for _ in range(self.rng.randint(1, 4)):
            body += self.statement(inner, depth, frozen)
        return body

    def function(self, members, static, returns, wait=False):
        """(head, body, Func) of a function over ``members`` (a scope frame).
        With ``wait`` it is a coroutine: it awaits signals when its first
        parameter, wait, is true."""
        rng = self.rng
        name = self.name("c" if wait else "h")
        params = [Var(self.name("p"), rng.choice(SCALARS), rng.random() < 0.7) for _ in range(rng.randint(0, 3))]
        typed = rng.random() < 0.7
        # Never passed by a caller, so each call works them out.
        left_out = [(Var(self.name("p"), type_, True), value.format(rng.randint(0, 9))) for type_, value in rng.sample(CONVERTED, rng.randint(1, 2) if rng.random() < 0.3 else 0)]
        scope = [members, {param.name: param for param in params + [param for param, _ in left_out]}]  # not `wait`: assigning it would hang test()
        body = [simple(f"print(type_string(typeof({param.name})), {param.name})") for param, _ in left_out] + self.block(scope, 1, frozenset())
        if wait:
            body += [S([["if wait:", [], self.awaits()]]), *self.block(scope, 1, frozenset())]
        body.append(S([["return {}", [self.expr(scope, returns)], None]], fixed=True))
        params = [Var("wait", "bool", True)] * wait + params
        signature = ", ".join([param.name + (": " + param.type if param.typed else "") for param in params] + [f"{param.name}: {param.type} = {value}" for param, value in left_out])
        head = f"{'static ' * static}func {name}({signature})" + (f" -> {returns}:" if typed else ":")
        return head, body, Func(name, params, returns, typed, static)

    def awaits(self):
        stmts = []
        for _ in range(self.rng.randint(1, 2)):
            name, types = self.rng.choice(self.signals)
            if types:
                got = self.name("a")
                stmts += [simple(f"var {got} = await {name}"), simple(f"print({got})")]
            else:
                stmts += [simple(f"await {name}"), simple(f'print("resumed after {name}")')]
        return stmts

    def helper(self, members, static, returns, wait=False):
        """A function that may call the helpers before it (static ones only
        if it is static), added to them."""
        visible = self.helpers
        if static:
            self.helpers = [helper for helper in visible if helper.static]
        head, body, func = self.function(members, static, returns, wait)
        self.helpers = visible + [func] * (not wait)
        return head, body, func

    def inner_class(self):
        rng = self.rng
        klass = Klass(self.name("K"))
        body = []
        for i in range(rng.randint(1, 3)):
            type_, name, typed, static = rng.choice(SCALARS), self.name("m"), rng.random() < 0.7, i > 0 and rng.random() < 0.3
            body.append(simple(f"{'static ' * static}var {name}{': ' + type_ if typed else ''} = {{}}", self.literal(type_)))
            klass.members[name] = Var(name, type_, typed, static=static)
        statics = {name: var for name, var in klass.members.items() if var.static}
        outer = self.helpers, self.classes
        self.helpers, self.classes = [], []
        for _ in range(rng.randint(1, 3)):
            static = rng.random() < 0.3
            head, method, func = self.helper(statics if static else klass.members, static, rng.choice(SCALARS))
            body.append(S([[head, [], method]]))
            klass.methods.append(func)
        if rng.random() < 0.5:
            klass.init = [Var(self.name("p"), rng.choice(SCALARS), True)]
            scope = [klass.members, {param.name: param for param in klass.init}]
            body.append(S([[f"func _init({klass.init[0].name}: {klass.init[0].type}):", [], self.block(scope, 1, frozenset())]]))
        self.helpers, self.classes = outer
        self.classes.append(klass)
        return S([[f"class {klass.name}:", [], body]])

    # Loops as the emitter's optimisations take them: enough passes for the
    # vectorised code, no print() of an array (which would keep it from being
    # held natively), and indexes that are not kept in range.

    def hot_index(self, i, risky):
        """An index made from the loop's variable: in range or counted from
        the end for the sizes hot_function() gives, unless ``risky``. An error
        ends the function, hiding the rest of it, so of a risky function's
        indexes most are the variable itself."""
        rng = self.rng
        if risky and rng.random() < 0.7:
            return E("int", i, const=False)
        forms = [i, i, i, f"{i} + 1", f"1 + {i}", f"{i} + off", f"off + {i}", f"{i} + {i}", f"{i} - {i}", f"{i} * 2", f"-{i}", f"{i} - off"]
        if risky:
            forms += [f"{i} - 5", f"{i} * 3", f"{i} + {i} + {i}", f"{i} + 40", f"-{i} - 3"]
        return E("int", rng.choice(forms), const=False)

    def hot_value(self, type_, i, arrays, risky, depth=2):
        """An int or float expression over the loop's variable, the
        accumulators and the arrays' elements."""
        rng = self.rng
        if type_ == "bool":
            kind = rng.choice(["int", "float"])
            return E("bool", "({} " + rng.choice(["<", ">", "<=", ">=", "==", "!="]) + " {})", [self.hot_value(kind, i, arrays, risky, 1) for _ in range(2)], const=False)
        if type_ == "Vector2":
            return E("Vector2", "Vector2({}, {})", [self.hot_value("float", i, arrays, risky, 1) for _ in range(2)], const=False)
        if depth > 0 and rng.random() < 0.6:
            operators = ["+", "-", "*"] + (["&", "|", "^"] if type_ == "int" else [])
            return E(type_, "({} " + rng.choice(operators) + " {})", [self.hot_value(type_, i, arrays, risky, depth - 1) for _ in range(2)], const=False)
        elements = [name for name, element in arrays.items() if element == type_]
        if elements and rng.random() < 0.6:
            return E(type_, rng.choice(elements) + "[{}]", [self.hot_index(i, risky)], const=False)
        if type_ == "int":
            return E("int", rng.choice([i, i, "n", "off", "3", "7", "-2", "total"]), const=False)
        return E("float", rng.choice(["0.5", "1.1", "-0.25", "sum", "x", f"float({i})"]), const=False)

    def hot_statement(self, i, arrays, risky, depth):
        rng = self.rng
        choice = rng.randrange(12)
        if choice < 4:
            name, element = rng.choice(list(arrays.items()))
            return [simple(name + "[{}] = {}", self.hot_index(i, risky), self.hot_value(element, i, arrays, risky))]
        if choice < 6:
            return [simple(f"total {rng.choice(['+=', '-=', '^='])} {{}}", self.hot_value("int", i, arrays, risky))]
        if choice < 8:
            return [simple("sum += {}", self.hot_value("float", i, arrays, risky))]
        if choice == 8:
            return [simple("x = {}", self.hot_value("float", i, arrays, risky))]
        if depth <= 0:
            return [simple("counts[total & 3] = counts.get(total & 3, 0) + 1")]
        if choice == 9:
            clauses = [["if {}:", [self.hot_value("bool", i, arrays, risky)], self.hot_statement(i, arrays, risky, depth - 1)]]
            if rng.random() < 0.4:
                clauses.append(["else:", [], self.hot_statement(i, arrays, risky, depth - 1)])
            return [S(clauses)]
        if choice == 10:
            word = rng.choice(["continue", "break"])
            return [S([["if {}:", [self.hot_value("bool", i, arrays, risky)], [simple(word)]]])]
        # A recurrence per pass, as a fractal's.
        steps, y = self.name("k"), self.name("y")
        return [simple(f"var {steps} := 0"), simple(f"var {y} := float({i}) * 0.1"),
                S([[f"while {steps} < {rng.randint(1, 20)} and {y} < {rng.choice(['4.0', '50.0'])}:", [],
                    [simple(f"{y} = {y} * {y} + {rng.choice(['0.3', '1.1', 'x * 0.01'])}"), simple(f"{steps} += 1", fixed=True)]]]),
                simple(f"total += {steps}")]

    def hot_function(self, risky):
        """(function, the statements calling it)."""
        rng = self.rng
        name = self.name("hot")
        passes = rng.choice([0, 1, 7, 8, 9, 16, 23, 40])
        size = passes + rng.choice([0, 0, 1, 2, passes // 2]) if risky else 4 * passes + 12
        types = {"Array[int]": "int", "Array[float]": "float", "PackedByteArray": "int", "PackedInt32Array": "int", "PackedInt64Array": "int",
                 "PackedFloat32Array": "float", "PackedFloat64Array": "float", "PackedVector2Array": "Vector2"}
        arrays, body = {}, []
        for _ in range(rng.randint(1, 3)):
            type_, array = rng.choice(list(types) + ["Array[int]", "Array[float]"] * 2), self.name("v")
            packed = type_.startswith("Packed")
            typed = not packed or rng.random() < 0.75
            body += [simple(f"var {array}{': ' + type_ if typed else ''} = {type_ + '()' if packed else '[]'}", fixed=True),
                     simple(f"{array}.resize({size})", fixed=True)]
            fill = {"int": "q * 5 - 9", "float": "q * 0.3 - 2.0", "Vector2": "Vector2(q, 0.5 * q)"}[types[type_]]
            filled = rng.random()  # Not always by a loop, which leaves its last index in a slot the next loop's variable takes.
            if filled < 0.4:
                body.append(S([[f"for q in {size}:", [], [simple(f"{array}[q] = {fill}")]]]))
            elif filled < 0.75:
                body.append(simple(f"{array}.fill({ {'int': '3', 'float': '0.75', 'Vector2': 'Vector2(1, 2)'}[types[type_]] })"))
            arrays[array] = types[type_]
            if packed and rng.random() < 0.25:  # Two names of one packed array.
                other = self.name("v")
                body.append(simple(f"var {other} := {array}" if typed else f"var {other} = {array}", fixed=True))
                arrays[other] = types[type_]
        body += [simple(line, fixed=True) for line in ("var total := 0", "var sum := 0.0", "var x := 1.0", "var counts := {{0: 0, 1: 5}}")]
        for _ in range(1 if risky else rng.randint(1, 2)):
            i = self.name("i")
            low = rng.choice([0, 0, 0, 1, 3])
            head = rng.choice([f"for {i} in range({low}, n):", f"for {i} in range(n):", f"for {i} in n:", f"for {i} in range({low}, n, {rng.choice([2, 3])}):",
                               f"for {i} in range(n - 1, -1, -1):", "while", "wrap"])
            loop = []
            for _ in range(rng.randint(1, 3)):
                loop += self.hot_statement(i, arrays, risky, 1)
            if head == "while":
                # Its step first: a `continue` must not skip it.
                body += [simple(f"var {i} := -1", fixed=True), S([[f"while {i} < n - 1:", [], [simple(f"{i} += {rng.choice([1, 1, 2, 5])}", fixed=True), *loop]]])]
            elif head == "wrap":
                array, element = rng.choice(list(arrays.items()))
                j = self.name("j")
                target = f"{array}[{j}] = {{}}"
                body.append(S([[f"for {i} in range(n * 2):", [], [simple(f"var {j} := {i} % {array}.size()", fixed=True), simple(target, self.hot_value(element, j, arrays, False)), *loop[:1]]]]))
            else:
                body.append(S([[head, [], loop]]))
        # The result, read back without letting an array out.
        for array, element in arrays.items():
            value = {"int": f"{array}[q]", "float": f"hash({array}[q])", "Vector2": f"hash({array}[q])"}[element]
            body.append(S([[f"for q in range(0, {array}.size()):", [], [simple(f"total = total * 31 + {value}")]]], fixed=True))
        body += [simple("print(total, {{}}, var_to_bytes(sum), var_to_bytes(x), counts)".replace("{{}}", '" "'), fixed=True)]
        calls = [simple(f"{name}({passes}, {off})") for off in rng.sample([0, 1, 2, 5], 2)]
        return [f"func {name}(n: int, off: int) -> void:", body], calls

    def idiom_function(self):
        """A common shape of loop or call the emitter has its own code for,
        with random bounds and values: (function, the statements calling it)."""
        rng = self.rng
        name, i = self.name("idiom"), self.name("i")
        number = rng.choice([i, f"{i} * 7 - 20", f"({i} * {rng.choice(['9223372036854775807', '-3', '1000003'])}) ^ off", f"{i} & off"])
        kind = rng.randrange(17)
        # A value's bits, but not a NaN's sign, which is not kept (docs/architecture.md).
        bits = lambda value: f'var_to_bytes({value}).hex_encode().replace("c0ff", "c07f").replace("f8ff", "f87f")'  # noqa: E731
        if kind == 0:  # A store every few elements, as a sieve's.
            type_ = rng.choice(["PackedByteArray", "PackedInt32Array", "PackedInt64Array"])
            compare = rng.choice(["<", "<="])
            size = "n + 1" if compare == "<=" else "n"
            origin = rng.choice([0, 0, 3])
            where = f"{i} - {origin}" if origin else i
            body = [f"var v{': ' + type_ if rng.random() < 0.7 else ''} = {type_}()", f"v.resize(maxi({size}{f' - {origin}' if origin else ''}, 0))", f"var {i} := {origin} + off", f"var step := {rng.choice(['1', '2', '3', 'off + 1'])}",
                    f"while {i} {compare} n:", f"\tv[{where}] = {rng.choice([0, 1, 300, -1])}", f"\t{i} += step", f"print({i}, v)"]
        elif kind == 12:  # Maths functions on packed arrays, index by index.
            float_ = rng.random() < 0.6
            type_ = rng.choice(["PackedFloat32Array", "PackedFloat64Array"] if float_ else ["PackedByteArray", "PackedInt32Array", "PackedInt64Array"])
            suffix = "f" if float_ else "i"
            odd = ["NAN", "INF", "-INF", "-0.0", "0.0", "1.5", "-2.25", "1e30"] if float_ else ["0", "7", "-7", "255", "-9223372036854775808"]
            term = lambda: rng.choice(["v[k]", "v[k]", "w[k]", "w[k]", "limit", "k", rng.choice(odd)])  # noqa: E731
            work = lambda: rng.choice([f"abs{suffix}(v[k])", f"max{suffix}({term()}, w[k])", f"max{suffix}(v[k], {term()})", f"min{suffix}({term()}, w[k])", f"min{suffix}(v[k], {term()})", f"clamp{suffix}(v[k], {term()}, {term()})", "(-w[k])", *(["sqrt(v[k])", f"lerpf(v[k], {term()}, {term()})", f"({term()} * 1.0 / w[k])"] if float_ else [])])  # noqa: E731
            body = [f"var v := {type_}([{', '.join(rng.choices(odd, k=5))}])", f"var w := {type_}([{', '.join(rng.choices(odd, k=5))}])", "for q in n:", f"\tv.append(q * {'0.7' if float_ else '5'} - off)", f"\tw.append({'q * -0.3' if float_ else '-q'})",
                    f"var limit := {rng.choice(['off * 0.3', 'NAN', '-0.0'] if float_ else ['off', '-9223372036854775808'])}", f"var out := {type_}()", "out.resize(v.size())", f"var total := {'0.0' if float_ else '0'}"]
            # One function a loop, its bits printed: a sum would hide them behind a NaN.
            for _ in range(rng.randint(3, 6)):
                body += [f"for k in {rng.choice(['v.size()', 'range(v.size())'])}:", f"\t{rng.choice(['out', 'out', 'out', 'v'])}[k] = {work()}{rng.choice(['', '', ' - ' + work()])}", f"print(out, {bits('out')} if n < 9 else hash(out))"]
            body += ["for k in range(w.size()):", f"\ttotal += {work()}{rng.choice(['', ' + ' + work()])}", f"print(v, {bits('total')})"]
        elif kind == 13:  # Colours and vectors in packed arrays, index by index.
            type_, fields = rng.choice([("Color", "rgba"), ("Color", "rgba"), ("Vector4", "xyzw"), ("Vector3", "xyz"), ("Vector2", "xy")])
            number = lambda: rng.choice(["0.5", "-0.0", "NAN", "INF", "1e30", "k", "by", f"v[k].{rng.choice(fields)}", f"w[k].{rng.choice(fields)}", *(["v[k].h", "v[k].v", "w[k].r8"] if type_ == "Color" else [])])  # noqa: E731
            made = lambda count=len(fields): f"{type_}({', '.join(number() for _ in range(count))})"  # noqa: E731
            work = lambda: rng.choice(["v[k]", "w[k]", made(), *([made(3)] if type_ == "Color" else [])])  # noqa: E731
            body = [f"var by := {rng.choice(['off * 0.3', '0.1'])}", f"var v := Packed{type_}Array()", f"var w := Packed{type_}Array()", f"for k in n * {rng.choice([1, 3])}:", f"\tv.append({type_}({', '.join(rng.choice(['k * 0.1', '0.7', 'k - 3.0', '-0.0']) for _ in fields)}))", f"\tw.append({type_}({', '.join(rng.choice(['1.0 / k', '0.3', 'off']) for _ in fields)}))", "var total := 0.0"]
            for _ in range(rng.randint(2, 5)):
                step = rng.choice([f"{rng.choice('vw')}[k] = {work()} {rng.choice('+-*')} {work()}", f"v[k] = {work()} * {rng.choice(['0.98', 'by'])}", f"v[k] {rng.choice('+-')}= w[k]", f"v[k] = {made()}", f"total += v[k].{rng.choice(fields)} * w[k].{rng.choice(fields)}"])
                body += [f"for k in {rng.choice(['v.size()', 'range(v.size())'])}:", f"\t{step}", f"print({bits('v')} if n < 9 else hash({bits('v')}), hash({bits('w')}), {bits('total')})"]
        elif kind == 15:  # Values put into a literal text, some of types their placeholders do not take.
            body = ['var word := "wörd" + str(off)', 'var name := StringName("n" + word)', "var any = [n, word, null, 2.5][off]", f"for {i} in range(-1, n):"]
            for _ in range(rng.randint(2, 4)):
                count = rng.randint(1, 4)
                marks = [rng.choice(["%d", "%d", "%02d", "%5d", "%014d", "%s", "%s", "%8s", "%-9s", *(["%x", "%+d", "%.1f", "%-4d"] if rng.random() < 0.2 else [])]) for _ in range(count)]
                texts = [rng.choice([number, number, i, "-7", "-9223372036854775808"]) if mark[-1] in "dx" and rng.random() < 0.9 else rng.choice([number, "word", "word", "name", "word.left(0)", "any", "(n * 0.5)", "[n]"]) for mark in marks]
                if rng.random() < 0.05:
                    texts.append("n")
                text = "".join(rng.choice(["", " ", ": ", "ü", "%%", "/"]) + mark for mark in marks) + rng.choice(["", "", "!", "%%"])
                body.append(f"\tprint(\"{text}\" % " + (f"({texts[0]}))" if len(texts) == 1 and rng.random() < 0.5 else f"[{', '.join(texts)}])"))
        elif kind == 16:  # Plain [...] in a constant container typed with packed arrays, which Godot leaves Arrays.
            type_, element = rng.choice([("PackedInt32Array", "{}"), ("PackedFloat32Array", "{}.5"), ("PackedStringArray", '"s{}"'), ("PackedVector2Array", "Vector2({}, 1)")])
            row = lambda: "[" + ", ".join(element.format(rng.randint(0, 9)) for _ in range(rng.randint(0, 3))) + "]"  # noqa: E731
            self.more.append([f"func {name}_takes(p: {type_}, more := 0) -> int:", nested([simple("print(typeof(p), p, p.size())"), simple("return p.size() + more")])])
            held = rng.random() < 0.5
            body = [f"const HELD: Dictionary[int, {type_}] = {{0: {row()}, 1: {row()}, 2: {row()}}}" if held else f"const HELD: Array[{type_}] = [{row()}, {row()}, {row()}]"]
            uses = [f"print({name}_takes(HELD[off % 3]))", f"print({name}_takes(HELD[off % 3], n))", "print(typeof(HELD[off % 3]), HELD[off % 3])", f"var kept = HELD[off % 3]\nprint(typeof(kept), kept.size(), {name}_takes(kept))",
                    f"for one in HELD{'.values()' if held else ''}:\n\tprint({name}_takes(one), typeof(one))", f"var all := HELD\nprint({name}_takes(all[off % 3]))", f'print(call("{name}_takes", HELD[off % 3]))']
            for use in rng.sample(uses, rng.randint(2, 5)):
                body += use.split("\n")
        elif kind == 14:  # A number searched for in a packed array: at each place, and not there.
            type_ = rng.choice(["PackedByteArray", "PackedInt32Array", "PackedInt64Array", "PackedFloat32Array", "PackedFloat64Array"])
            value = rng.choice(["q", "q + 0", "300 - q", "q + 4294967296", *(["q * 0.1", "NAN", "-0.0", "q * 1e300"] if "Float" in type_ else [])])
            element = rng.choice(["q", "q * 3 - 5", "n - q", *(["q * 0.1", "NAN"] if "Float" in type_ else [])])
            body = [f"var v{rng.choice([' := ', ' = ', f': {type_} = '])}{type_}()", f"for q in n * {rng.choice([1, 4, 9])} + off:", f"\tv.append({element})", "var found := []",
                    "for q in range(-2, v.size() + 2):", f"\tif {value} {rng.choice(['in', 'in', 'not in'])} v:", "\t\tfound.append(q)", "print(found.size(), found)"]
        elif kind == 1:  # A packed array gone over by its elements.
            type_ = rng.choice(["PackedByteArray", "PackedInt32Array", "PackedInt64Array", "PackedFloat32Array", "PackedFloat64Array"])
            step = rng.choice(["total += e", "total += e * 2", "if e > 3:\n\t\ttotal += e", "total = maxf(total, e)" if "Float" in type_ else "total = maxi(total, e)", "total = total * 0.5 + e" if "Float" in type_ else "total ^= e"])
            body = [f"var v := {type_}()", "for q in n:", f"\tv.append(q * {rng.choice(['3', '0.7' if 'Float' in type_ else '5'])} - off)", f"var total := {'0.0' if 'Float' in type_ else '0'}",
                    "for e in v:", *("\t" + line.replace("\t\t", "\t", 1) for line in step.split("\n")), "print(var_to_bytes(total), v.size())"]
        elif kind == 2:  # Counting in a Dictionary.
            key = rng.choice([f"{i} % 4", f"str({i} % 3)", f"StringName(str({i} % 3))"])
            by = rng.choice(["1", "2", "0.5", "-1"])
            start = rng.choice(["0", "0", "1.5"])
            add = rng.choice([f"d[k] = d.get(k, {start}) + {by}", f"if d.has(k):\n\t\td[k] += {by}\n\telse:\n\t\td[k] = {start}", f"if k in d:\n\t\td[k] = d[k] + {by}\n\telse:\n\t\td[k] = {start}"])
            body = ["var d: Dictionary = {{}}", f"for {i} in n + off:", f"\tvar k {rng.choice(['=', ':='])} {key}", *("\t" + line.removeprefix("\t") for line in add.split("\n")), "print(d, d.values().map(typeof))"]
        elif kind == 3:  # Numbers joined into text.
            body = ["var parts := PackedStringArray()", f"for {i} in range({rng.choice(['0', '-3', 'off'])}, n):", f"\tparts.append(str({number}))", f"var text := {rng.choice(STRING_LITERALS[:4] + ['\", \"'])}.join(parts)", "print(text, text.length())"]
        elif kind == 4:  # One number in a text.
            body = [f"for {i} in n:", f"\tprint(\"{rng.choice(['', 'a_', 'ünï '])}%d{rng.choice(['', ' b', '/'])}\" % ({number}))"]
        elif kind == 5:  # An index wrapped to the array's size.
            type_, element = rng.choice([("PackedInt32Array", "k"), ("PackedInt64Array", "k * 3"), ("PackedFloat32Array", "k * 0.3"), ("PackedFloat64Array", "k * 0.3")])
            zero = "0.0" if "Float" in type_ else "0"
            body = [f"var v: {type_} = {type_}()", f"v.resize({rng.randint(1, 13)})", f"var total := {zero}", f"for {i} in range(off, n):", f"\tvar k := {i} % v.size()", f"\tv[k] = v[k] + {element}" if rng.random() < 0.5 else f"\ttotal += v[k] + {element}", "print(v, var_to_bytes(total))"]
        elif kind == 6:  # Recurrences independent of each other, as a fractal's, or counting steps.
            if rng.random() < 0.6:
                limit = rng.choice([1, 3, 12, 30])
                body = ["var total := 0.0", f"for {i} in {rng.choice(['n', 'range(off, n)', 'range(-off, n)'])}:", f"\tvar x := {i} * {rng.choice(['0.125', '0.1', '0.3'])}", f"\tvar y := {rng.choice(['0.75', '1.1', f'{i} * 0.01'])}", "\tvar k := 0",
                        f"\twhile k < {limit} and x < {rng.choice(['2.5', '40.0'])}:", *rng.choice([["\t\tvar old := y", "\t\ty = y * 0.875 + 0.03", "\t\tx += old"], ["\t\tx = x * x + 0.3"], ["\t\ty = y * 1.1 + x * 0.1", "\t\tx += y"]]), "\t\tk += 1",
                        *rng.choice([[f"\tif k == {limit}:", "\t\ttotal = total * 0.5 + x", "\telse:", "\t\ttotal = total * 0.25 - x"], ["\ttotal = total * 0.9 + x * k"], ["\ttotal += x"]]), "print(var_to_bytes(total))"]
            else:
                body = ["var steps := 0", f"for {i} in range(1, n + off):", f"\tvar v := {i}", "\twhile v > 1:", "\t\tif v % 2 == 0:", "\t\t\tv = v / 2", "\t\telse:", "\t\t\tv = v * 3 + 1", "\t\tsteps += 1", "print(steps)"]
        elif kind == 7:  # A packed array gone over by index, to its end or past it.
            type_ = rng.choice(["PackedByteArray", "PackedInt32Array", "PackedInt64Array", "PackedFloat32Array", "PackedFloat64Array"])
            zero, value = ("0.0", f"{i} * 0.7") if "Float" in type_ else ("0", f"{i} * 3 - off")
            body = [f"var v := {type_}()", f"v.resize(maxi(n - {rng.choice(['off', '1', '3', '0'])}, 0))", f"var total := {zero}", f"for {i} in {rng.choice(['n', 'range(n)', 'range(off, n)'])}:",
                    *rng.choice([[f"\tv[{i}] = {value}"], [f"\tv[{i}] = v[{i}] + {value}"], [f"\ttotal += v[{i}] + {value}"], [f"\tv[{i}] = {value}", f"\ttotal += v[{i}]"]]), "print(v, var_to_bytes(total))"]
        elif kind == 8:  # A sum whose order shows: huge terms beside small ones.
            type_ = rng.choice(["PackedFloat64Array", "PackedFloat32Array"])
            body = [f"var v := {type_}()", f"var w := {type_}()", "for q in n:", "\tv.append((q * 7 % 5 - 2) * 1.0e16 + q * 0.1)", "\tw.append(q * 0.3 - off)", "var total := 0.1", f"for {i} in {rng.choice(['n', 'range(n)', 'range(off, n)'])}:",
                    f"\ttotal += v[{i}] * {rng.choice(['0.7', '1.1'])} + w[{i}] * 0.3 - {rng.choice(['0.1', f'{i} * 0.01'])}", *rng.choice([[], [f"\ttotal += w[{i}] * 0.9"]]), "print(var_to_bytes(total))"]
        elif kind == 9:  # A packed array whose elements another shares until one is written.
            type_ = rng.choice(["PackedByteArray", "PackedInt32Array", "PackedInt64Array", "PackedFloat32Array", "PackedFloat64Array"])
            body = [f"var v := {type_}()", "v.resize(n + off)", f"v.fill({rng.choice(['1', '7'])})", f"var w := {rng.choice(['v.duplicate()', f'{type_}(v)', 'v.slice(0)'])}", f"for {i} in {rng.choice(['n', 'range(off, n)'])}:", *rng.choice([[f"\t{rng.choice(['v', 'w'])}[{i}] = {i} * 2"], [f"\tw[{i}] = v[{i}] + {i}"], [f"\tv[{i}] = {i}", f"\tw[{i}] = v[{i}] * 2"], [f"\tif v[{i}] > {i}:", f"\t\tw[{i}] = {i}"]]), "print(v, w)", f"var u := w.duplicate()", "var seen := 0.0", f"for {i} in n:", f"\tseen += u[{i}] * 0.5 + v[{i}]", "print(seen, u)",
                    f"var {i}b := off", f"while {i}b < n:", f"\tw[{i}b] = 5", f"\t{i}b += {rng.choice(['1', '2', '3'])}", f"print(v, w, {i}b)"]
        elif kind == 10:  # An argument its function gives another value, or changes: does the caller's change?
            type_ = rng.choice(["PackedInt32Array", "PackedInt64Array", "Array[int]", "Array"])
            change = rng.choice([[f"\tv = {'[7, off]' if type_.startswith('Array') else type_ + '([7, off])'}"], ["\tv.append(n)"], ["\tv[0] = n"], ["\tprint(v.size(), v.has(3))"]])
            body = [f"var v: {type_} = [1, 2, 3]", "for q in off:", f"\t{name}_with(v, n, off)", "\tprint(v)", f"{name}_with(v, n, off)", "print(v)"]
            self.more.append([f"func {name}_with(v: {type_}, n: int, off: int) -> void:", nested([simple(line) for line in ["if n > off:", *change, "print(v, off)"]])])
        elif kind == 11 and rng.random() < 0.5:  # Texts and names compared, their types known or not.
            words = ['"door"', '&"door"', '"doors"', '&"doo"', '""', '&""', '"d" + "oor"', 'StringName("do" + "or")', '"ünï"', '&"ünï"']
            value = lambda: rng.choice(["a", "b", "name", "text", *words[:6], *words[8:]])  # noqa: E731
            body = [f"var values: Array = [{', '.join(rng.sample(words, 6))}, null]", "for q in n:", "\tvar a = values[(q + off) % values.size()]", "\tvar b = values[q * 3 % values.size()]",
                    "\tvar name := StringName(str(a))", "\tvar text := str(b)", *[f"\tprint({rng.choice(['a', 'b', 'name', 'text'])} {rng.choice(['==', '!='])} {value()})" for _ in range(5)],
                    f"\ta = a {rng.choice(['==', '!='])} {rng.choice(words[:6])}", "\tprint(a)"]
        else:  # Engine calls giving an Array, a Dictionary or a NodePath.
            body = ["var node := Node.new()", "for q in n:", "\tnode.add_child(Node.new())", '\tnode.add_to_group("g" + str(q))', "var children := node.get_children()", "print(children.size(), node.get_groups().size())",
                    "for child in children:", "\tprint(child.get_index(), node.get_path_to(child).is_empty())", "children.clear()", "print(node.get_children().size(), node.get_signal_connection_list(\"ready\"))", "node.free()"]
        code = [simple(line.replace("{{", "{").replace("}}", "}").replace("{", "{{").replace("}", "}}")) for text in body for line in text.split("\n")]
        return [f"func {name}(n: int, off: int) -> void:", nested(code)], [simple(f"{name}({n}, {rng.choice([0, 1, 2])})") for n in rng.sample([0, 1, 5, 9, 16, 33], 2)]

    def trust_function(self):
        """Typed variables given objects of other classes, freed ones and
        null. Debug stops at the assignment; a release build goes on with
        the object in the variable, where compiled code may not count on its
        class. Only uses Godot's release interpreter defines: no method
        called on the variable, no freed object given to the engine, no
        failed read printed (docs/debugging.md) or used (`+=` on the null it
        gives crashes the interpreter)."""
        rng = self.rng
        name, held = self.name("trust"), self.name("hold")
        type_, field, value = rng.choice([("Sprite2D", "offset", "Vector2(3, 4)"), ("Node2D", "position", "Vector2(1, 2)"), ("Control", "offset_left", "2.0"), ("Gradient", "interpolation_mode", "1"), ("Texture2D", "resource_name", '"t"'), ("Resource", "resource_name", '"r"')])
        uses = [[f"typed.{field} = {value}"], [f"var got{{}} := typed.{field}"], [f"{name}_takes(typed)"], [f"print(typed is {type_})"], ["print(is_instance_valid(typed))"],
                ["if is_instance_valid(typed):", "\tprint(host.is_ancestor_of(typed))" if type_ in ("Sprite2D", "Node2D", "Control") else '\thost.set_meta("k", typed)']]
        if type_ == "Texture2D":
            uses.append(["if is_instance_valid(typed):", "\thost.texture = typed", "\tprint(host.texture == null)"])
        body = [f"var typed: {type_} = object"]
        for k in range(rng.randint(2, 6)):
            body += [line.replace("{}", str(k)) for line in rng.choice(uses)]
        body.append(f'print("{name} done")')
        code = lambda text: nested([simple(line.replace("{", "{{").replace("}", "}}")) for line in text])  # noqa: E731
        self.more.append([f"func {name}(object, host: Sprite2D) -> void:", code(body)])
        self.more.append([f"func {name}_takes(p: {type_}) -> void:", code([f'print("{name} took ", p != null)'])])
        things = rng.sample(["Node.new()", "RefCounted.new()", "Sprite2D.new()", "Gradient.new()", "Node2D.new()", "Control.new()", "ImageTexture.new()", "null", "Area2D.new()"], 5)
        outer = ["var host := Sprite2D.new()", f"var things := [{', '.join(things)}]", "for thing in things:", f"\t{name}(thing, host)", "var gone := Sprite2D.new()", "gone.free()", f"{name}(gone, host)",
                 "for thing in things:", "\tif thing is Node:", "\t\tthing.free()", "host.free()", f'print("{held} done")']
        return [f"func {held}() -> void:", code(outer)], [simple(f"{held}()")]

    def unset_function(self):
        """A local given a container only in a block that may not run, then
        gone over (after it, or in the block)."""
        rng = self.rng
        name, items, item = self.name("unset"), self.name("v"), self.name("e")
        value = rng.choice(["[]", "PackedInt32Array()", "PackedFloat64Array()", '"ab"', "[1, 2]", "{{1: 2}}"])
        make = [simple(f"{items} = {value}", fixed=True)] + ([simple(f"{items}.append({rng.randint(0, 9)})")] if value.endswith(("[]", "()")) else [])
        block = rng.choice([[["if run > 0:", [], make]], [["if run == 0:", [], [simple('print("not set")')]], ["else:", [], make]],
                            [["match run:", [], None], ["\t1:", [], make], ["\t_:", [], [simple("pass")]]], [["for q in run:", [], make]],
                            [["while run > 0:", [], [*make, simple("run -= 1", fixed=True)]]]])
        body = [simple(f"var {items}", fixed=True), S(block), S([[f"for {item} in {items}:", [], [simple(f"print({item})")]]])]
        runs = [1, 0] if rng.random() < 0.3 else [1]
        return [f"func {name}(run: int) -> void:", body], [simple(f"{name}({run})") for run in runs]

    # Functions that give their results as text, printing nothing, so that
    # threads can run them at once (pool_function()). None raises an error.

    def code(self, text):
        """Statements of plain GDScript lines."""
        return nested([simple(line.replace("{", "{{").replace("}", "}}")) for line in text])

    def family_function(self):
        """Classes extending each other: overridden methods, super, default
        and rest arguments, constants, enums, accessors, _get()/_set(), casts,
        used through variables of the base class, untyped ones and by name."""
        rng = self.rng
        name, base, middle, last = self.name("kin"), self.name("F"), self.name("F"), self.name("F")
        parent = rng.choice(["", "", " extends Resource", " extends Node", " extends Node2D"])
        # An engine property the hooks may answer for, which comes before the engine's own: its name, and what they give and take.
        engine, own = parent.removeprefix(" extends "), rng.random() < 0.5
        prop, give, take = ("resource_name", "str(total)", "str(value).length()") if engine == "Resource" else ("process_priority", "total", "value")
        typed = lambda name, type_: f"{name}: {type_}" if rng.random() < 0.7 else name  # noqa: E731
        returns = lambda type_: f" -> {type_}" if rng.random() < 0.7 else ""  # noqa: E731
        value = lambda: rng.choice(["0", "1", "3", "-2", "7", "1000003", "9223372036854775807"])  # noqa: E731
        shape = lambda body: [f"\tfunc shape(x: int, y: int = {rng.choice(['STEP', '4', '-1'])}, z: int = {value()}) -> int:", f"\t\t{body}"]  # noqa: E731
        first = [f"class {base}{parent}:", f"\tconst STEP{rng.choice([' ', ': int ', ' :'])}= {rng.choice(['3', '1 + 2', '-5'])}", "\tenum Mode { OFF, ON = 5, LAST }",
                 f"\tvar {typed('total', 'int')} = {value()}", "\tvar text: String = \"t\"", "\tvar writes := 0", f"\tvar {typed('level', 'int')} = {rng.choice(['2', '60'])}:",
                 "\t\tset(value):", f"\t\t\tlevel = {rng.choice(['clampi(value, -50, 50)', 'value', 'value * 2'])}", "\t\t\twrites += 1", *rng.choice([[], ["\t\tget:", "\t\t\treturn level + STEP"]]),
                 f"\tfunc _init(start: int = {value()}) -> void:", "\t\ttotal = start", *shape(rng.choice(["return x * y + z + total", "return (x ^ y) - z", "total += x\n\t\treturn total + z"])),
                 f"\tfunc label(t = \"L\"){returns('String')}:", "\t\treturn str(t) + text", f"\tfunc chain({typed('x', 'int')}){returns('int')}:", f"\t\treturn shape(x) + {rng.choice(['shape(x, 5)', 'self.shape(x, 2, 1)', 'level'])}",
                 f"\tfunc gather({typed('first', 'int')}, ...rest: Array){returns('String')}:", "\t\treturn str(first, rest, rest.size())",
                 f"\tstatic func make(k: int = 1) -> {base}:", f"\t\treturn {base}.new(k)", "\tfunc _get(property: StringName) -> Variant:", *([f"\t\tif property == &\"{prop}\":", f"\t\t\treturn {give}"] if engine and own else []), "\t\treturn total if property == &\"ghost\" else null",
                 "\tfunc _set(property: StringName, value: Variant) -> bool:", "\t\tif property == &\"ghost\":", "\t\t\ttotal = value", "\t\t\treturn true", *([f"\t\tif property == &\"{prop}\":", f"\t\t\ttotal = {take}", f"\t\t\treturn {rng.choice(['true', 'value == null'])}"] if engine and own else []), "\t\treturn false", "\tfunc _to_string() -> String:", "\t\treturn \"<\" + label() + \">\""]
        over = {"shape": lambda: shape(rng.choice(["return super(x, y, z) + 100", "return super.shape(x, y) - z", "return x - y"])),
                "label": lambda: [f"\tfunc label(t = \"M\"){returns('String')}:", f"\t\treturn {rng.choice(['super(t)', 'super.label()', 'str(t)'])} + \"!\""],
                "chain": lambda: [f"\tfunc chain({typed('x', 'int')}){returns('int')}:", f"\t\treturn {rng.choice(['super(x + 1)', 'super.chain(x) * 2', 'shape(x, x)'])}"],
                "_init": lambda: [f"\tfunc _init(start: int = {value()}) -> void:", f"\t\tsuper({rng.choice(['start', 'start + 1', ''])})", "\t\ttext += \"i\""]}
        second = [f"class {middle} extends {base}:", "\tvar more: float = 0.5", *(line for part in rng.sample(sorted(over), rng.randint(1, 4)) for line in over[part]())]
        third = [f"class {last} extends {middle}:", "\tvar held: Array[int] = [1, 2]", *(line for part in rng.sample(sorted(over), rng.randint(0, 3)) for line in over[part]())]
        for part in (first, second, third):
            self.more_classes += self.code([line for text in part for line in text.split("\n")])
        uses = [["out.append(one.shape(n))"], [f"out.append(one.shape(n, {value()}))"], ["out.append(one.chain(n))"], ["out.append(one.label())", "out.append(one.label(n))"], ["one.level += n", "out.append([one.level, one.writes])"], [f"one.level = {value()}", "out.append(one.level)"],
                ["one.set(\"level\", n)", "out.append(one.get(\"level\"))"], ["loose.ghost = n + 1", "out.append(loose.ghost)"], [f"var cast@ := one as {middle}", "out.append(cast@.more if cast@ != null else -1.0)"], [f"var cast@: {last} = loose as {last}", "if cast@:", "\tcast@.held.append(n)", "\tout.append(cast@.held)"],
                [f"if loose is {middle}:", "\tloose.more *= 1.5", "\tout.append(loose.more)"], ["var call@ := one.shape", "out.append(call@.call(2))", "out.append(call@.bind(9).call(n))"], ["out.append(one.gather(1, \"a\", n))", "out.append(loose.gather(n))"], ["out.append(one.callv(\"shape\", [n, 2, 3]))", "out.append(one.call(\"label\", \"q\"))"],
                [f"out.append({rng.choice([base, middle, last])}.Mode.LAST + {rng.choice([base, middle, last])}.STEP)"], ["out.append(str(one))"], ["one.total -= 3", "out.append(loose.total)"], ["loose.text += \"z\"", "out.append(one.text)"], [f"out.append([one is {base}, one is {middle}, loose is {last}])"],
                [f"match [n % 3, one is {last}]:", "\t[0, _]:", "\t\tout.append(\"zero\")", "\t[var k, true] when k > 1:", "\t\tout.append(k)", "\t_:", "\t\tout.append(\"other\")"]]
        if engine:
            to = "str(n)" if engine == "Resource" else "n"
            uses += [[f"{var}.{prop} = {to}", f"out.append([one.{prop}, loose.{prop}, one.total])"] for var in ("one", "loose")]
            uses += [[f"var plain@: {engine} = one", f"plain@.{prop} = {to}", f"out.append([plain@.{prop}, one.total])"], [f"one.set(\"{prop}\", {to})", f"out.append(one.get(\"{prop}\"))"]]
        body = ["var out := []", f"var all: Array[{base}] = [{base}.new(), {middle}.new(), {last}.new({'' if rng.random() < 0.5 else 'n'}), {base}.make(n)]", "for one in all:", "\tvar loose = one"]
        for k, use in enumerate(rng.sample(uses, rng.randint(4, 10))):
            body += ["\t" + line.replace("@", str(k)) for line in use]
        body += rng.choice([[], [f"out.append(all.map(func(o: {base}) -> int: return o.shape(1)))"], [f"all.sort_custom(func(a: {base}, b: {base}) -> bool: return a.shape(2) < b.shape(2))", f"out.append(all.map(func(o): return o.shape(0)))"]])
        body += ["for one in all:", "\tone.free()"] if "Node" in parent else []
        return [f"func {name}(n: int) -> String:", self.code([*body, "return str(out)"])], name

    def space_function(self):
        """3D and 2D maths on typed and untyped variables: vectors,
        transforms, colours, boxes, their members and parts of members."""
        rng = self.rng
        name = self.name("space")
        makes = {"v": "Vector3(n, 1.5, -2)", "w": "Vector3i(n, 2, -3)", "p": "Vector2(n * 0.5, 3)", "basis": "Basis(Vector3(0, 1, 0), n * 0.3)", "moved": "Transform3D(Basis(), Vector3(1, n, 2))", "flat": "Transform2D(n * 0.2, Vector2(3, n))",
                 "turn": "Quaternion(Vector3(0, 0, 1), 0.4)", "tint": "Color(0.2, 0.4, n * 0.1, 0.5)", "box": "AABB(Vector3(n, 0, 0), Vector3(2, 3, 4))", "area": "Rect2(n, 1, 4, 5)", "plane": "Plane(Vector3(0, 1, 0), n)"}
        steps = ["v = v * 0.5 + moved * Vector3.UP", "v.x += i", "v[i % 3] -= 0.25", "v = v.cross(Vector3(1, 2, 3)).limit_length(50.0)", "v = basis * v", "v = -v + Vector3(w)", "w += Vector3i.ONE", "w.y *= 2", "w = w % Vector3i(7, 5, 3)", "w = w.clamp(Vector3i(-9, -9, -9), Vector3i(9, 9, 9))",
                 "moved.origin.y -= 0.25", "moved.basis = moved.basis.rotated(Vector3.UP, 0.1)", "moved = moved * Transform3D(basis, Vector3(0.5, 0, 0))", "moved.basis.x.z += 0.125", "v = moved.affine_inverse() * v", "basis = basis * Basis(turn)", "basis = basis.orthonormalized()", "basis.y = Vector3(0, 1, 0.5)",
                 "flat = flat * Transform2D(0.1, Vector2.ONE)", "flat.origin.x += 1.5", "flat.x.y = 0.25", "p = flat * p", "p = p.lerp(Vector2(1, 2), 0.25)", "p.x = v.z", "turn = turn * Quaternion(Vector3(1, 0, 0), 0.2)", "turn = turn.slerp(Quaternion(), 0.3)", "tint.a *= 0.9", "tint = tint.lerp(Color.RED, 0.25)",
                 "tint.r = p.y", "tint = tint * Color(0.5, 1, 1) + Color(0.1, 0, 0)", "box.position += v", "box = box.merge(AABB(v, Vector3.ONE))", "box.size.z = 6.5", "area.size.x += 1", "area = area.expand(p)", "area.position = p", "plane.d += 0.5", "plane = plane.normalized()"]
        shows = ["v.length()", "v.dot(Vector3(1, 2, 3))", "v.max_axis_index()", "v == Vector3(w)", "w.x + w.z", "v < Vector3.ONE", "tint.to_html()", "tint.v", "box.has_point(v)", "box.get_volume()", "area.has_point(p)", "area.end", "plane.distance_to(v)", "basis.determinant()", "basis.get_euler()", "moved.origin", "flat.get_rotation()", "turn.get_angle()", "p.angle()", "{w: i}", "[v, tint].has(v)"]
        body = ["var out := []", *(f"var {var}{rng.choice([' := ', ' := ', ' = '])}{make}" for var, make in makes.items()), f"for i in {rng.randint(1, 6)}:", *("\t" + step for step in rng.sample(steps, rng.randint(3, 12))), f"\tout.append({rng.choice(shows)})"]
        body += [f"out.append({show.replace('{w: i}', '{w: n}')})" for show in rng.sample(shows, rng.randint(2, 6))]
        return [f"func {name}(n: int) -> String:", self.code([*body, f"return var_to_str([{', '.join(makes)}]) + str(out)"])], name

    def names_function(self):
        """Text keys read and written as fields and as the other type of
        text, in Dictionaries typed and not, two with the same hash ("bA" and
        "ab"); objects tested against classes they have and have not; and
        properties written by name."""
        rng = self.rng
        name, kind = self.name("names"), self.name("K")
        parent = rng.choice(["Node", "Node2D", "Control"])
        self.more_classes += self.code([f"class {kind} extends {parent}:", "\tvar more := 1"])
        keys = ["a", "bA", "ab", "count", "other"]
        type_ = rng.choice(["", "", "", ": Dictionary", ": Dictionary[String, int]", ": Dictionary[StringName, int]", ": Dictionary[String, Variant]"])
        whole = "int]" in type_
        literal = lambda key: rng.choice(["", "&"]) + f'"{key}"'  # noqa: E731
        first = rng.sample(keys, rng.randint(1, 4))
        value = lambda: rng.choice(["i", "n * 3", "-7", "i + n"] + ([] if whole else ['str(i)', "0.5", "[i]", "Vector2(i, 2)", "null"]))  # noqa: E731
        steps = []
        for _ in range(rng.randint(3, 9)):
            key, other = rng.choice(keys), rng.choice(first)
            steps += rng.choice([[f"record.{key} = {value()}"], [f"record[{literal(key)}] = {value()}"], [f"out.append(record.get({literal(key)}, -1))"], [f"out.append(record.has({literal(key)}))"], [f"out.append({literal(key)} in record)"],
                                 [f"record.{other} = i", f"record.{other} += n", f"out.append(record.{other})"], [f"record[{literal(other)}] = i", f"out.append([record.{other}, record[{literal(other)}]])"], [f"if record.has({literal(key)}):", f"\tout.append(record.{key})"], [f"record.erase({literal(key)})"], ["out.append(record.size())"]])
        # Lists of constants, made once, and some that are not; small values, so that each place in a list is found.
        for tested, values in (("i", ["0", "1", "2", "3", "4", "1.0", "true", "-7"]), ("i * 0.5", ["0.0", "0.5", "1.0", "1", "1.5", "2.0"]), ("str(i)", ['"0"', '"1"', '&"2"', '&"3"', '"4"', "3"]), ("record.size()", ["0", "1", "2", "3", "4", "5"])):
            listed = rng.sample(values, rng.randint(1, len(values))) + rng.choice([[], [], [], ["n"], ["null"], ["[i]"]])
            steps.append(f"out.append({tested} {rng.choice(['in', 'in', 'not in'])} [{', '.join(listed)}])")
        # Characters read by index into variables of each kind, kept and changed.
        text = rng.choice(['"héllo😀中e"', '"abcab"', 'str(n * 1234567 + 1000)'])
        index = lambda: rng.choice(["i % text.length()", "-1 - i % text.length()", "0", "-1", "(i * 3 + n) % text.length()"])  # noqa: E731
        for _ in range(rng.randint(1, 5)):
            steps += rng.choice([[f"letter = text[{index()}]"], [f"letter = text[{index()}]", "kept.append(letter)"], [f"any = text[{index()}]", "kept.append(any)"], [f"any = {rng.choice(['i', '[i]', 'RefCounted.new()', 'letter', 'null'])}"],
                                 [f"out.append(text[{index()}] == {rng.choice(['letter', chr(34) + 'a' + chr(34), f'text[{index()}]'])})"], [f'letter = text[{index()}]', 'letter[0] = "z"', "out.append(letter)"], [f"letter += text[{index()}]"], [f"text[{index()}] = text[{index()}]"], ["any = any[-1] if any is String else text[0]"]])
        engine = ["Node", "Node2D", "CanvasItem", "Control", "Resource", "Button", "Object"]
        tests = []
        for k in range(rng.randint(2, 6)):
            class_ = rng.choice([*engine, kind, kind])
            tests += rng.choice([[f"out.append(thing is {class_})"], [f"var cast{k} := thing as {class_}", f"out.append(cast{k} != null)"], [f"if thing is {kind}:", "\tthing.more += n", "\tout.append(thing.more)"],
                                 ["if thing is Node:", f"\tthing.process_priority = {rng.choice(['n', 'n + 2', 'n * 1.5'])}", "\tout.append(thing.process_priority)"], ["if thing is CanvasItem:", f"\tthing.visible = {rng.choice(['n > 1', 'false', 'n'])}", "\tthing.modulate = Color(0.5, n, 1)", "\tout.append([thing.visible, thing.modulate])"],
                                 ["if thing is Node2D:", "\tthing.position = Vector2(n, 2)", "\tthing.rotation = n", "\tout.append([thing.position, thing.rotation])"]])
        things = rng.sample(["Node.new()", "Node2D.new()", "Control.new()", "RefCounted.new()", "Gradient.new()", "null", f"{kind}.new()", f"{kind}.new()"], rng.randint(3, 7))
        body = ["var out := []", f"var text{rng.choice([' :=', ' :=', ' ='])} {text}", f"var letter{rng.choice([' :=', ' ='])} \"a\"", "var any = null", "var kept := []", f"var record{type_} = {{{', '.join(f'{literal(key)}: {k}' for k, key in enumerate(first))}}}", f"for i in {rng.randint(1, 5)}:", *("\t" + step for step in steps),
                "out.append([text, letter, kept])", "out.append([record, record.keys().map(func(key): return typeof(key))])", f"var things := [{', '.join(things)}]", "for pass_ in 2:", "\tfor thing in things:", *("\t\t" + test for test in tests), "for thing in things:", "\tif thing is Node:", "\t\tthing.free()"]
        return [f"func {name}(n: int) -> String:", self.code([*body, "return str(out)"])], name

    def pool_function(self, names):
        """The functions ``names`` run by several threads at once, each with
        its own data, before or after test() runs them itself."""
        rng = self.rng
        name = self.name("pool")
        work = [f"{rng.choice(names)}.bind({rng.randint(0, 3)})" for _ in range(rng.randint(2, 6))]
        body = ["var threads: Array[Thread] = []", f"for work: Callable in [{', '.join(work)}]:", "\tvar thread := Thread.new()", "\tthread.start(work)", "\tthreads.append(thread)", "for thread in threads:", "\tprint(thread.wait_to_finish())"]
        return [f"func {name}() -> void:", self.code(body)], [simple(f"{name}()")]

    # Variables written through `self.`, which the emitter makes plain
    # writes where no other code can have run (gdnc_self_members.cpp): in
    # loops and branches, before and after calls that write them too.

    def self_functions(self, prog, seed, index):
        """Adds the variables, a function changing them all and functions
        writing them, with random numbers of their own: the rest of the
        script stays what it was."""
        rng = random.Random(f"self {seed} {index}")
        kinds = {"int": "3", "float": "1.5", "String": '"s"', "Vector2": "Vector2(1, 2)", "PackedInt32Array": "PackedInt32Array([1, 2, 3, 4])",
                 "PackedFloat32Array": "PackedFloat32Array([1, 2, 3, 4])", "Array[int]": "[1, 2, 3, 4]", "Array": "[1, 2.5, 3, 4]", "": "2"}
        own = {name: self.name("o") for name in kinds}
        prog.members += [simple(f"var {own[kind]}{': ' * bool(kind)}{kind} = {value}") for kind, value in kinds.items()]
        # Untyped, holding packed arrays: changed in place where nothing between
        # reading and writing them runs code, so by operators alone.
        loose = [self.name("o") for _ in range(2)]
        prog.members += [simple(f"var {name} = PackedFloat32Array([1, 2, 3, 4])") for name in loose]
        numbers, arrays = [own["int"], own["float"], own[""]], [own[kind] for kind in kinds if "Array" in kind]
        bump = self.name("h")
        at = lambda: rng.choice(["i", "i", "(i + 1) & 3", "3 - i", "0"])  # noqa: E731

        def read(depth=2):
            kind = rng.randrange(12 if depth else 7)
            if kind < 3:
                return rng.choice(["self.", "self.", ""]) + rng.choice(numbers)
            if kind < 5:
                return rng.choice(["self.", ""]) + f"{rng.choice(arrays)}[{at()}]"
            if kind < 7:
                return rng.choice(["i", "n", "2", "0.5", f"self.{own['Vector2']}.x"])
            if kind == 7:
                return f"{bump}(i)"
            if kind == 8:
                return f"({read(depth - 1)} if {read(depth - 1)} > 2 {rng.choice(['and', 'or'])} {read(depth - 1)} < 9 else {read(depth - 1)})"
            return f"({read(depth - 1)} {rng.choice('+-*')} {read(depth - 1)})"

        def element():
            """`self.a[i] += self.b[i] * x`."""
            number = lambda: rng.choice([f"self.{rng.choice(numbers)}", "0.5", f"self.{rng.choice(loose)}[{at()}]"])  # noqa: E731
            return f"self.{rng.choice(loose)}[{at()}] {rng.choice(['=', '+=', '-='])} {rng.choice(['', '-'])}self.{rng.choice(loose + arrays[1:2])}[{at()}] {rng.choice('+-*')} {number()}"

        def write():
            kind, op = rng.randrange(12), rng.choice(["=", "+=", "-="])
            if kind > 8:
                return element()
            if kind < 3:
                target = rng.choice(numbers)
                # An int variable takes a small number: C++ leaves the
                # conversion of one past int's range to the CPU.
                return f"self.{target} = clampf({read()}, -99, 99)" if target != own[""] else f"self.{target} {op} clampf({read()}, -99, 99)"
            if kind < 6:
                return f"self.{rng.choice(arrays)}[{at()}] {op} clampf({read()}, -99, 99)"
            if kind == 6:
                return rng.choice([f"self.{own['Vector2']}.{rng.choice('xy')} {op} {read(1)}", f"self.{own['Vector2']} {op} Vector2(i, {read(1)})"])
            if kind == 7:
                return f'self.{own["String"]} += str(i)'
            return rng.choice([f"self.{own['Array']} = [{read(1)}, 2, i, 4]", f"self.{own['Array[int]']} = [i, 2, 3, n]", f"var kept{self.name('v')} = self.{rng.choice(arrays)}", f"{bump}(n)"])

        def body(depth):
            out = []
            for _ in range(rng.randint(1, 4)):
                if depth and rng.random() < 0.3:
                    out += [f"if {read(1)} > 2:", *("\t" + line for line in body(depth - 1)), "else:", *("\t" + line for line in body(depth - 1))]
                else:
                    out.append(write())
            return out

        def first():
            """A variable read through `self.` before a call that changes it:
            only the function's first call, as nothing is moved after it."""
            changed = rng.choice([own["int"], own["float"]])
            return rng.choice([f"self.{changed} = self.{changed} {rng.choice('+-')} {bump}(i)", f"self.{changed} += {bump}(i)", f"self.{own['float']} = clampf(self.{changed} * 2 - {bump}(i), -99, 99)",
                               f"self.{own['PackedFloat32Array']}[{at()}] {rng.choice(['=', '+='])} {bump}(i)", f"self.{own['PackedInt32Array']}[1] += {bump}(i)"])

        tree = lambda code: nested([simple(line.replace("{", "{{").replace("}", "}}")) for line in code])  # noqa: E731
        shown = "print(" + ', " ", '.join([*own.values(), *loose]) + ")"
        prog.funcs.append([f"func {bump}(i: int) -> int:", tree([f"{own['int']} = i", f"{own['float']} += 1", f"{own['PackedInt32Array']}[1] = i", f"{own['PackedFloat32Array']} = PackedFloat32Array([4, 3, 2, i])", f"{own['']} = i", f"{loose[0]} = PackedFloat32Array([i, 5, 6, 7])", "return i + 1"])])
        for _ in range(rng.randint(1, 3)):
            name = self.name("h")
            prog.funcs.append([f"func {name}(n: int) -> void:", tree(["var i := 1", *[first()] * (rng.random() < 0.5), *body(1) * rng.randint(0, 1), rng.choice(["for q in n:", "while i < n:"]), "\ti = (i + 1) % 4 if n < 9 else n", *("\t" + line for line in body(1)), "\tif i == 0:", "\t\tbreak", *body(1) * rng.randint(0, 1)])])
            prog.test += [line for n in (0, 3, 4) for line in (simple(f"{name}({n})"), simple(shown))]

    def program(self, seed, index):
        rng = self.rng
        prog = Program(f"# tools/fuzz.py --print {seed} {index}")
        for _ in range(rng.randint(0, 2)):
            name = self.name("s")
            types = [rng.choice(["int", "String"]) for _ in range(rng.randint(0, 2))]
            params = ", ".join(f"{self.name('x')}: {type_}" for type_ in types)
            prog.members.append(simple(f"signal {name}" + (f"({params})" if types else "")))
            self.signals.append((name, types))
        members = {}
        for _ in range(rng.randint(0, 3)):
            type_ = rng.choice(SCALARS)
            name = self.name("m")
            typed, static = rng.random() < 0.6, rng.random() < 0.3
            prog.members.append(simple(f"{'static ' * static}var {name}{': ' + type_ if typed else ''} = {{}}", self.literal(type_)))
            members[name] = Var(name, type_, typed, static=static)
        statics = {name: var for name, var in members.items() if var.static}
        for _ in range(rng.randint(0, 2)):
            prog.members.append(self.inner_class())
        for _ in range(rng.randint(0, 3)):
            static = rng.random() < 0.3
            head, body, _ = self.helper(statics if static else members, static, rng.choice(SCALARS))
            prog.funcs.append([head, body])
        for name, types in self.signals:
            params = {self.name("p"): type_ for type_ in types}
            scope = [members, {param: Var(param, type_, True) for param, type_ in params.items()}]
            body = [simple(f'print("on_{name}"' + "".join(f", {param}" for param in params) + ")"), *self.block(scope, 1, frozenset())]
            prog.funcs.append([f"func on_{name}(" + ", ".join(f"{param}: {type_}" for param, type_ in params.items()) + "):", body])
        for _ in range(rng.randint(0, 2) if self.signals else 0):
            head, body, func = self.helper(members, False, rng.choice(SCALARS), wait=True)
            prog.funcs.append([head, body])
            self.coroutines.append(func)
        self.in_test = True
        prog.test = self.block([members], 2, frozenset()) + self.block([members], 2, frozenset())
        # An error ends its function in debug, and most keep the script out of
        # the release runs, so only some scripts may make one.
        risky = rng.random() < 0.4
        made = [self.hot_function(risky) for _ in range(rng.randint(5, 9) if risky else rng.randint(2, 4))] + [self.idiom_function() for _ in range(rng.randint(2, 5))] + [self.unset_function() for _ in range(rng.random() < 0.3)] + [self.trust_function() for _ in range(rng.random() < 0.3)]
        texts = [make() for make in rng.choices((self.family_function, self.space_function, self.names_function), k=rng.randint(1, 3))]
        made += [(function, [simple(f"print({name}({n}))") for n in rng.sample(range(5), 2)]) for function, name in texts]
        if rng.random() < 0.4:
            made.insert(rng.choice([0, len(made)]), self.pool_function([name for _, name in texts]))
        for function, calls in made:
            prog.funcs.append(function)
            prog.test += calls
        prog.funcs += self.more
        prog.members += self.more_classes
        if random.Random(f"through self {seed} {index}").random() < 0.4:
            self.self_functions(prog, seed, index)
        # A lambda using `self` connected to the script's own signal makes a
        # cycle the test would leak, and with it the script its other lambdas
        # hold interpreted, which compiled lambdas do not (docs/debugging.md).
        for name, _ in self.signals:
            prog.end += [f"for c: Dictionary in {name}.get_connections():", f'\t{name}.disconnect(c["callable"])']
        return prog


def generate(seed, index):
    if SCRIPTS is fuzz_lifetimes:
        header, functions, test = fuzz_lifetimes.generate(seed, index)
        tree = lambda code: nested([simple(line.replace("{", "{{").replace("}", "}}")) for line in code])  # noqa: E731
        program = Program(header)
        program.funcs, program.test = [[head, tree(body)] for head, body in functions], tree(test)
        return program
    return SCRIPTS.generate(seed, index) if SCRIPTS else Generator(seed, index).program(seed, index)


# Shrinking.

def walk(program):
    """The places a mutation can change, in a fixed order: blocks (lists of
    statements), compound statements (block, index), expression holders
    (list, index) and functions."""
    blocks, compounds, holders = [], [], []

    def block(stmts):
        blocks.append(stmts)
        for index, stmt in enumerate(stmts):
            for clause in stmt.clauses:
                for i in range(len(clause[1])):
                    expression(clause[1], i)
                if clause[2] is not None:
                    block(clause[2])
            if any(clause[2] for clause in stmt.clauses):
                compounds.append((stmts, index))

    def expression(holder, index):
        holders.append((holder, index))
        for i in range(len(holder[index].kids)):
            expression(holder[index].kids, i)

    block(program.members)
    for _, body in program.funcs:
        block(body)
    block(program.test)
    return blocks, compounds, holders


def mutations(program):
    """Each change the shrinker can try, biggest first."""
    if isinstance(program, fuzz_scripts.Group):
        return program.mutations()
    blocks, compounds, holders = walk(program)
    found = []
    for b, stmts in enumerate(blocks):
        size = len(stmts)
        while size >= 1:
            for start in range(0, len(stmts), size):
                if any(not stmt.fixed for stmt in stmts[start:start + size]):
                    found.append((size, ("chunk", b, start, size)))
            size //= 2
    found += [(len(program.funcs[f][1]) + 1, ("func", f)) for f in range(len(program.funcs))]
    found += [(1, ("unwrap", c)) for c in range(len(compounds))]
    for h, (holder, index) in enumerate(holders):
        node = holder[index]
        found += [(0, ("kid", h, k)) for k, kid in enumerate(node.kids) if kid.type == node.type]
        if node.kids and node.type in SIMPLE_LITERAL:
            found.append((0, ("literal", h)))
    found.sort(key=lambda item: -item[0])
    return [mutation for _, mutation in found]


def apply(program, mutation):
    if isinstance(program, fuzz_scripts.Group):
        return program.apply(mutation)
    program = copy.deepcopy(program)
    blocks, compounds, holders = walk(program)
    kind = mutation[0]
    if kind == "chunk":
        _, b, start, size = mutation
        stmts = blocks[b]
        stmts[start:start + size] = [stmt for stmt in stmts[start:start + size] if stmt.fixed]
    elif kind == "func":
        del program.funcs[mutation[1]]
    elif kind == "unwrap":
        stmts, index = compounds[mutation[1]]
        stmts[index:index + 1] = [inner for clause in stmts[index].clauses if clause[2] for inner in clause[2] if not inner.fixed]
    elif kind == "kid":
        holder, index = holders[mutation[1]]
        holder[index] = holder[index].kids[mutation[2]]
    else:
        holder, index = holders[mutation[1]]
        holder[index] = E(holder[index].type, SIMPLE_LITERAL[holder[index].type])
    return program


def shrink(program, reason, run, log=print):
    """The smallest program ``run`` still fails with ``reason``: each round
    tries every mutation of the current one at once (``run`` takes a list
    of texts and returns a (status, reason) for each) and keeps the
    shortest that still fails the same way."""
    current, text = program, program.text()
    for round_ in range(SHRINK_ROUNDS):
        candidates, seen = [], {text}
        for mutation in mutations(current):
            candidate = apply(current, mutation)
            candidate_text = candidate.text()
            if candidate_text not in seen and len(candidate_text) < len(text):
                seen.add(candidate_text)
                candidates.append((candidate, candidate_text))
            if len(candidates) >= (SHRINK_CANDIDATES // 4 if SCRIPTS else SHRINK_CANDIDATES):
                break
        if not candidates:
            break
        results = run([candidate_text for _, candidate_text in candidates])
        failing = [(candidate, candidate_text) for (candidate, candidate_text), result in zip(candidates, results) if result == ("FAIL", reason)]
        if not failing:
            break
        current, text = min(failing, key=lambda item: len(item[1]))
        log(f"  shrink round {round_ + 1}: {len(text.splitlines())} lines")
    return current


# Running.

def goes_on(stderr):
    """Whether a debug run's errors are all ones a release run goes on after:
    RELEASE_GOES_ON, or any in a trust_function(), which does only what is safe after them."""
    lines = stderr.splitlines()
    return all(RELEASE_GOES_ON.match(line) or (line.startswith("SCRIPT ERROR:") and re.match(r"\s+at: trust\d+ \(", after))
               for line, after in zip(lines, lines[1:] + [""]) if line.startswith(("SCRIPT ERROR:", "ERROR:")))


def interpreted_that(names, holds):
    """The names whose interpreted run's errors ``holds`` is true of, read
    from the interpreted results conformance.run_all() cached."""
    found = set()
    for name in names:
        entry = hashlib.sha256(f"res://gdnc/{name}".encode()).hexdigest() + ".json"
        if any(holds(json.loads(path.read_text())["stderr"]) for path in conformance.INTERPRETED_CACHE.glob(f"*/{entry}")):
            found.add(name)
    return found


def not_loaded(name, result, scripts, failed):
    """Whether a project of fuzz_resources loads in a circle that Godot fails
    to load: its interpreted run is one of ``failed``, those with an error,
    which its code never makes; or without its script (fuzz_resources.OWN).
    Only a crash or a hang counts there."""
    own = result[0] == "FAIL" and fuzz_resources.OWN in scripts[name]
    return fuzz_resources.CIRCLE in scripts[name] and (own or name in failed) and not re.match(r"crashed|timed out|exit code|GDNC reported", result[1] or "")


def token_leak(name, result, scripts):
    """Whether only the leaks of a project of fuzz_resources differ, and it
    loads on the engine's pool: Godot then leaks a load's token or not, run
    by run (conformance.POOL_LEAKS)."""
    return "load_threaded_request(" in scripts[name] and result[1] == "leaks at exit differ"


def run_scripts(scripts, mode, show_diff=False):
    """Run ``scripts`` ({file name: source}) as conformance tests in ``mode``
    ("debug", "release", or "batches": release with loops in batches); return
    ({name: (status, reason)}, names a release run can repeat)."""
    release = mode != "debug"
    conformance.PROJECT, conformance.EMIT_DIR = WORK / "project", WORK / "emit"
    conformance.INTERPRETED_CACHE = WORK / f"interpreted-{TARGET}-{'release' if release else 'debug'}"
    conformance.CHECK_CUT_SHORT = False
    conformance.make_project({file: source for name, text in scripts.items() for file, source in (fuzz_scripts.files(name, text) if SCRIPTS else {name: text}).items()})
    tests = [f"res://gdnc/{name}" for name in scripts]
    target = test_targets.target(TARGET, conformance.PROJECT, release=release, verify=True, names_kept=release and SCRIPTS is fuzz_failing)
    target.caches_interpreted = True  # interpreted_that() reads the debug run's, on every target.
    compiled_only = f"compiled only: {fuzz_failing.TYPED}"
    if release:
        conformance.RELEASE_CRASHES.update({f"res://gdnc/{name}": compiled_only for name, text in scripts.items() if fuzz_failing.TYPED in text})
    results = conformance.run_all(tests, target, strip_names=release and SCRIPTS is not fuzz_failing, show_diff=show_diff, split_loops=mode == "batches")
    results = {test.removeprefix("res://gdnc/"): ("PASS", None) if compiled_only in (result[1] or "") else result for test, result in results.items()}
    if SCRIPTS is fuzz_resources:
        results.update({name: ("PASS", None) for name, result in results.items() if token_leak(name, result, scripts)})
    if SCRIPTS is fuzz_resources:
        failed = interpreted_that(scripts, lambda stderr: re.search(r"(?m)^(SCRIPT )?ERROR: ", stderr))
        results.update({name: ("SKIP", None) for name, result in results.items() if not_loaded(name, result, scripts, failed)})
    if release or SCRIPTS is fuzz_failing:
        return results, set(scripts)
    if SCRIPTS and SCRIPTS not in (fuzz_unloadable, fuzz_resources):
        results.update({name: ("SKIP", None) for name in interpreted_that(scripts, UNCOMPILED.search)})
    return results, interpreted_that(scripts, goes_on)


def run_texts(texts, mode):
    """(status, reason) for each text; in release only those a release run
    can repeat (goes_on()) run (the others are SKIP)."""
    scripts = {f"shrink_{i}.gd": text for i, text in enumerate(texts)}
    results, clean = run_scripts(scripts, "debug")
    if mode != "debug":
        released, _ = run_scripts({name: scripts[name] for name in scripts if name in clean}, mode)
        results = {name: released.get(name, ("SKIP", None)) for name in scripts}
    return [results[name] for name in scripts]


def refused(reason):
    """An UNSUPPORTED reason that is GDNC refusing valid code (its own
    "gdnc:" message), not the analyzer rejecting a generated script."""
    return reason is not None and "gdnc:" in reason


def check_reached(emitted, optimisations=OPTIMISATIONS):
    """Raise CheckFailed for an optimisation the ``emitted`` C++ never takes."""
    missing = [name for name, pattern in optimisations.items() if not re.search(pattern, emitted)]
    if missing:
        raise CheckFailed(f"the fixed scripts no longer reach: {', '.join(missing)}. Generate code that does, or update OPTIMISATIONS.")


def fuzz(seed, count, only, release, shrink_limit):
    """Generate, run and compare one batch; return the failures as (name, mode, reason)."""
    indices = [only] if only is not None else range(count)
    programs = {f"{'failing' if SCRIPTS is fuzz_failing else 'unloadable' if SCRIPTS is fuzz_unloadable else 'files' if SCRIPTS is fuzz_resources else 'lifetimes' if SCRIPTS is fuzz_lifetimes else 'group' if SCRIPTS else 'fuzz'}_{seed}_{i}.gd": generate(seed, i) for i in indices}
    scripts = {name: program.text() for name, program in programs.items()}
    failures = []
    results, clean = run_scripts(scripts, "debug", show_diff=True)
    emitted = lambda: "\n".join(path.read_text() for path in (WORK / "emit").glob("*.cpp"))  # noqa: E731
    fixed = seed == 1 and only is None and count >= 200 and not SCRIPTS  # What regress.py runs.
    if fixed:
        check_reached(emitted())
    modes = [("debug", results)]
    if release and not clean:
        print(f"seed {seed}: no script a release run can repeat", flush=True)
    if release and clean:
        for mode in ("release", "batches"):
            released, _ = run_scripts({name: scripts[name] for name in sorted(clean)}, mode, show_diff=True)
            modes.append((mode, released))
        if fixed:
            check_reached(emitted(), BATCHES)
    for mode, found in modes:
        counts = {status: sum(1 for s, _ in found.values() if s == status) for status in ("PASS", "FAIL", "UNSUPPORTED", "SKIP")}
        print(f"seed {seed} {mode}: pass {counts['PASS']} / fail {counts['FAIL']} / not compiled {counts['UNSUPPORTED']}{' / set aside ' + str(counts['SKIP']) if counts['SKIP'] else ''} of {len(found)}", flush=True)
        rejected = sorted({reason for status, reason in found.values() if status == "UNSUPPORTED" and not refused(reason)})
        for reason in rejected[:5]:
            print(f"  rejected by the analyzer: {reason}", flush=True)
        for name, (status, reason) in sorted(found.items()):
            if status == "FAIL" or (status == "UNSUPPORTED" and refused(reason)):
                failures.append((name, mode, reason))
                print(f"FAIL {name} ({mode}): {reason}", flush=True)
    if failures:
        FAILURES.mkdir(parents=True, exist_ok=True)
    for shrunk, (name, mode, reason) in enumerate(failures):
        program = programs[name]
        if shrunk < shrink_limit and not reason.startswith("UNSUPPORTED"):
            print(f"shrinking {name} ({mode}: {reason})", flush=True)
            program = shrink(program, reason, lambda texts: run_texts(texts, mode))
        out = FAILURES / f"{name.removesuffix('.gd')}_{mode}.gd"
        out.write_text(f"# {mode}: {reason}\n" + program.text())
        print(f"wrote {out.relative_to(REPO)}", flush=True)
    return failures


def clean_up(keep):
    if not keep:
        for path in (WORK / "project", WORK / "emit", *WORK.glob("interpreted-*")):
            shutil.rmtree(path, ignore_errors=True)


def self_test():
    """Check the parts that need no Godot."""
    first = generate(7, 3).text()
    assert first == generate(7, 3).text(), "the same seed must give the same script"
    assert first != generate(7, 4).text()
    for i in range(300):
        program = generate(1, i)
        text = program.text()
        assert "func test():" in text and "\t\t\t\t\t\t\t" not in text, text
        assert text.count("(") == text.count(")"), text
        for mutation in mutations(program)[:50]:
            apply(program, mutation).text()
    texts = "".join(generate(1, i).text() for i in range(300))
    for feature in ("\nclass K", "\nsignal s", "static func", "static var", ".connect(", ".emit(", "= await c", "\t\tawait s", "Node2D.new()", ".position +=", "\tcontinue\n", "\tbreak\n", ".call(\"", ".get(\"", " is K", "] = Vector2(", "for q in run:", ": Array[float] = []", "super(", "super.", "...rest", " as F", "set(value):", "func _get(", "enum Mode", " when k", "Transform3D(", "Color(", "thread.start(", "= PackedByteArray()", ": PackedInt32Array = [1, ", ": StringName = \"a"):
        assert feature in texts, feature
    assert re.search(r"\[(i\d+) \+ \1\]", texts), "an index of the loop's variable plus itself"

    # Groups of scripts: written as one text, taken apart again, and shrunk by whole chunks.
    group = fuzz_scripts.generate(3, 1)
    assert group.text() == fuzz_scripts.generate(3, 1).text(), "the same seed must give the same group"
    sources = fuzz_scripts.files("one.gd", group.text())
    assert "func test():" in sources["one.gd"] and "class_name" not in sources["one.gd"] and "g_one_a.notest.gd" in sources and "@@" not in "".join(sources.values()), sources
    assert all(len(apply(group, mutation).text()) < len(group.text()) for mutation in mutations(group))
    texts = "".join(fuzz_scripts.generate(1, i).text() for i in range(60))
    for feature in ("class_name G_", "extends G_", 'extends "g_', "preload(", " load(", "static func _static_init", ".In_", "super(x + 1)", "super.label()", ".emit(", ".connect(", "\tset(value):", " as Object) is ", ": Callable = "):
        assert feature in texts, feature

    # Projects of scripts, resources and scenes.
    group = fuzz_resources.generate(3, 1)
    assert group.text() == fuzz_resources.generate(3, 1).text(), "the same seed must give the same project"
    sources = fuzz_scripts.files("one.gd", group.text())
    assert "func test():" in sources["one.gd"] and all(name == "one.gd" or name in sources["one.gd"] for name in sources if name.endswith(".gd")), "the test names every script it needs (conformance.needed_helpers())"
    texts = [fuzz_resources.generate(1, i).text() for i in range(60)]
    for feature in ("[gd_resource", "[gd_scene", "[sub_resource", "instance=ExtResource(", "node_paths=", "[connection ", 'preload("res://gdnc/g_@@_r', 'preload("res://gdnc/g_@@_s', "load_threaded_request(",
                    "ResourceSaver.save(", ".duplicate(true)", ".pack(", "CACHE_MODE_IGNORE", "@onready", "func _ready(", "func _init(", "\tset(value):", "static func _static_init", "Array[ExtResource("):
        assert any(feature in text for text in texts), feature
    assert 5 <= sum(fuzz_resources.CIRCLE in text for text in texts) <= 40, "some projects, not all, load in circles"

    # A circle Godot cannot load compares nothing, but a crash in it is GDNC's.
    circle, plain = {"a.gd": fuzz_resources.CIRCLE}, {"a.gd": "# none"}
    assert not_loaded("a.gd", ("FAIL", "output differs"), circle, {"a.gd"}) and not not_loaded("a.gd", ("FAIL", "output differs"), circle, set())
    assert not not_loaded("a.gd", ("FAIL", "crashed (signal 11)"), circle, {"a.gd"}) and not not_loaded("a.gd", ("FAIL", "timed out"), circle, {"a.gd"})
    assert not not_loaded("a.gd", ("FAIL", "output differs"), plain, {"a.gd"})
    own = {"a.gd": f"{fuzz_resources.CIRCLE}\n{fuzz_resources.OWN}"}
    assert not_loaded("a.gd", ("FAIL", "output differs"), own, set()) and not not_loaded("a.gd", ("FAIL", "crashed (signal 11)"), own, set())
    assert not not_loaded("a.gd", ("PASS", None), own, set())
    pooled = {"a.gd": 'ResourceLoader.load_threaded_request("res://b.tres")'}
    assert token_leak("a.gd", ("FAIL", "leaks at exit differ"), pooled) and not token_leak("a.gd", ("FAIL", "output differs"), pooled)
    assert not token_leak("a.gd", ("FAIL", "leaks at exit differ"), plain)

    # Failing operations: one file, no text from another.
    failing = fuzz_failing.generate(3, 1)
    assert failing.text() == fuzz_failing.generate(3, 1).text(), "the same seed must give the same script"
    assert list(fuzz_scripts.files("one.gd", failing.text())) == ["one.gd"]
    global SCRIPTS
    SCRIPTS = fuzz_lifetimes
    lifetimes = generate(3, 1)
    assert lifetimes.text() == generate(3, 1).text(), "the same seed must give the same script"
    assert "NOTIFICATION_PREDELETE" in lifetimes.text() and list(fuzz_scripts.files("one.gd", lifetimes.text())) == ["one.gd"]
    SCRIPTS = None
    unloadable = "".join(fuzz_unloadable.generate(1, i).text() for i in range(80))
    assert unloadable == "".join(fuzz_unloadable.generate(1, i).text() for i in range(80)), "the same seed must give the same scripts"
    for what, fails in fuzz_unloadable.FAILS.items():
        assert (re.search(r"(?m)^" + re.escape(fails[0]).replace(re.escape("{x}"), "[a-e]"), unloadable) if fails else "extends EditorScript" in unloadable), what
    texts = "".join(fuzz_failing.generate(1, i).text() for i in range(60))
    assert all(fail in texts for fail in fuzz_failing.FAILS), [fail for fail in fuzz_failing.FAILS if fail not in texts]
    typed = [fuzz_failing.generate(1, i).text() for i in range(2, 60, 3)]
    assert all(fuzz_failing.TYPED in text for text in typed) and all(re.search(rf"var v\d+: {re.escape(type_)} = same\(", "".join(typed)) for type_ in fuzz_failing.USES)

    assert UNCOMPILED.search("SCRIPT ERROR: Invalid access to property or key 's_d' on a base object of type 'GDScript'.") and UNCOMPILED.search("SCRIPT ERROR: Invalid call. Nonexistent function 'show_e' in base 'GDScript'.")
    assert not UNCOMPILED.search("SCRIPT ERROR: Invalid call. Nonexistent function 'x' in base 'Nil'.")

    # match patterns one tab in, their bodies two.
    match = S([["match {}:", [E("int", "x")], None], ["\t1:", [], [simple("print(1)")]]])
    assert list(lines([match], "\t")) == ["\tmatch x:", "\t\t1:", "\t\t\tprint(1)"], list(lines([match], "\t"))

    # A release run repeats an index out of range, but no other error.
    assert goes_on("") and goes_on("SCRIPT ERROR: Out of bounds get index '9' (on base: 'Array[int]')\n   at: hot1 (res://a.gd:3)\n")
    assert not goes_on("SCRIPT ERROR: Out of bounds get index '9' (on base: 'Array')\nSCRIPT ERROR: Unable to iterate on object of type 'Nil'.\n")
    assert not goes_on("ERROR: Condition is true.\n")
    assert goes_on("SCRIPT ERROR: x\n   at: trust4 (res://a.gd:3)\n") and not goes_on("SCRIPT ERROR: x\n   at: trusty (res://a.gd:3)\n")

    # Shrinking with a stand-in runner: "fails" while the marker is printed.
    program = Program("# test")
    program.test = [simple("print(1)"), S([["if {}:", [E("bool", "true")], [simple("print(2)"), simple("print({})", E("int", "({} + {})", [E("int", "40"), E("int", "BAD")]))]]]), simple("print(3)")]
    runner = lambda texts: [("FAIL", "output differs") if "BAD" in text else ("PASS", None) for text in texts]  # noqa: E731
    small = shrink(program, "output differs", runner, log=lambda _: None).text()
    assert small.splitlines()[-1] == "\tprint(BAD)", small

    try:
        check_reached("NativeArray<int64_t>")
        raise AssertionError("an optimisation never reached must fail")
    except CheckFailed as failure:
        assert "numbers joined" in str(failure) and "held natively" not in str(failure), failure

    assert refused("res://gdnc/a.gd:3: gdnc: unsupported thing") and not refused("res://gdnc/a.gd:3: Parse Error: x") and not refused(None)
    print("PASS self-test")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--count", type=int, default=100, help="scripts per batch")
    parser.add_argument("--only", type=int, help="run only this script of the batch")
    parser.add_argument("--minutes", type=float, help="run batches with new seeds until this much time has passed")
    parser.add_argument("--no-release", action="store_true", help="debug runs only")
    parser.add_argument("--shrink", type=int, default=3, help="failures to shrink per batch (each takes a few minutes)")
    parser.add_argument("--target", choices=test_targets.TARGETS, default="host", help="where the scripts run (tools/test_targets.py); debug runs only on x86 and the web")
    parser.add_argument("--keep", action="store_true", help="keep build/fuzz/project for a look")
    parser.add_argument("--print", nargs=2, type=int, metavar=("SEED", "I"), help="print one generated script")
    parser.add_argument("--scripts", action="store_true", help="groups of scripts that use each other (fuzz_scripts.py)")
    parser.add_argument("--resources", action="store_true", help="projects of scripts, resources and scenes (fuzz_resources.py)")
    parser.add_argument("--failing", action="store_true", help="scripts full of operations that fail (fuzz_failing.py)")
    parser.add_argument("--lifetimes", action="store_true", help="scripts whose objects print as they are freed (fuzz_lifetimes.py)")
    parser.add_argument("--unloadable", action="store_true", help="groups of scripts of which some cannot load in an exported game (fuzz_unloadable.py)")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    global SCRIPTS
    SCRIPTS = fuzz_scripts if args.scripts else fuzz_resources if args.resources else fuzz_failing if args.failing else fuzz_lifetimes if args.lifetimes else fuzz_unloadable if args.unloadable else None
    if args.print:
        print(generate(*args.print).text(), end="")
        return 0
    global TARGET
    TARGET = args.target
    release = not args.no_release and TARGET in RELEASE_TARGETS
    failures = []
    try:
        if args.minutes:
            deadline = time.monotonic() + args.minutes * 60
            while time.monotonic() < deadline:
                failures += fuzz(random.randrange(2, 10**9), args.count, None, release, args.shrink)
        else:
            failures = fuzz(args.seed, args.count, args.only, release, args.shrink)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        clean_up(args.keep)
    if failures:
        print(f"FAIL {len(failures)} scripts differ; the shrunk versions are in {FAILURES.relative_to(REPO)}/")
        return 1
    print("PASS no differences")
    return 0


if __name__ == "__main__":
    sys.exit(main())
