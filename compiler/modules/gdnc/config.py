"""Godot module configuration for gdnc, the GDScript native compiler module.

The module only makes sense in the editor build that GDNC ships as its
compiler binary: it needs the full GDScript parser, analyzer and compiler,
and it never runs inside a game.
"""


def can_build(env, platform):
    env.module_add_dependencies("gdnc", ["gdscript"])
    return env.editor_build


def configure(env):
    pass
