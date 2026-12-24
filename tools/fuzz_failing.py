"""Random scripts that go on after errors, for fuzz.py --failing.

Each function makes and drops values of every kind, then reads, calls and
operates where that fails: a missing key, an index out of range, a missing
property or method, anything on null, operands and arguments of the wrong
types. A debug build stops the function there; a release build goes on with
what the interpreter's stack slot would hold, so these run in release too,
all of them.

Left out: what crashes Godot's release interpreter (an engine method called
with too few arguments, division by zero on x86), and what compiled code
gives differently after an error (docs/debugging.md, "Release builds after a
runtime error"): a typed result of another type (len(5)), and a failed read
of a typed Array or Dictionary, which gives an earlier operation's leftover
(failed_read_after_temporary.gd has those that match).
"""

import random

from fuzz_scripts import FILE_MARK, Group  # noqa: F401

# Values made and dropped, by expression; {} is another value.
MADE = ["[1, 2, 3]", "[]", "{}", '{"a": 1, "b": [2]}', "ints", "names", "floats", "scores", "plain", "table", "Array([7, 8], TYPE_INT, &\"\", null)",
        "PackedInt32Array([4, 5])", "PackedStringArray([\"p\", \"q\"])", "PackedVector2Array([Vector2.ONE])", "ints.duplicate()", "ints.slice(1)", "scores.duplicate()", "scores.keys()",
        "table.values()", "Vector2(1, 2)", "Transform3D()", "Basis()", "AABB()", "Color.RED", "&\"tag\"", "^\"a/b\"", "\"text\"", "str(n)", "n", "n * 2.5", "n > 2", "null",
        "Thing.new()", "Thing.new().tag", "make_thing(n)", "make_ints(n)", "make_scores()", "make_any(n)", "thing", "thing.kept", "self.held", "thing.ints_of(n)", "func(): return n", "thing.level", "Callable(self, \"make_any\")",
        "{{}}", "[{}, {}]", "{{\"k\": {}}}", "show({})", "str({})", "same({})", "[{}].size()", "({} if n % 2 == 0 else {})", "typeof({})"]
# What fails, on untyped things only.
FAILS = ['any_dict["missing"]', "any_dict[n + 50]", "any_dict.missing", "any_dict[&\"none\"]", 'same(scores)["missing"]', "same(ints)[99]", "any_list[99]", "any_list[-99]", 'any_list["x"]', "any_packed[99]", "any_text[99]",
         "any_thing.nothing", "any_thing.nothing()", "any_thing.take()", 'any_thing.take_int("x")', "any_vector.w", 'any_vector["w"]', "any_vector[7]", "nothing.name", "nothing.get_name()", "nothing[0]", 'nothing["k"]',
         "any_text + n", "any_list + n", "any_dict - n", "-any_text", "any_text < n", "nothing < n", "n in nothing", "any_list.nosuch()", "any_list.clear(1)", "any_text.nosuch(n)", 'any_vector.rotated("x")',
         'sqrt(same("x"))', 'maxi(same("x"), n)', 'any_list.slice("x")', "same(Thing).nothing", "same(self).nothing", "same(self).nosuch(n)", 'any_dict["b"]["missing"]', "any_dict[\"b\"][9]",
         "any_list[0][0]", "any_list[1].x", "same(null).x.y", "any_dict.get(\"b\")[8]", "Callable(self, \"nosuch\").call(n)", "same(make_any).call()", "any_thing.kept[44]", "any_thing[\"nothing\"]",
         "held[n + 60]"]

HEADER = '''extends RefCounted


class Thing:
	var kept: Array = [1, 2]
	var level := 3
	var tag := "tag"

	func ints_of(n: int) -> Array[int]:
		return [n, level]

	func take_int(n: int) -> int:
		return n + 1

	func take(n):
		return [n]


var ints: Array[int] = [1, 2, 3]
var names: Array[StringName] = [&"x", &"y"]
var floats: Array[float] = [0.5]
var scores: Dictionary[String, int] = {"one": 1}
var plain := [1, "two"]
var table := {"a": 1, 2: "b"}
var held = [5]
var counted = 0


func same(value):
	return value


func show(value):
	return "<" + type_string(typeof(value)) + " " + text_of(value) + ">"


func text_of(value) -> String:
	if value is Object or value is Callable:
		return "object"
	if value is Array:
		return "[" + ", ".join(value.map(text_of)) + "]"
	if value is Dictionary:
		return "{" + ", ".join(value.keys().map(func(key): return str(key) + ": " + text_of(value[key]))) + "}"
	return str(value)


func make_thing(n: int) -> Thing:
	var thing := Thing.new()
	thing.level = n
	return thing


func make_ints(n: int) -> Array[int]:
	return [n, n + 1]


func make_scores() -> Dictionary[String, int]:
	return {"made": 2}


func make_any(n):
	return {"n": n}

'''


class Program:
    def __init__(self, seed, index):
        self.rng = random.Random(f"failing {seed} {index}")
        self.header = f"# fuzz.py --failing, seed {seed}, script {index}"
        self.count = 0
        self.functions = [self.function(i) for i in range(self.rng.randint(6, 9))]

    def made(self, depth=0):
        while True:
            form = self.rng.choice(MADE)
            slots = 0 if form == '{"a": 1, "b": [2]}' else form.replace("{{", "").replace("}}", "").count("{}")
            if form == "{}" or not slots:
                return form if form != "{{}}" else "{}"
            if depth < 2:
                return form.format(*(self.any(depth + 1) for _ in range(slots)))

    def any(self, depth=0):
        return self.rng.choice(FAILS) if self.rng.random() < 0.35 else self.made(depth)

    def statement(self, tab, depth=0):
        r = self.rng
        self.count += 1
        v = f"v{self.count}"
        fail, made = r.choice(FAILS), self.made()
        kind = r.randint(0, 15 if depth < 2 else 10)
        if kind <= 2:
            return [f"{tab}var {v} = {fail}", f"{tab}print(\"{v} \", show({v}))"]
        if kind == 3:
            return [f"{tab}var {v} = {made}", f"{tab}{v} = {fail}", f"{tab}print(\"{v} \", show({v}))"]
        if kind == 4:
            return [f"{tab}print(\"{v} \", show({self.any()}), show({fail}))"]
        if kind == 5:
            return [f"{tab}held = {self.any()}", f"{tab}held = {fail}", f"{tab}print(\"{v} \", show(held))"]
        if kind == 6:
            return [f"{tab}var {v} := []", f"{tab}{v}.append({self.any()})", f"{tab}{v}.append({fail})", f"{tab}print(\"{v} \", show({v}))"]
        if kind == 7:
            return [f"{tab}var {v} = {{\"k\": {made}, \"f\": {fail}}}", f"{tab}print(\"{v} \", show({v}))"]
        if kind == 8:
            return [f"{tab}{made}" if made.endswith(")") and not made.startswith("(") else f"{tab}same({made})", f"{tab}print(\"{v} \", show({fail}))"]
        if kind == 9:
            target = r.choice(["any_list[99]", "any_dict[\"b\"][\"x\"]", "any_thing.nothing", "nothing.x", "any_vector.q", "any_packed[99]", "any_list[0].x"])
            return [f"{tab}{target} = {self.any()}", f"{tab}print(\"{v} \", show({fail}))"]
        if kind == 10:
            return [f"{tab}if {fail}:", f"{tab}\tprint(\"{v} yes\")", f"{tab}else:", f"{tab}\tprint(\"{v} no\")"]
        if kind == 11:
            return [f"{tab}for q{self.count} in {r.randint(2, 3)}:", *self.block(tab + "\t", depth + 1)]
        if kind == 12:
            return [f"{tab}for {v} in {r.choice([fail, made if made.startswith(('[', 'table', 'plain', 'ints', 'scores', 'Packed', 'names')) else 'any_text', 'any_list'])}:", f"{tab}\tprint(\"{v} \", show({v}))", f"{tab}\tcounted += 1", f"{tab}\tif counted > 40:", f"{tab}\t\tbreak"]
        if kind == 13:
            return [f"{tab}match {self.any()}:", f"{tab}\t1, \"two\":", f"{tab}\t\tprint(\"{v} known\")", f"{tab}\tvar other{self.count}:", f"{tab}\t\tprint(\"{v} \", show(other{self.count}), show({fail}))"]
        if kind == 14:
            return [f"{tab}print(\"{v} \", show({fail} if {r.choice(['n > 2', 'any_list', fail])} else {made}), show(same({made}) == {fail}))"]
        return [f"{tab}if n > {r.randint(0, 5)}:", *self.block(tab + "\t", depth + 1), f"{tab}print(\"{v} \", show({fail}))"]

    def block(self, tab, depth):
        return [line for _ in range(self.rng.randint(1, 3)) for line in self.statement(tab, depth)]

    def function(self, i):
        chunks = [["", "", f"func risk{i}(n: int):", "\tvar any_dict = {\"a\": 1, \"b\": {\"c\": 2}}", "\tvar any_list = same([1, Vector2.ONE, \"s\"])", "\tvar any_packed = same(PackedInt32Array([1, 2]))",
                 "\tvar any_text = same(\"text\")", "\tvar any_thing = same(Thing.new())", "\tvar any_vector = same(Vector2(3, 4))", "\tvar nothing = same(null)", "\tvar thing := Thing.new()"]]
        for _ in range(self.rng.randint(3, 6)):
            chunks.append(self.statement("\t"))
        return [*chunks, [f"\treturn {self.any()}"]]

    def group(self):
        tests = [["", "func test():", '\tprint("test")'], *(["\tcounted = 0", f"\tprint(\"risk{i}: \", show(risk{i}({i})))"] for i in range(len(self.functions)))]
        return Group(self.header, [("", [HEADER.splitlines(), *tests, *(chunk for function in self.functions for chunk in function)])])


def generate(seed, index):
    return Program(seed, index).group()
