"""Random groups of scripts that use each other, for fuzz.py --scripts.

fuzz.py's own scripts are each alone. These are three to five helper scripts
and the test that uses them, depending on each other as a game's do, in
circles too: named by class_name, by a preloaded constant, or loaded as they
run; extending each other (and each other's inner classes); constants and
enums made from each other's; static variables, _static_init() and static
functions that read each other's before and after they are set; members of
each other's types, accessors, overridden methods, super, default arguments
and signals across scripts. Every initialiser prints, so the order the
scripts are loaded and set up in shows.

A script only extends, and takes constants from, those before it, and a
static function only calls those before it: a circle there is an error of
the script, or never ends. Static variables, types and preloads go both ways.

A Group is written as one text, a "#@ <file>" line before each file, with @@
where the group's own name goes, so that many can be in one project
(files()).
"""

import random
import re

FILE_MARK = "#@ "
HELPER = "g_@@_{}.notest.gd"
BASES = ["", "", "extends RefCounted", "extends Resource", "extends Node", "extends Node2D"]


class Group:
    """Files of chunks (each a list of lines), which the shrinker takes out."""

    def __init__(self, header, files):
        self.header, self.files = header, files  # files: [name or "" for the test, chunks]

    def text(self):
        return "\n".join([self.header, *(line for name, chunks in self.files for line in [FILE_MARK + name, *(line for chunk in chunks for line in chunk)])]) + "\n"

    def mutations(self):
        """Each run of chunks that can go, biggest first."""
        found = []
        for f, (_, chunks) in enumerate(self.files):
            size = len(chunks)
            while size:
                found += [(size, (f, start, size)) for start in range(0, len(chunks), size)]
                size //= 2
        found.sort(key=lambda item: -item[0])
        return [mutation for _, mutation in found]

    def apply(self, mutation):
        f, start, size = mutation
        files = [(name, list(chunks)) for name, chunks in self.files]
        del files[f][1][start:start + size]
        return Group(self.header, files)


def files(name, text):
    """{file name: source} of a Group's ``text``, its test called ``name``."""
    header, *parts = re.split(rf"(?m)^{FILE_MARK}", text.replace("@@", name.removesuffix(".gd")))
    sources = {}
    for part in parts:
        file, _, source = part.partition("\n")
        sources[file or name] = (header if not file else "") + source
    return sources


class Script:
    def __init__(self, letter, named, parent, base):
        self.letter, self.named, self.parent, self.base = letter, named, parent, base
        self.aliases = {}  # letter -> the constant preloading that script
        self.inner_parent = None


class Generator:
    seeded = "scripts"

    def __init__(self, seed, index):
        self.rng = random.Random(f"{self.seeded} {seed} {index}")
        self.header = f"# fuzz.py --scripts, seed {seed}, group {index}"
        self.scripts = []
        self.locals = 0

    def ref(self, user, script, run_time=False):
        """How ``user``'s code names ``script``'s class. ``run_time``: it may
        load it there, which gives an untyped value."""
        rng = self.rng
        if run_time and rng.random() < 0.12:
            return f'load("res://gdnc/{HELPER.format(script.letter)}")'
        if script.named and rng.random() < 0.6:
            return f"G_@@_{script.letter}"
        return user.aliases.setdefault(script.letter, f"P_{user.letter}_{script.letter}")

    def number(self, user, before, any_, run_time=True, body=False):
        """An int: a literal, a constant or an enum value of a script in
        ``before``, or (as the code runs) a static variable of any of ``any_``
        or a static function's result of one in ``before``. Outside a
        function's ``body`` the variable is read through peek_<letter>(): the
        analyzer refuses initialisers that name each other in a circle."""
        rng = self.rng
        choices = [lambda: str(rng.randint(-9, 99))]
        if before:
            choices += [lambda: f"{self.ref(user, s())}.K_{s.last.letter}", lambda: f"{self.ref(user, s())}.E_{s.last.letter}.TWO_{s.last.letter}",
                        lambda: f"{self.ref(user, s())}.LIST_{s.last.letter}[1]"]
            if run_time:
                choices += [lambda: f"{self.ref(user, s())}.calc_{s.last.letter}({rng.randint(0, 9)})", lambda: f"{self.ref(user, s())}.calc_{s.last.letter}()"]
        if any_ and run_time:
            choices += [lambda: f"{self.ref(user, a())}." + (f"s_{a.last.letter}" if body and rng.random() < 0.7 else f"peek_{a.last.letter}()")] * 2

        def picker(scripts):
            def pick():
                pick.last = rng.choice(scripts)
                return pick.last
            return pick
        s, a = picker(before), picker(any_)
        return rng.choice(choices)()

    def sum(self, user, before, any_, run_time=True):
        parts = [self.number(user, before, any_, run_time) for _ in range(self.rng.choice([1, 2, 2, 3]))]
        return " + ".join(parts)

    def text_of(self, user, any_, body=False):
        """A String of what the static variables of a script hold now."""
        script = self.rng.choice(any_)
        return f"str({self.ref(user, script)}.{self.rng.choice(['u', 'list', 'map'])}_{script.letter})" if body else f"{self.ref(user, script)}.show_{script.letter}()"

    def named_by(self, i):
        """The scripts that script ``i`` may name where a circle is allowed."""
        return [s for s in self.scripts if s is not self.scripts[i]]

    def script(self, i):
        rng, me = self.rng, self.scripts[i]
        x, before, others = me.letter, self.scripts[:i], self.named_by(i)
        lineage, up = [], me.parent
        while up is not None:
            lineage.append(up)
            up = up.parent
        maybe = lambda chance: rng.random() < chance  # noqa: E731
        typed = lambda type_: f": {type_}" if maybe(0.6) else ""  # noqa: E731
        chunks = []
        # Constants, from the scripts before this one.
        folded = lambda: self.sum(me, before, [], run_time=False)  # noqa: E731
        chunks.append([f"const K_{x}{typed('int')} = {folded()}"])
        chunks.append([f"enum E_{x} {{ ONE_{x} = {rng.randint(0, 5)}, TWO_{x}, FAR_{x} = K_{x} * 2 }}"])
        chunks.append([f"const LIST_{x} = [{rng.randint(0, 9)}, K_{x}, {folded()}]"])
        if maybe(0.5):
            chunks.append([f'const NOTE_{x} = "{x}%d" % K_{x}'])
        if maybe(0.6):
            chunks.append([f"signal told_{x}(value{typed('int')})"])
        # Statics: what each reads may not be set yet.
        chunks.append([f"static func note_{x}(what: String, value: Variant) -> Variant:", f'\tprint("{x}.", what, " = ", value)', "\treturn value"])
        chunks.append([f"static func peek_{x}() -> int:", f"\treturn s_{x}"])
        chunks.append([f"static func show_{x}() -> String:", f"\treturn str(u_{x}, list_{x}, map_{x})"])
        statics = [[f"static var s_{x}: int = note_{x}(\"s\", {self.sum(me, before, others)})"],
                   [f"static var u_{x} = note_{x}(\"u\", {rng.choice([self.sum(me, before, others), self.text_of(me, others), '[' + self.text_of(me, others) + ']'])})"],
                   [f"static var list_{x}: Array[int] = [{self.number(me, before, others)}, s_{x}]"],
                   [f"static var map_{x}{rng.choice(['', ': Dictionary', ': Dictionary[String, int]'])} = {{\"a\": {self.number(me, before, others)}, \"b\": K_{x}}}"]]
        if maybe(0.3):
            # Without an initialiser: its type's empty value, or null.
            statics.append([f"static var late_{x}{rng.choice(['', ': int', ': String', ': Array'])}"])
        rng.shuffle(statics)
        chunks += statics
        if maybe(0.6):
            body = [f'\tprint("{x} set up ", s_{x}, " ", u_{x})', f"\ts_{x} += {self.number(me, before, others, body=True)}"]
            if maybe(0.5):
                other = rng.choice(others)
                body += [f"\t{self.ref(me, other)}.s_{other.letter} += 1"]
            if maybe(0.5):
                body += [f"\tprint({self.text_of(me, others, body=True)})"]
            chunks.append(["static func _static_init() -> void:", *body])
        default = rng.choice([str(rng.randint(0, 9)), f"K_{x}", f"s_{x}", self.number(me, before, others)])
        body = [f"\treturn x * {rng.randint(1, 4)} + {self.number(me, before, others, body=True)}"]
        if maybe(0.3):
            body = [f"\ts_{x} += 1", *body]
        chunks.append([f"static func calc_{x}(x{': int' if maybe(0.8) else ''} = {default}) -> int:", *body])
        # Members, set up as each object is made.
        friend = rng.choice([s for s in self.scripts if s is me or s in others])
        chunks.append([f"var m_{x}{typed('int')} = {self.sum(me, before, others)}"])
        chunks.append([f"var peer_{x}{rng.choice(['', ': ' + self.ref(me, friend) if friend is not me else ''])} = null"])
        me.friend = friend
        if maybe(0.5):
            chunks.append([f"var p_{x}: int = {self.number(me, before, others)}:", "\tset(value):", f"\t\tp_{x} = value + {self.number(me, before, others)}", f'\t\tprint("{x}.p set ", p_{x})',
                           *rng.choice([[], ["\tget:", f"\t\treturn p_{x} + K_{x}"]])])
            me.accessor = True
        # Inner classes, extending others' too.
        inner = [s for s in before]
        me.inner_parent = rng.choice(inner) if inner and maybe(0.5) else None
        chunks.append([f"class In_{x}" + (f" extends {self.ref(me, me.inner_parent)}.In_{me.inner_parent.letter}" if me.inner_parent else "") + ":",
                       f"\tstatic var made_{x} := K_{x}" if maybe(0.4) else f"\tconst HERE_{x} = K_{x} + 1",
                       f"\tvar held_{x} = {self.number(me, before, others)}", "\tfunc tell() -> String:",
                       f"\t\treturn \"In_{x} \" + str(held_{x}, K_{x}{f', G_@@_{x}.s_{x}' if me.named else ''})" + (" + super()" if me.inner_parent and maybe(0.7) else "")])
        # Methods: act() and label() override the parent script's.
        if me.parent is None:
            chunks.append([f"func _init(start: int = {self.number(me, before, others)}) -> void:", f'\tprint("{x} made ", start, " ", m_{x})'])
        elif maybe(0.6):
            chunks.append([f"func _init(start: int = {rng.randint(0, 9)}) -> void:", f"\tsuper(start + {self.number(me, before, others)})", f'\tprint("{x} made ", start, " ", m_{x})'])
        body = [f"\tm_{x} += x", f"\treturn m_{x} + {self.number(me, before, others, body=True)}" + (" + super(x + 1)" if lineage and maybe(0.7) else "")]
        if any(f"told_{x}" in chunk[0] for chunk in chunks):
            body.insert(1, f"\ttold_{x}.emit(m_{x})")
            me.signal = True
        chunks.append(["func act(x: int = 1) -> int:", *body])
        chunks.append(["func label() -> String:", f"\treturn \"{x}\" + str(K_{x})" + (" + super.label()" if lineage and maybe(0.6) else "")])
        chunks.append([f"func heard_{x}(value) -> void:", f'\tprint("{x} heard ", value)'])
        other = rng.choice(others)
        chunks.append([f"func make_{x}(){rng.choice(['', ' -> ' + self.ref(me, other)])}:", f"\treturn {self.ref(me, other, run_time=True)}.new()"])
        chunks.append([f"func knows_{x}(other: Object) -> bool:", f"\treturn other is {self.ref(me, rng.choice(others))} or other == peer_{x}"])
        me.makes = other
        rng.shuffle(chunks) if maybe(0.3) else None
        head = []
        if me.named:
            head.append(f"class_name G_@@_{x}")
        if me.parent:
            head.append(f"extends {'G_@@_' + me.parent.letter if me.parent.named and maybe(0.6) else chr(34) + HELPER.format(me.parent.letter) + chr(34)}")
        elif me.base:
            head.append(me.base)
        preloads = [[f'const {alias} = preload("{HELPER.format(letter)}")'] for letter, alias in me.aliases.items()]
        return ([head] if head else []) + (chunks + preloads if maybe(0.2) else preloads + chunks)

    def local(self):
        self.locals += 1
        return f"v{self.locals}"

    def is_a(self, script, ancestor):
        while script is not None and script is not ancestor:
            script = script.parent
        return script is not None

    def test(self):
        """The test: what it touches first decides what is loaded first."""
        rng = self.rng
        me = Script("t", False, None, "")
        objects = []  # (variable, script)
        steps = []

        def statement():
            script = rng.choice(self.scripts)
            x, name = script.letter, self.ref(me, script, run_time=True)
            kind = rng.randrange(14)
            if kind == 0:
                return [f"print({name}.{rng.choice(['s', 'u', 'list', 'map', 'K', 'LIST'])}_{x})"]
            if kind == 1:
                return [f"print({name}.calc_{x}({rng.choice(['', '3', '-2'])}), \" \", {name}.E_{x}.FAR_{x})"]
            if kind == 2:
                return [f"{name}.s_{x} += {self.number(me, self.scripts, self.scripts, body=True)}", f"print({name}.s_{x})"]
            if kind == 3:
                return [f"{name}.list_{x}.append({self.number(me, self.scripts, self.scripts, body=True)})", f"print({name}.list_{x}, {name}.map_{x})"]
            if kind == 4:
                inner = self.local()
                return [f"var {inner} = {self.ref(me, script)}.In_{x}.new()", f"print({inner}.tell(), \" \", {inner} is {self.ref(me, script)}.In_{x})"]
            if kind == 5:
                call = self.local()
                return [f"var {call}: Callable = {self.ref(me, script)}.calc_{x}", f"print({call}.call(4), \" \", [1, 2].map({call}))"]
            if kind == 6:
                return [f"for script in [{', '.join(self.ref(me, s) for s in rng.sample(self.scripts, 2))}]:", "\tprint(script.new().label() if not script.can_instantiate() else \"can be made\")"]
            if kind <= 9 or not objects:
                made = self.local()
                ancestor = script
                while ancestor.parent is not None and rng.random() < 0.4:
                    ancestor = ancestor.parent
                type_ = rng.choice(["", f": {self.ref(me, ancestor)}"])
                objects.append((made, script))
                return [f"var {made}{type_} = {name}.new({rng.choice(['', '', '5'])})", f"print({made}.act(2), \" \", {made}.label())"]
            made, script = rng.choice(objects)
            x = script.letter
            if kind == 10:
                other = rng.choice(self.scripts)
                return [f"print(({made} as Object) is {self.ref(me, other)}, \" \", ({made} as Object) == {made}, \" \", {made}.get_script() == {self.ref(me, script)})"]
            if kind == 11 and getattr(script, "signal", False):
                heard, hearer = rng.choice(objects)
                other = self.local()
                return [f"var {other} = {heard}.heard_{hearer.letter}", f"{made}.told_{x}.connect({other})", f"print({made}.act())", f"{made}.told_{x}.disconnect({other})"]
            if kind == 12 and getattr(script, "accessor", False):
                return [f"{made}.p_{x} = {self.number(me, self.scripts, self.scripts, body=True)}", f"{made}.p_{x} += 2", f"print({made}.p_{x})"]
            fits = [other for other, kind_ in objects if other != made and self.is_a(kind_, script.friend)]
            if fits:
                # Gone again before the end: two objects holding each other leak.
                return [f"{made}.peer_{x} = {rng.choice(fits)}", f"print({made}.knows_{x}({made}), \" \", {made}.peer_{x}.label())", f"{made}.peer_{x} = null"]
            other = self.local()
            objects.append((other, script.makes))
            return [f"var {other} = {made}.make_{x}()", f"print({other}.label(), \" \", {other}.m_{script.makes.letter})"]

        for _ in range(rng.randint(8, 18)):
            steps.append(["\t" + line for line in statement()])
        ends = [[f"\tif ({made} as Object) is Node:", f"\t\t{made}.free()"] for made, _ in objects]
        preloads = [[f'const {alias} = preload("{HELPER.format(letter)}")'] for letter, alias in me.aliases.items()]
        return [*preloads, ["func test():", '\tprint("test")'], *steps, *ends]

    def group(self):
        rng = self.rng
        for i, letter in enumerate("abcde"[:rng.randint(3, 5)]):
            parent = rng.choice(self.scripts) if self.scripts and rng.random() < 0.5 else None
            self.scripts.append(Script(letter, rng.random() < 0.6, parent, "" if parent else rng.choice(BASES)))
        helpers = [(HELPER.format(script.letter), self.script(i)) for i, script in enumerate(self.scripts)]
        return Group(self.header, [("", self.test()), *helpers])


def generate(seed, index):
    return Generator(seed, index).group()
