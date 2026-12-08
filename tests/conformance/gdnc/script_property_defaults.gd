# A script's variable defaults exist only in the editor
# (GDScript::get_property_default_value() is TOOLS_ENABLED): an exported
# game's script reports none, so PackedScene.pack() and ResourceSaver
# store every script variable, even one still at its default.
class Holder extends Node:
	@export var exported := 3
	@export var changed := "start"
	var plain := 1.5


@export var top := 7


func test():
	print(get_script().get_property_default_value(&"top"))
	var script: Script = Holder
	print(script.get_property_default_value(&"exported"))
	print(script.get_property_default_value(&"plain"))
	print(script.get_property_default_value(&"missing"))

	var holder := Holder.new()
	holder.changed = "later"
	var scene := PackedScene.new()
	scene.pack(holder)
	var state := scene.get_state()
	var names := []
	for i in state.get_node_property_count(0):
		names.append(state.get_node_property_name(0, i))
	print(names)
	holder.free()

	var helper: Node = preload("script_property_defaults_helper.notest.gd").new()
	helper.changed = "later"
	scene = PackedScene.new()
	scene.pack(helper)
	state = scene.get_state()
	names = []
	for i in state.get_node_property_count(0):
		names.append(state.get_node_property_name(0, i))
	print(names)
	helper.free()

	var saved: Resource = preload("script_property_defaults_resource.notest.gd").new()
	saved.moved = "later"
	var file := "user://script_property_defaults.tres"
	ResourceSaver.save(saved, file)
	for line in FileAccess.get_file_as_string(file).split("\n"):
		if line.contains(" = ") and not line.begins_with("script"):
			print(line)
	DirAccess.remove_absolute(file)
