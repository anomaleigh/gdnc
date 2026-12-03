# Deliberately never compiled (not in COMPILED_SCRIPTS in tools/spike1_check.py).
# The "macOS-gdnc-uncompiled" preset exports this source by mistake, on
# purpose. tools/spike1_check.py expects the bridge to report the script by
# name and to never let the interpreter run it (requirements.md §2).
extends Node


func _ready() -> void:
	print("INTERPRETED: uncompiled.gd ran in the interpreter")
	get_tree().quit()
