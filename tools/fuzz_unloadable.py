"""Random groups of scripts of which some cannot load, for fuzz.py --unloadable.

The groups of fuzz_scripts.py, with one or two scripts that name a class only
the editor has, as many add-ons' scripts do: in a function, a type, an inner
class or `extends`. Such a script does not load in an exported game, and what
the others then find of it (nothing, a constant, an error), and which of them
fail with it, is what these compare.

Each step of the test is a function of its own, so that the error one ends
with does not hide the next, and the test itself is loaded by another script,
as it may fail too. No script names one after it: what a circle finds of a
script still loading differs by design (fuzz.py, UNCOMPILED). Only the first
script, which always loads, names itself: Godot fails the first script that
extends a failed one naming itself in another way than the next
(docs/debugging.md). For the same reason at most one script extends a failed
one, and no inner class extends one of those.
"""

import re

import fuzz_scripts

# What makes a script fail in an exported game; {x} is its letter.
FAILS = {
    "a singleton": ["static func editor_{x}():", "\treturn EditorInterface.get_base_control()"],
    "a singleton in a method": ["func ask_{x}():", "\tif Engine.is_editor_hint():", "\t\tEditorInterface.save_scene()"],
    "a member's type": ["var plugin_{x}: EditorPlugin"],
    "a static variable's type": ["static var plugins_{x}: Array[EditorPlugin] = []"],
    "a parameter's type": ["func take_{x}(_plugin: EditorPlugin) -> int:", "\treturn 1"],
    "a test": ["static func is_plugin_{x}(value: Object) -> bool:", "\treturn value is EditorPlugin"],
    "an inner class": ["class Editor_{x} extends EditorPlugin:", "\tvar held := 1"],
    "a base": None,  # extends EditorScript, in place of its own base
}


class Generator(fuzz_scripts.Generator):
    seeded = "unloadable"

    def __init__(self, seed, index):
        super().__init__(seed, index)
        self.header = f"# fuzz.py --unloadable, seed {seed}, group {index}"
        self.failing = {}  # letter -> its key in FAILS

    def named_by(self, i):
        return self.scripts[:i] or [self.scripts[i]]

    def script(self, i):
        x = self.scripts[i].letter
        if not self.failing:
            count = self.rng.choice([1, 1, 2])
            self.failing = {script.letter: self.rng.choice([key for key in FAILS if FAILS[key] or script.parent is None]) for script in self.rng.sample(self.scripts[1:], count)}
            extended = False
            self.partial = set(self.failing)  # The letters of the scripts that fail or extend one that does.
            for script in self.scripts:
                if script.parent and script.parent.letter in self.partial:
                    if extended:
                        script.parent = None
                    else:
                        self.partial.add(script.letter)
                        extended = True
        fails = self.failing.get(x)
        if fails == "a base":
            self.scripts[i].base = "extends EditorScript"
        chunks = super().script(i)
        inner = self.scripts[i].inner_parent
        if inner and inner.letter in self.partial:
            chunks = [[re.sub(rf" extends \S+\.In_{inner.letter}:$", ":", line).replace(" + super()", "") for line in chunk] if chunk[0].startswith("class In_") else chunk for chunk in chunks]
        if i:
            chunks = [[line.replace(f", G_@@_{x}.s_{x}", "") for line in chunk] for chunk in chunks]
        if fails and FAILS[fails]:
            chunks.append([line.format(x=x) for line in FAILS[fails]])
        return chunks

    def test(self):
        chunks = super().test()
        start = next(i for i, chunk in enumerate(chunks) if chunk[0] == "func test():")
        members, calls, functions = [], [], []
        for i, step in enumerate(chunks[start + 1:]):
            body = []
            for line in step:
                made = re.match(r"\tvar (v\d+)(: [^=]+?)? = (.*)", line)
                if made:  # The steps after it use it too.
                    members.append([f"var {made[1]}{made[2] or ''}"])
                    line = f"\t{made[1]} = {made[3]}"
                body.append(line)
            calls.append([f"\tstep{i}()"])
            functions.append([f"func step{i}():", f'\tprint("step {i}")', *body])
        return [*chunks[:start], *members, chunks[start], *calls, *functions]

    def group(self):
        group = super().group()
        (_, test), *helpers = group.files
        name = fuzz_scripts.HELPER.format("t")
        wrapper = [["func test():", f'\tvar script = load("res://gdnc/{name}")', "\tprint(script.can_instantiate())", "\tscript.new().test()"]]
        return fuzz_scripts.Group(group.header, [("", wrapper), (name, test), *helpers])


def generate(seed, index):
    return Generator(seed, index).group()
