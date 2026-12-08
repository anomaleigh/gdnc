# Loads a script that is not part of the build (requirements.md §2.3), in a
# folder Godot ignores: emit must reject it, since compiled builds cannot run
# it.
extends Node


func _ready() -> void:
	var script = load("res://ignored/outside.gd")
	print(script)
