# A scene node whose instanced scene gives it one script and the scene
# another: PackedScene keeps the first script's state and sets it on the
# second (packed_scene.cpp, "store old state"). That state is what
# ScriptInstance::get_property_state() collects, the properties stored
# with the object (exported ones and _get_property_list()'s storage
# entries), not every variable.
class First extends Node:
	var plain := "first plain"
	@export var stored := "first stored"

	func _get_property_list() -> Array[Dictionary]:
		return [{ "name": "listed", "type": TYPE_STRING, "usage": PROPERTY_USAGE_STORAGE }]

	func _get(property):
		return "first listed" if property == &"listed" else null


class Second extends Node:
	var plain := "second plain":
		set(value):
			print("set plain ", value)
			plain = value
	@export var stored := "second stored":
		set(value):
			print("set stored ", value)
			stored = value

	func _set(property, value):
		if property == &"listed":
			print("set listed ", value)
			return true
		return false


func test():
	var inner := First.new()
	inner.plain = "changed plain"
	inner.stored = "changed stored"
	var inner_scene := PackedScene.new()
	inner_scene.pack(inner)
	inner_scene.take_over_path("res://gdnc/replaced_script_state_inner.tscn")
	inner.free()

	var root := Node.new()
	var child := inner_scene.instantiate()
	root.add_child(child)
	child.owner = root
	child.set_script(Second)
	var scene := PackedScene.new()
	scene.pack(root)
	root.free()

	print("instantiate")
	var made := scene.instantiate()
	print(made.get_child(0).plain, " / ", made.get_child(0).stored)
	made.free()
