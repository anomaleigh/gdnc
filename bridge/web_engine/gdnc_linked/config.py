"""Godot module that starts GDNC in a web engine it is linked into (tools/build_web_engine.py)."""


def can_build(env, platform):
    return platform == "web"


def configure(env):
    pass
