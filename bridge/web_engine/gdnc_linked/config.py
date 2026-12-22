"""Godot module that starts GDNC in a web engine it is linked into (tools/build_web_engine.py)."""

import os


def can_build(env, platform):
    return platform == "web"


def configure(env):
    # After the engine's own objects and libraries, unlike `linkflags`: the
    # linker keeps the first definition of an inline C++ function, and the
    # engine must keep its own, not count on the bridge's.
    env["LINKCOM"] += " " + os.environ["GDNC_LINK_LAST"]
