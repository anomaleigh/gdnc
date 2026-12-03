# Fails on purpose, in compiled code (see project.godot).
extends Node


func _ready() -> void:
	if OS.get_cmdline_user_args().has("--null-call"):
		call_on_null()
		get_tree().quit()
	else:
		crash_now()


func call_on_null() -> void:
	var target: Node = null
	target.queue_free()


func crash_now() -> void:
	OS.crash("GDNC crash check")
