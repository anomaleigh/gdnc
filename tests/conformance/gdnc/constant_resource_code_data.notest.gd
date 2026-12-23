# The script of constant_resource_code_data.notest.tres.
extends Resource

const Registry = preload("res://gdnc/constant_resource_code_registry.notest.gd")

@export var label := ""
@export var doubled := 0:
	set(value):
		doubled = value * Registry.factor

var from_default := Registry.names.size()
var from_init := 0
var in_game := OS.has_feature("template")
var from_getter: String:
	get:
		return "game" if OS.has_feature("template") else "editor"


func _init() -> void:
	from_init = Registry.next()
