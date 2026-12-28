"""Random small projects of scripts, resources and scenes, for fuzz.py --resources.

fuzz_scripts.py's groups are scripts alone. These are what a game's files are:
scripts of resources and of nodes, the .tres files and .tscn scenes made of
them, and the test that loads, copies, saves and instantiates those. Exported
properties hold numbers, enums, other resources (in files of their own or
within the file), typed arrays and dictionaries of them, nodes and scenes;
scripts preload files, and read them in constants, static variables, setters,
_init(), _ready() and @onready, and keep typed containers of engine classes and
of scripts in constants and static variables, empty, of nulls or of resources
they load(); in some a script keeps such a static list of resources whose own
script finds itself in it; scenes hold instances of other scenes,
inherit from them and connect signals. Whatever runs as something loads
prints, so the order files are loaded, and properties set, in shows.

The files are in an order, each using those before it. In some projects
(CIRCLE) scripts also name classes after them, and one preloads a file after
it, its own resource or scene included: that file is then read while it is loading. What such a constant
holds during the load differs by design (docs/debugging.md, "A resource whose
script preloads that same resource"), so code that runs in a load only checks
that it is the resource or null, and the test reads it once all is loaded.
A resource whose own script is the one that preloads it (OWN) loads without
that script in Godot: of those projects only a crash or a hang counts.

Written as fuzz_scripts.Group, which fuzz.py runs and shrinks.
"""

import random
from collections import namedtuple

from fuzz_scripts import Group

CIRCLE = "# Loads in circles."
OWN = "# A script preloads a resource with that script."
SCRIPT, RESOURCE, SCENE = "g_@@_{}.notest.gd", "g_@@_{}.notest.tres", "g_@@_{}.notest.tscn"
NODES = ["Node", "Node2D", "Node3D"]
ELEMENTS = ["Resource", "Resource", "Gradient", "Material", "Node"]  # Engine classes of typed containers.

Property = namedtuple("Property", "name kind of")  # ``of``: the script a resource must have, or None


class File:
    """A script ("resource script", "node script"), "resource" or "scene"."""

    def __init__(self, kind, name, script=None, named=False, base=""):
        self.kind, self.name, self.script, self.named, self.base = kind, name, script, named, base  # script: its own, or its parent's
        self.properties, self.aliases = [], {}
        self.signal = self.parent_scene = None

    def path(self):
        return "res://gdnc/" + (RESOURCE if self.kind == "resource" else SCENE if self.kind == "scene" else SCRIPT).format(self.name)

    def lineage(self):
        """The script and those it extends."""
        script, found = self, []
        while script is not None:
            found.append(script)
            script = script.script
        return found

    def all_properties(self):
        return [property_ for script in self.lineage() for property_ in script.properties]


class Generator:
    def __init__(self, seed, index):
        self.rng = random.Random(f"resources {seed} {index}")
        self.circle = self.rng.random() < 0.35
        self.header = f"# fuzz.py --resources, seed {seed}, project {index}." + (f"\n{CIRCLE}" if self.circle else "")
        self.files, self.locals = [], 0

    def maybe(self, chance):
        return self.rng.random() < chance

    def local(self):
        self.locals += 1
        return f"v{self.locals}"

    # Scripts.

    def ref(self, user, file):
        """How ``user``'s code names a script's class, or a file's constant."""
        if file.named and self.maybe(0.6):
            return f"G_@@_{file.name}"
        return user.aliases.setdefault(file.name, (f"P_{user.name}_{file.name}", file))[0]

    def number(self, user, before):
        """An int from the files in ``before``."""
        rng = self.rng
        choices = [lambda: str(rng.randint(-9, 99))]
        scripts = [file for file in before if "script" in file.kind]
        resources = [file for file in before if file.kind == "resource"]
        if scripts:
            script = rng.choice(scripts)
            choices += [lambda: f"{self.ref(user, script)}.K_{script.name}", lambda: f"{self.ref(user, script)}.s_{script.name}",
                        lambda: f"{self.ref(user, script)}.calc_{script.name}({rng.randint(0, 9)})"]
        if resources:
            resource = rng.choice(resources)
            owner = rng.choice(resource.script.lineage())
            choices += [lambda: f"{self.ref(user, resource)}.power_{owner.name}", lambda: f"{self.ref(user, resource)}.count_{owner.name}()"] * 2
        return rng.choice(choices)()

    def during_load(self, user, before, after):
        """A statement for code that runs as something loads."""
        if after and self.maybe(0.6):
            file = self.rng.choice(after)
            constant = self.ref(user, file)
            seen = constant if self.maybe(0.5) else f"HELD_{user.name}[0]" if user.held is file else constant
            return f'print("{user.name} sees {file.name} ", {seen} == null or {seen} is {"PackedScene" if file.kind == "scene" else "Resource"})'
        return f'print("{user.name} reads ", {self.number(user, before)})'

    def script(self, me, before, after):
        rng, x, node = self.rng, me.name, me.kind == "node script"
        parent = me.script
        kin = [file for file in before if file.kind == "resource script"]
        files = [file for file in before if file.kind in ("resource", "scene")]
        me.held = rng.choice(after) if after and self.maybe(0.6) else rng.choice(files) if files and self.maybe(0.5) else None
        chunks = [[f"const K_{x} = {rng.randint(1, 20)}"], [f"enum Mode_{x} {{ OFF_{x}, ON_{x}, FAR_{x} = 7 }}"]]
        if me.held:
            chunks.append([f"const HELD_{x} = [{self.ref(me, me.held)}, K_{x}]"])
        chunks.append([f"static var s_{x}: int = note_{x}({self.number(me, before)})"])
        chunks.append([f"static func note_{x}(value: int) -> int:", f'\tprint("{x}.s = ", value)', "\treturn value"])
        chunks.append([f"static func calc_{x}(x: int) -> int:", f"\treturn x * {rng.randint(1, 4)} + {self.number(me, before)}"])
        if self.maybe(0.4):
            chunks.append(["static func _static_init() -> void:", f'\tprint("{x} set up ", s_{x})', "\t" + self.during_load(me, before, after)])
        kept = self.kept if self.kept and self.kept[0] is me else None
        if self.kept and self.kept[1].script is me:
            keeper = self.kept[0]
            chunks.append([f"func place_{x}() -> int:", f"\tvar all: Variant = {self.ref(me, keeper)}.all_{keeper.name}", "\treturn (all if all is Array else all.values()).find(self)"])
        me.lists = kept is not None or self.maybe(0.6)
        if me.lists:
            chunks += self.typed_lists(me, kin, [file for file in files if file.kind == "resource"])
        # Properties, of which power always has a setter.
        setter = [f'\t\tprint("{x}.power set ", power_{x})'] + (["\t\t" + self.during_load(me, before, after)] if self.maybe(0.6) else [])
        chunks.append([f"@export var power_{x}: int = {self.number(me, before)}:", "\tset(value):", f"\t\tpower_{x} = value + {rng.randint(0, 3)}", *setter,
                       *(["\tget:", f"\t\treturn power_{x} * 2"] if self.maybe(0.3) else [])])
        me.properties.append(Property(f"power_{x}", "int", None))
        shown = [f"power_{x}"]
        kinds = ["String", "Color", "Vector2", "mode", "packed", "ramp", "next", "next", "items", "items", "table"] + (["node", "node", "scene", "path"] if node else [])
        for kind in sorted(set(rng.sample(kinds, rng.randint(2, 6)))):
            name, of = f"{kind.lower()}_{x}", None
            show = name
            if kind in ("String", "Color", "Vector2"):
                line = f"{name}: {kind} = " + {"String": f'"{x}"', "Color": "Color(1, 0.5, 0)", "Vector2": "Vector2(1, 2)"}[kind]
            elif kind == "mode":
                line = f"{name}: Mode_{x} = Mode_{x}.ON_{x}"
            elif kind == "packed":
                line = f"{name}: PackedInt32Array = [1, 2]"
            elif kind == "ramp":
                line, show = f"{name}: Gradient", f"{name}.get_point_count() if {name} != null else -1"
            elif kind == "path":
                line = f'{name}: NodePath = ^".."'
            elif kind == "node":
                line, show = f"{name}: Node", f"{name}.name if {name} != null else &\"no node\""
            elif kind == "scene":
                line, show = f"{name}: PackedScene", f"{name} != null"
            else:
                of = rng.choice(kin) if kin and self.maybe(0.7) else None
                type_ = self.ref(me, of) if of else "Resource"
                default = [file for file in files if file.kind == "resource" and (of is None or of in file.script.lineage())]
                default = self.ref(me, rng.choice(default)) if default and self.maybe(0.4) else None
                if kind == "next":
                    line, show = f"{name}: {type_}" + (f" = {default}" if default else ""), f"{name}.summary() if {name} != null else \"none\""
                elif kind == "items":
                    line = f"{name}: Array[{type_}] = [{default or ''}]"
                    show = f"{name}.map(func(item): return item.summary() if item != null else \"none\")"
                else:
                    line = f"{name}: Dictionary{rng.choice(['', f'[String, {type_}]'])} = {{{f'{chr(34)}d{chr(34)}: {default}' if default else ''}}}"
                    show = f"{name}.keys(), {name}.values().map(func(item): return item.summary() if item != null else \"none\")"
            chunk = [f"@export var {line}"]
            if self.maybe(0.35):
                chunk = [chunk[0] + ":", "\tset(value):", f"\t\t{name} = value", f'\t\tprint("{x}.{kind} set ", {"value.size()" if kind in ("items", "table", "packed") else "value != null"})']
            chunks.append(chunk)
            me.properties.append(Property(name, "table typed" if kind == "table" and "[String" in line else kind, of))
            shown.append(show)
        if self.maybe(0.5):
            chunks.append([f"var plain_{x} = {self.number(me, before)}"])
            shown.append(f"plain_{x}")
        chunks.append([f"func count_{x}() -> int:", f"\treturn power_{x} + {self.number(me, before)}"])
        chunks.append(["func summary() -> String:", f'\treturn str("{x}(", ' + ', ", ", '.join(shown) + ', ")")' + (" + super()" if parent else "")])
        if after:
            chunks.append([f"func later_{x}() -> Array:", f"\tvar later = {self.ref(me, rng.choice(after))}", "\treturn [later != null, later.get_script() != null]"])
        named = [file for file in self.files if file.named and file not in before and file is not me]
        if self.circle and named and self.maybe(0.6):
            # As a bullet's script names the class that preloads the bullet.
            chunks.append([f"func knows_{x}(other: Variant) -> bool:", f"\treturn other is G_@@_{rng.choice(named).name}"])
        if self.maybe(0.6):
            chunks.append(["func _init() -> void:", f'\tprint("{x} init ", power_{x})', "\t" + self.during_load(me, before, after)])
        if node:
            if self.maybe(0.5):
                chunks.append([f"@onready var first_{x} = get_child(0).name if get_child_count() > 0 else &\"none\"", f"@onready var ready_{x} = {self.number(me, before)}"])
            if self.maybe(0.4):
                chunks.append(["func _enter_tree() -> void:", f'\tprint("{x} enters ", name, " ", power_{x})'])
            me.signal = f"told_{x}"
            chunks.append([f"signal told_{x}(value: int)"])
            chunks.append([f"func heard_{x}(value: int) -> void:", f'\tprint("{x} heard ", value)', f"\tpower_{x} += value"])
            body = [f'\tprint("{x} ready ", name, " ", summary())', f"\ttold_{x}.emit({rng.randint(1, 9)})"]
            scenes = [file for file in files if file.kind == "scene"]
            if scenes and self.maybe(0.4):
                body += [f"\tvar made := ({self.ref(me, rng.choice(scenes))} as PackedScene).instantiate()", '\tmade.name = "Made"', "\tadd_child(made)"]
            chunks.append(["func _ready() -> void:", *(["\tsuper()"] if parent else []), *body])
        rng.shuffle(chunks) if self.maybe(0.3) else None
        head = [f"class_name G_@@_{x}"] if me.named else []
        head.append("extends " + (me.base if parent is None else f"G_@@_{parent.name}" if parent.named and self.maybe(0.6) else f'"{parent.path()}"'))
        return [head, *self.constants(me), *chunks]

    def typed_lists(self, me, kin, resources):
        """A constant and a static variable, each a typed container, and what they hold."""
        rng, x, chunks, shown = self.rng, me.name, [], []
        for name, static in (("KEPT", False), ("all", True)):
            kept = self.kept[1] if static and self.kept and self.kept[0] is me else None
            of = kept.script if kept else rng.choice(kin) if kin and self.maybe(0.6) else None
            type_ = self.ref(me, of) if of else rng.choice(ELEMENTS)
            fits = [file for file in resources if type_ == "Resource" or of and of in file.script.lineage()]
            values = [f'load("{kept.path()}")'] if kept else []
            for _ in range(rng.randint(0, 3)):
                file = rng.choice(fits) if fits and self.maybe(0.7) else None
                values.append("null" if file is None else f'load("{file.path()}")' if static and self.maybe(0.7) else self.ref(me, file))
            table = self.maybe(0.4)
            kind = f"Dictionary[String, {type_}]" if table else f"Array[{type_}]"
            held = "{" + ", ".join(f'"{i}": {value}' for i, value in enumerate(values)) + "}" if table else f"[{', '.join(values)}]"
            chunks.append([f"{'static var' if static else 'const'} {name}_{x}: {kind} = {held}"])
            chunks.append([f"static func takes_{name}_{x}(held: {kind}) -> int:", "\treturn held.size()"])
            part = "typed_value" if table else "typed"
            shown += [f"takes_{name}_{x}({name}_{x})", f"{name}_{x}.get_{part}_class_name()", f"{name}_{x}.get_{part}_script() != null",
                      f'{name}_{x}{".values()" if table else ""}.map(func(item): return item.resource_path.get_file() if item is Resource else "none")']
        return [*chunks, [f"static func lists_{x}() -> Array:", f"\treturn [{', '.join(shown)}]"]]

    def constants(self, me):
        return [[f'const {alias} = preload("{file.path()}")'] for alias, file in me.aliases.values()]

    # Resources and scenes: sections of text, each property a chunk of its own.

    def external(self, uses, file):
        return f'ExtResource("{uses.setdefault(file.name, (str(len(uses) + 1), file))[0]}")'

    def value(self, property_, before, uses, subs, depth=0):
        """``property_``'s value as text, or None to leave it out."""
        rng, kind = self.rng, property_.kind
        if kind == "int":
            return str(rng.randint(-20, 50))
        if kind in ("String", "Color", "Vector2", "mode", "packed", "path"):
            return {"String": f'"text {rng.randint(0, 9)}"', "Color": f"Color(0.25, 0, {rng.choice([0, 1])}, 1)", "Vector2": f"Vector2({rng.randint(0, 9)}, -1.5)", "mode": rng.choice(["0", "7"]),
                    "packed": rng.choice(["PackedInt32Array()", "PackedInt32Array(4, 5, 6)"]), "path": 'NodePath("..")'}[kind]
        if kind == "ramp":
            subs.append([[f'[sub_resource type="Gradient" id="s{len(subs)}"]'], ["offsets = PackedFloat32Array(0, 0.5, 1)", "colors = PackedColorArray(0, 0, 0, 1, 1, 0, 0, 1, 1, 1, 1, 1)"]])
            return f'SubResource("s{len(subs) - 1}")'
        if kind == "scene":
            scenes = [file for file in before if file.kind == "scene"]
            return self.external(uses, rng.choice(scenes)) if scenes else None

        def one():
            fits = [file for file in before if file.kind == "resource" and (property_.of is None or property_.of in file.script.lineage())]
            scripts = [file for file in before if file.kind == "resource script" and (property_.of is None or property_.of in file.lineage())]
            if fits and self.maybe(0.5):
                return self.external(uses, rng.choice(fits))
            if depth > 1 or not scripts:
                return "null"
            script = rng.choice(scripts)
            body = self.assignments(script, before, uses, subs, depth + 1)
            subs.append([[f'[sub_resource type="Resource" id="s{len(subs)}"]'], [f"script = {self.external(uses, script)}"], *([["resource_local_to_scene = true"]] if self.maybe(0.3) else []), *body])
            return f'SubResource("s{len(subs) - 1}")'
        if kind == "next":
            return one()
        type_ = self.external(uses, property_.of) if property_.of else '"Resource"'
        type_ = type_.strip('"')
        if kind == "items":
            return f"Array[{type_}]([{', '.join(one() for _ in range(rng.randint(0, 3)))}])"
        entries = "{" + ", ".join(f'"{key}": {one()}' for key in "pqr"[:rng.randint(0, 3)]) + "}"
        return f"Dictionary[String, {type_}]({entries})" if kind == "table typed" else entries

    def assignments(self, script, before, uses, subs, depth=0):
        found = []
        for property_ in script.all_properties():
            if property_.kind != "node" and self.maybe(0.75):
                value = self.value(property_, before, uses, subs, depth)
                if value is not None:
                    found.append([f"{property_.name} = {value}"])
        return found

    def externals(self, uses):
        return [[f'[ext_resource type="{"PackedScene" if file.kind == "scene" else "Resource" if file.kind == "resource" else "Script"}" path="{file.path()}" id="{id_}"]'] for id_, file in uses.values()]

    def resource(self, me, before):
        uses, subs = {}, []
        body = [["[resource]"], [f"script = {self.external(uses, me.script)}"], *self.assignments(me.script, before, uses, subs)]
        script_class = f' script_class="G_@@_{me.script.name}"' if me.script.named else ""
        return [[f'[gd_resource type="Resource"{script_class} format=3]'], *self.externals(uses), *(chunk for sub in subs for chunk in sub), *body]

    def scene(self, me, before):
        rng, uses, subs = self.rng, {}, []
        scripts = [file for file in before if file.kind == "node script"]
        scenes = [file for file in before if file.kind == "scene"]
        nodes = []  # (path from the root, script or None, header, lines)
        if me.parent_scene:
            nodes.append((".", me.script, f'[node name="Root" instance={self.external(uses, me.parent_scene)}', [[f"power_{me.script.name} = {rng.randint(0, 50)}"]]))
        else:
            nodes.append((".", me.script, f'[node name="Root" type="{me.script.lineage()[-1].base}"', [[f"script = {self.external(uses, me.script)}"], *self.assignments(me.script, before, uses, subs)]))
        for i in range(rng.randint(0, 3)):
            under = rng.choice(nodes)[0] if self.maybe(0.4) else "."
            # Not the parent scene's names.
            name = f"{me.name.upper()}N{i}"
            path, kind = (name if under == "." else f"{under}/{name}"), rng.random()
            head = f'[node name="{name}" '
            if scenes and kind < 0.35:
                scene = rng.choice(scenes)
                nodes.append((path, scene.script, f'{head}parent="{under}" instance={self.external(uses, scene)}', [[f"power_{scene.script.name} = {rng.randint(0, 50)}"]] if self.maybe(0.6) else []))
            elif kind < 0.8:
                script = rng.choice(scripts)
                nodes.append((path, script, f'{head}type="{script.lineage()[-1].base}" parent="{under}"', [[f"script = {self.external(uses, script)}"], *self.assignments(script, before, uses, subs)]))
            else:
                nodes.append((path, None, f'{head}type="{rng.choice(NODES)}" parent="{under}"', []))
        body = []
        for path, script, head, lines in nodes:
            links = [property_.name for property_ in script.all_properties() if property_.kind == "node" and self.maybe(0.8)] if script and "instance=" not in head else []
            up = "" if path == "." else "/".join([".."] * (path.count("/") + 1))
            for name in links:
                other = rng.choice(nodes)[0]
                lines = [*lines, [f'{name} = NodePath("{"/".join(part for part in (up, "" if other == "." else other) if part) or "."}")']]
            body += [[head + (f' node_paths=PackedStringArray({", ".join(chr(34) + name + chr(34) for name in links)})' if links else "") + "]"], *lines]
        scripted = [(path, rng.choice(script.lineage())) for path, script, _, _ in nodes if script]
        for _ in range(rng.randint(0, 2)):
            (sender, script), (hearer, other) = rng.choice(scripted), rng.choice(scripted)
            if sender == hearer and any(path == sender and "instance=" in head for path, _, head, _ in nodes):
                continue  # That scene may connect it already.
            line = f'[connection signal="{script.signal}" from="{sender}" to="{hearer}" method="heard_{other.name}"]'
            if [line] not in body:
                body.append([line])
        return [["[gd_scene format=3]"], *self.externals(uses), *(chunk for sub in subs for chunk in sub), *body]

    # The test.

    def test(self):
        rng, me = self.rng, File("test", "t")
        resources = [file for file in self.files if file.kind == "resource"]
        scenes = [file for file in self.files if file.kind == "scene"]
        scripts = [file for file in self.files if file.kind == "resource script"]
        steps, nodes, made = [], [], []

        def loaded(file):
            path = file.path()
            kind = rng.random()
            if kind < 0.35:
                return [], self.ref(me, file)
            if kind < 0.6:
                return [], f'load("{path}")'
            if kind < 0.75:
                if any(script.later for script in file.script.lineage()):
                    return [], f'load("{path}")'  # Godot's constant is an empty scene for good (docs/debugging.md).
                return [], f'ResourceLoader.load("{path}", "", ResourceLoader.CACHE_MODE_IGNORE)'
            # Asked for before the pool's thread starts, this thread loads it,
            # and Godot may crash at exit (clear_thread_load_tasks()).
            return [f'ResourceLoader.load_threaded_request("{path}")',
                    f'while ResourceLoader.load_threaded_get_status("{path}") == 1: OS.delay_msec(1)'], f'ResourceLoader.load_threaded_get("{path}")'

        def statement():
            kind = rng.randrange(12)
            if made and kind < 5:
                thing, script = rng.choice(made)
                other = self.local()
                if kind == 0:
                    return [f"var {other} = {thing}.duplicate({rng.choice(['', 'true'])})", f"{other}.power_{script.name} += 1", f"print({other}.summary(), \" \", {thing}.summary())", f"print({other}.get_script() == {thing}.get_script())"]
                if kind == 1:
                    file = f"user://g_@@_{other}.{rng.choice(['tres', 'res'])}"
                    return [f'print(ResourceSaver.save({thing}, "{file}"))', f'var {other} = ResourceLoader.load("{file}", "", ResourceLoader.CACHE_MODE_IGNORE)', f"print({other}.summary(), \" \", {other} is {self.ref(me, script)})", f'DirAccess.remove_absolute("{file}")']
                if kind == 2:
                    return [f"{thing}.power_{script.name} = {self.number(me, self.files)}", f"print({thing}.count_{script.name}())"]
                if kind == 3 and self.circle:
                    owner = rng.choice([file for file in script.lineage() if file.later] or [None])
                    if owner:
                        return [f"print({thing}.later_{owner.name}())"]
                return [f"print({thing} is {self.ref(me, rng.choice(scripts))}, \" \", {thing}.resource_path.get_file())"]
            if nodes and kind < 7:
                thing = rng.choice(nodes)
                if kind == 5:
                    pack, again = self.local(), self.local()
                    nodes.append(again)
                    return [f"var {pack} := PackedScene.new()", f"print({pack}.pack({thing}))", f"var {again} = {pack}.instantiate()", f"print(tree({again}))"]
                return [f'Engine.get_main_loop().root.get_node("FeatureAutoload").add_child({thing})', f"print(tree({thing}))", f"{thing}.get_parent().remove_child({thing})"]
            if kind == 7:
                script, thing = rng.choice(scripts), self.local()
                made.append((thing, script))
                return [f"var {thing} = {self.ref(me, script)}.new()", f"print({thing}.summary())"]
            if self.kept and self.maybe(0.15):
                return [f'print({self.ref(me, self.kept[1])}.place_{self.kept[1].script.name}(), " ", {self.ref(me, self.kept[0])}.lists_{self.kept[0].name}())']
            listing = [file for file in self.files if "script" in file.kind and file.lists]
            if kind == 8 and listing and self.maybe(0.7):
                file = rng.choice(listing)
                return [f"print({self.ref(me, file)}.lists_{file.name}())"]
            if kind == 8:
                return [f"print({self.number(me, self.files)})"]
            if kind == 9:
                file = rng.choice(resources)
                return [f'print(load("{file.path()}") == {self.ref(me, file)})']
            if kind == 10:
                file, thing = rng.choice(resources), self.local()
                before, value = loaded(file)
                made.append((thing, file.script))
                return [*before, f"var {thing} = {value}", f"print({thing}.summary())"]
            file, thing = rng.choice(scenes), self.local()
            before, value = loaded(file)
            nodes.append(thing)
            return [*before, f"var {thing} = {value}.instantiate()", f"print(tree({thing}))"]

        for _ in range(rng.randint(8, 16)):
            steps.append(["\t" + line for line in statement()])
        ends = [[f"\t{thing}.free()"] for thing in nodes]
        if any("load_threaded_request" in line for step in steps for line in step):
            ends.append(["\tOS.delay_msec(100) # Godot may crash quitting as the pool ends a load."])
        tree = ["func tree(node: Node) -> String:", '\tvar text := str(node.name, ":", node.get_class(), node.summary() if node.get_script() != null else "")',
                "\tfor child in node.get_children():", '\t\ttext += " [" + tree(child) + "]"', "\treturn text"]
        return [*self.constants(me), tree, ["func test():", '\tprint("test")'], *steps, *ends]

    def group(self):
        rng = self.rng
        kinds = ["resource script", "resource", "node script", "scene"]
        for _ in range(rng.randint(2, 5)):
            kinds.insert(rng.randint(1, len(kinds)), rng.choice(["resource script", "resource", "resource", "node script", "scene"]))
        counts = {}
        for kind in kinds:
            if kind == "scene" and not any(file.kind == "node script" for file in self.files):
                kind = "node script"
            letter = {"resource script": "a", "node script": "n", "resource": "r", "scene": "s"}[kind]
            counts[letter] = counts.get(letter, 0) + 1
            name = f"{letter}{counts[letter]}"
            of = [file for file in self.files if file.kind == {"resource": "resource script", "scene": "node script"}.get(kind, kind)]
            if "script" in kind:
                file = File(kind, name, rng.choice(of) if of and self.maybe(0.4) else None, self.maybe(0.6), "Resource" if kind == "resource script" else rng.choice(NODES))
            else:
                file = File(kind, name, rng.choice(of))
                parents = [other for other in self.files if other.kind == "scene"]
                if kind == "scene" and parents and self.maybe(0.3):
                    file.parent_scene = rng.choice(parents)
                    file.script = file.parent_scene.script
            self.files.append(file)
        # One constant that points back: Godot fails to load most projects with more.
        looping, target = None, None
        if self.circle:
            target = rng.choice([file for file in self.files if file.kind in ("resource", "scene")])
            looping = rng.choice(target.script.lineage())
            if target.kind == "resource":
                self.header += f"\n{OWN}"
        # A script's static list of resources whose script uses the list: (the script, one of the resources).
        self.kept = None
        pairs = [(file, other) for i, other in enumerate(self.files) if other.kind == "resource" for file in self.files[i + 1:] if "script" in file.kind and other.script not in file.lineage()]
        if pairs and not self.circle and self.maybe(0.4):
            self.kept = rng.choice(pairs)
            self.header += f"\n{CIRCLE}"
        written = []
        for i, file in enumerate(self.files):
            before = self.files[:i]
            if "script" in file.kind:
                file.later = file is looping
                chunks = self.script(file, before, [target] if file.later else [])
            else:
                chunks = self.resource(file, before) if file.kind == "resource" else self.scene(file, before)
            written.append((file.path().removeprefix("res://gdnc/"), chunks))
        # conformance.needed_helpers() finds scripts by name, in scripts only.
        names = "".join(f"\n# Uses {name}." for name, _ in written if name.endswith(".gd"))
        return Group(self.header + names, [("", self.test()), *written])


def generate(seed, index):
    return Generator(seed, index).group()
