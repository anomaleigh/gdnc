# A base class (Phase 4b): Enemy extends it and overrides line(), which
# greet() calls.
class_name Actor
extends RefCounted

var display_name := "actor"


func _init(p_name := "actor"):
	display_name = p_name


func greet() -> String:
	return "%s says %s" % [display_name, line()]


func line() -> String:
	return "hello"
