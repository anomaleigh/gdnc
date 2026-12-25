# Sets the static variables of the script that depends on it, which then
# fails to load.
extends RefCounted

const Dependent = preload("res://gdnc/depended_failure_f.notest.gd")


static func _static_init() -> void:
	Dependent.count = 9
	Dependent.names.append("set")
	Dependent.table["set"] = true
