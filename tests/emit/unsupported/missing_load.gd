# Loads a script that is not part of the build (requirements.md §2.3): emit
# must reject it, since compiled builds cannot run it.
extends Node


func _ready() -> void:
	var script = load("res://not_in_the_project.gd")
	print(script)
