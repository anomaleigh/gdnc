# Engine hooks of a compiled script: _notification, _get/_set for
# a virtual property, _get_property_list adding it, _init with arguments
# through new(), _to_string. Scripts that do not define a hook must not see
# its calls, and engine properties must still work.
var stored := {}


func _get(property: StringName):
	if property == &"virtual_value":
		return stored.get("virtual_value", "unset")
	return null


func _set(property: StringName, value) -> bool:
	if property == &"virtual_value":
		stored["virtual_value"] = value
		return true
	return false


func _get_property_list() -> Array[Dictionary]:
	return [{ "name": "virtual_value", "type": TYPE_STRING, "usage": PROPERTY_USAGE_DEFAULT }]


func test():
	print(get("virtual_value"))
	set("virtual_value", "set once")
	print(get("virtual_value"), " ", stored)
	var me = self
	me.virtual_value = "dynamic"
	print(me.virtual_value)
	print(get("missing"), " ", get_reference_count() > 0) # _get returns null: not handled; engine methods still work.
	for property in get_property_list():
		if property.name in ["stored", "virtual_value"]:
			print(property.name, " ", property.type)

	var node := LifecycleHelper.new("first", 5)
	print(node, " ", str(node), " ", node.amount)
	var parent := Node.new()
	parent.add_child(node)
	var second = LifecycleHelper.new("second")
	print(second.amount)
	second.free()
	parent.free()
	var script = load("res://gdnc/lifecycle_helper.notest.gd")
	var third = script.new("third", 3)
	print(third)
	third.free()
	new_without_arguments(script)
	print("after")


# The error ends only this function.
func new_without_arguments(p_script) -> void:
	print(p_script.new()) # Error: _init needs an argument; no instance.
	print("not reached")
