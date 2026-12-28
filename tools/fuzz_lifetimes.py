"""Random scripts that show when each object is freed, for fuzz.py --lifetimes.

Every object prints its name as it is freed (NOTIFICATION_PREDELETE), as a
game's own clean-up code would run there. The functions make objects and hold
them in every way a script can: parameters, typed and untyped variables,
loops and their lists, containers, members, static variables, lambdas,
waiting coroutines, default arguments and temporaries passed on; and let go
of them by writing over them, leaving blocks, loops and functions early, or
quitting the game. Compiled code must free each at the same moment.

Nothing here fails: any variable may be null, so only show() reads one.
"""

import random

from fuzz_scripts import FILE_MARK

HEADER = '''extends RefCounted

signal resumed


class Told:
	var name := ""
	var child: Told
	var other
	var list: Array = []

	func _init(p_name := "unnamed", p_child: Told = null) -> void:
		name = p_name
		child = p_child

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name, " ", child != null)

	func give(value):
		return value

	func swap_child(value: Told) -> Told:
		var old := child
		child = value
		return old


class Special extends Told:
	var first: Told = Told.new("first of special")
	var number := 3
	var last = Told.new("last of special")


class Lister:
	var at := 0
	var size := 2

	func _init(p_size: int) -> void:
		size = p_size

	func _iter_init(_arg) -> bool:
		at = 0
		return at < size

	func _iter_next(_arg) -> bool:
		at += 1
		return at < size

	func _iter_get(_arg) -> Variant:
		return Told.new("listed %d" % at)

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed lister")


var member: Told
var any_member
var members: Array[Told] = []
static var shared: Told
static var shared_list = []
static var calls := 0 # Of the functions below: they call each other in loops.


static func show(value) -> String:
	if value is Told:
		return value.name
	if value is Array:
		return "[" + ", ".join(value.map(show)) + "]"
	if value is Dictionary:
		return "{" + ", ".join(value.values().map(show)) + "}"
	return type_string(typeof(value))


static func same(value):
	return value


static func same_told(value: Told) -> Told:
	return value


static func make(name: String) -> Told:
	return Told.new(name)

'''
NUMBERS = [(":=", "{n} + 1"), (":=", "{n} * 0.5"), ("=", "{n}"), ("=", "\"text %d\" % {n}"), (":=", "Vector2({n}, 1)"), (":=", "str({n})"),
           (":=", "PackedInt32Array([{n}])"), (": int =", "{n}"), ("=", "null"), (": Array[int] =", "[{n}]"), (": bool =", "{n} > 1")]


class Function:
    """One function being written: its variables in scope, by what they hold."""

    def __init__(self, program, index):
        self.program, self.index, self.rng = program, index, program.rng
        self.waits = self.rng.random() < 0.25
        self.returns = "" if self.waits else self.rng.choice(["", " -> Told", " -> Variant"])
        self.static = not self.waits and self.rng.random() < 0.15
        self.tolds, self.lists, self.tables, self.actions = [], [], [], []
        self.loops = 0
        self.lines = 0
        params = ["n: int"]
        self.takes = []
        for i in range(self.rng.randint(0, 3)):
            kind = self.rng.choice(["Told", "any", "list", "default"])
            name = f"p{i}"
            if kind == "default" or (self.takes and self.takes[-1] == "default"):
                kind = "default"
                params.append(f"{name}: Told = Told.new(\"default {name} of {index}\")")
            else:
                params.append(name + {"Told": ": Told", "any": "", "list": ": Array"}[kind])
            self.takes.append(kind)
            (self.lists if kind == "list" else self.tolds).append((name, kind != "any"))
        self.head = f"{'static ' if self.static else ''}func life{index}({', '.join(params)}){self.returns}:"
        limit = ["\tcalls += 1", "\tif calls > 12:", "\t\treturn" + (" null" if self.returns else "")]
        self.body = limit + [line for _ in range(self.rng.randint(4, 8)) for line in self.statement("\t")]
        self.body.append(f"\tprint(\"end of {index}\")")
        if self.returns:
            self.body.append(f"\treturn {self.told()}")

    def fresh(self, prefix="v"):
        self.program.count += 1
        return f"{prefix}{self.program.count}"

    def new(self):
        name = f"\"{self.fresh('o')} %d\" % n"
        forms = [f"Told.new({name})"] * 5 + [f"Told.new({name}, Told.new(\"child of {self.program.count}\"))", f"Special.new({name})"]
        return self.rng.choice([*forms, f"make({name})"])

    def told(self, depth=0):
        """An expression that gives a Told or null."""
        r = self.rng
        forms = [self.new]
        if self.tolds:
            forms += [lambda: r.choice(self.tolds)[0]] * 3
        if self.lists and depth == 0:
            name = lambda: r.choice(self.lists)[0]  # noqa: E731
            forms += [lambda: f"{name()}.pop_back()", lambda: f"{name()}.pop_front()", lambda: (lambda a: f"({a}[0] if {a}.size() > 0 else null)")(name())]
        if not self.static and depth < 2:
            forms += [lambda: f"same({self.told(depth + 1)})", lambda: f"same_told({self.told(depth + 1)})", lambda: r.choice(["member", "any_member"]),
                      lambda: f"({self.told(depth + 1)} if n % 2 == 0 else {self.told(depth + 1)})", lambda: f"{self.new()}.give({self.told(depth + 1)})",
                      lambda: f"{self.new()}.swap_child({self.told(depth + 1)})", lambda: f"[{self.told(depth + 1)}, {self.told(depth + 1)}][n % 2]", lambda: f"{self.new()}.child"]
        if depth < 2:
            forms += [lambda: "shared", lambda: f"({self.new()} as Told)", lambda: "null"]
            forms += [lambda: self.call(depth + 1)] * 2
        return r.choice(forms)()

    def call(self, depth):
        callees = [f for f in self.program.functions if f.returns and (f.static or not self.static)]
        return self.call_of(self.rng.choice(callees), depth) if callees else self.new()

    def call_of(self, callee, depth=0):
        args = ["n + 1"]
        for kind in callee.takes:
            if kind == "default" and self.rng.random() < 0.6:
                break
            args.append(self.list_of(depth + 1) if kind == "list" else self.passed(depth + 1))
        return f"life{callee.index}({', '.join(args)})"

    def passed(self, depth):
        """An argument, not a bare member: requirements.md, "Known difference: a parameter with the last reference"."""
        value = self.told(depth)
        return f"same({value})" if value in ("member", "any_member", "shared") else value

    def list_of(self, depth=0):
        if self.lists and self.rng.random() < 0.4:
            return self.rng.choice(self.lists)[0]
        return "[" + ", ".join(self.told(depth + 1) for _ in range(self.rng.randint(0, 3))) + "]"

    def looped(self):
        """A list no code in the loop can add to."""
        value = self.list_of()
        return value if value.startswith("[") else value + ".duplicate()"

    def block(self, tab):
        kept = [list(held) for held in (self.tolds, self.lists, self.tables, self.actions)]
        out = [line for _ in range(self.rng.randint(1, 4)) for line in self.statement(tab)]
        self.tolds, self.lists, self.tables, self.actions = kept
        return out

    def loop(self, tab, head, held=None):
        kept = list(self.tolds)
        if held:
            self.tolds.append(held)
        self.loops += 1
        out = [tab + head, *self.block(tab + "\t")]
        self.loops -= 1
        self.tolds = kept
        return out

    def statement(self, tab):
        r = self.rng
        self.lines += 1
        depth = len(tab)
        kinds = ["told"] * 4 + ["number"] * 3 + ["list", "write", "write", "print", "drop", "member", "ignored", "shared", "refer"]
        if depth < 4 and self.lines < 40:
            kinds += ["for", "for", "for", "range", "if", "if", "match", "while", "lambda", "table"]
        if depth > 1:
            kinds += ["return"] + (["break", "continue"] if self.loops else [])
        if self.waits:
            kinds += ["await", "await"]
        kind = r.choice(kinds)
        if kind == "number":
            sign, value = r.choice(NUMBERS)
            name = self.fresh()
            return [f"{tab}var {name} {sign} {value.format(n='n')}", f"{tab}print({name})"]
        if kind == "list":
            name, value = self.fresh(), self.list_of()
            self.lists.append((name, True))
            return [f"{tab}var {name}: Array = {value}", f"{tab}print(\"{name} \", show({name}))"]
        if kind == "table" and depth < 4:
            name = self.fresh()
            entries = ", ".join(f"\"k{i}\": {self.told(1)}" for i in range(r.randint(1, 3)))
            return [f"{tab}var {name}: Dictionary = {{{entries}}}", f"{tab}print(\"{name} \", show({name}))", f"{tab}{name}.erase(\"k0\")", f"{tab}for key in {name}:", f"{tab}\tprint(key, show({name}[key]))"]
        writable = [held for held in self.tolds if held[1] is not None]
        if kind == "write" and writable:
            name = r.choice(writable)[0]
            return [f"{tab}{name} = {self.told()}", f"{tab}print(\"{name} is \", show({name}))"]
        if kind == "print":
            return [f"{tab}print(\"shown \", {self.shown()})"]
        if kind == "drop" and self.lists:
            name = r.choice(self.lists)[0]
            return [f"{tab}{name}" + r.choice([".clear()", f".append({self.told(1)})", f".append({self.told(1)})", f".insert(0, {self.told(1)})", f" = {self.list_of()}"])]
        if kind == "member" and not self.static:
            value = self.told()
            return [r.choice([f"{tab}member = {value}", f"{tab}any_member = {value}", f"{tab}members.append({value})", f"{tab}members.clear()", f"{tab}self.any_member = {value}"])]
        if kind == "shared":
            return [r.choice([f"{tab}shared = {self.told()}", f"{tab}shared_list.append({self.told()})", f"{tab}shared_list = {self.list_of()}"])]
        if kind == "refer" and self.tolds:
            name = r.choice(self.tolds)[0]
            return [f"{tab}if {name} is Told:", f"{tab}\t{name}.{r.choice(['child', 'other'])} = {self.told()}", f"{tab}\tprint(\"set in \", {name}.name)"]
        if kind == "ignored":
            callees = [f for f in self.program.functions if f.static or not self.static]
            if callees:
                return [f"{tab}{self.call_of(r.choice(callees))}", f"{tab}print(\"called\")"]
            return [f"{tab}{self.new()}", f"{tab}print(\"ignored\")"]
        if kind == "for":
            name = self.fresh()
            form = r.choice(["typed", "any", "any", "any", "table", "lister"])
            if form == "typed":
                return self.loop(tab, f"for {name}: Told in {self.looped()}:", (name, True))
            source = self.looped() if form == "any" else self.fresh() if form == "lister" else f"{{{self.new()}: {self.told(1)}, {self.new()}: 1}}"
            # Not a temporary, as a match's value below.
            made = [f"{tab}var {source} := Lister.new({r.randint(0, 3)})"] if form == "lister" else []
            return made + self.loop(tab, f"for {name} in {source}:", (name, False))
        if kind == "range":
            name = self.fresh()
            return self.loop(tab, f"for {name} in {r.choice(['2', 'range(2)', 'range(3, 0, -1)', '[1, 2]', chr(34) + 'ab' + chr(34), 'PackedInt32Array([3, 4])'])}:")
        if kind == "while":
            name = self.fresh()
            body = self.loop(tab, f"while {name} < {r.randint(1, 3)}:")
            return [f"{tab}var {name} := 0", body[0], f"{tab}\t{name} += 1", *body[1:]]
        if kind == "if":
            out = [f"{tab}if n % {r.randint(2, 3)} == {r.randint(0, 1)}:", *self.block(tab + "\t")]
            return out + ([f"{tab}else:", *self.block(tab + "\t")] if r.random() < 0.4 else [])
        if kind == "match":
            a, b = self.fresh(), self.fresh()
            kept = list(self.tolds)
            self.tolds += [(a, None), (b, None)]  # A match's variables are read only.
            first = self.block(tab + "\t\t")
            self.tolds = kept
            subject = self.fresh()  # Not a temporary: requirements.md, "Known difference: an object only a `match` or a loop without a pass holds".
            return [f"{tab}var {subject} = {self.list_of()}", f"{tab}match {subject}:", f"{tab}\t[var {a}, var {b}]:", *first, f"{tab}\t_:", *self.block(tab + "\t\t")]
        if kind == "lambda" and not self.waits:
            name, given = self.fresh(), self.fresh()
            outer = (self.loops, self.returns)
            kept = [list(held) for held in (self.tolds, self.lists)]
            self.loops, self.returns = 0, " -> Variant"
            self.tolds = [*self.tolds, (given, True)]
            body = self.block(tab + "\t")
            result = self.told(1)
            self.loops, self.returns = outer
            self.tolds, self.lists = kept
            out = [f"{tab}var {name} := func({given}: Told) -> Variant:", *body, f"{tab}\treturn {result}", f"{tab}print(\"lambda gave \", show({name}.call({self.passed(1)})))"]
            # A list of its own: requirements.md, "Known difference: a lambda in a list it holds".
            return out + r.choice([[], [f"{tab}{name} = Callable()"], [f"{tab}shared_list = [{name}]"]])
        if kind == "return":
            return [f"{tab}if n % {r.randint(1, 3)} == 0:", f"{tab}\treturn" + (f" {self.told()}" if self.returns else "")]
        if kind in ("break", "continue"):
            return [f"{tab}if n % {r.randint(1, 3)} == 0:", f"{tab}\t{kind}"]
        if kind == "await":
            return [f"{tab}await resumed", f"{tab}print(\"resumed {self.index}\")"]
        name, value = self.fresh(), self.told()
        typed = r.random() < 0.5
        self.tolds.append((name, typed))
        return [f"{tab}var {name}{': Told' if typed else ''} = {value}", f"{tab}print(\"{name} \", show({name}))"]

    def shown(self):
        name = self.rng.choice(self.tolds)[0] if self.tolds else "null"
        return f"show({name})"


class Program:
    def __init__(self, seed, index):
        self.rng = random.Random(f"lifetimes {seed} {index}")
        self.header = f"# fuzz.py --lifetimes, seed {seed}, script {index}"
        self.count = 0
        self.functions = []
        for i in range(self.rng.randint(4, 7)):
            self.functions.append(Function(self, i))

    def test(self):
        waits = any(f.waits for f in self.functions)
        for function in self.functions:
            for n in range(3):
                args = [str(n), *("[Told.new(\"given a\"), Told.new(\"given b\")]" if kind == "list" else f"Told.new(\"given {i}\")" for i, kind in enumerate(function.takes) if kind != "default")]
                yield from ["calls = 0", f"print(\"--- {function.index} with {n}\")", f"life{function.index}({', '.join(args)})", *(["for i in 12:", "\tresumed.emit()"] if waits else [])]


def generate(seed, index):
    """The script's parts: its header, functions as (head, body lines) and test()'s lines."""
    program = Program(seed, index)
    return (f"{program.header}\n{FILE_MARK}\n{HEADER.rstrip()}", [(f.head, [line[1:] for line in f.body]) for f in program.functions], list(program.test()))
