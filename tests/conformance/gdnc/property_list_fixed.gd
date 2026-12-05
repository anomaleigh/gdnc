# The property list of a class whose chain has no _get_property_list() and
# no _validate_property(): the bridge builds it once per class and hands
# the same list to every call. Repeated calls, two instances, a chain of
# two scripts, hint strings, class names, and a duplicate list the same.
class Base extends Node:
	@export_range(0, 10, 1) var level := 3
	var target: Node2D


class Derived extends Base:
	@export_multiline var note := "n"
	var count := 0


func script_properties(object: Object) -> Array:
	var found := []
	for property in object.get_property_list():
		if property.usage & PROPERTY_USAGE_SCRIPT_VARIABLE:
			found.append([property.name, property.type, property.class_name, property.hint, property.hint_string, property.usage])
	return found


func test():
	var a := Derived.new()
	var b := Derived.new()
	a.level = 7
	print(script_properties(a))
	print(script_properties(a) == script_properties(b))
	var copy: Derived = a.duplicate()
	print(copy.level, " ", script_properties(copy) == script_properties(a))
	var base := Base.new()
	print(script_properties(base))
	for object: Node in [a, b, copy, base]:
		object.free()
