# Every @export variant and the other class annotations (tools/feature_map.py):
# a compiled script must describe its properties exactly as the interpreter
# does, since the inspector, saving and duplicating all go by that.
@tool
@icon("res://gdnc/export_annotations_icon.svg")
extends Node

@export_category("Settings")
@export_group("Look", "look_")
@export var look_size := 1
@export_color_no_alpha var look_color := Color.RED
@export_subgroup("Motion")
@export_exp_easing var easing := 1.0
@export_exp_easing("attenuation", "positive_only") var falloff := 2.0
@export_group("")
@export_custom(PROPERTY_HINT_RANGE, "0,10,1", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED) var custom := 5
@export_dir var dir := "res://"
@export_file("*.txt", "*.md") var file := ""
@export_file_path var file_path := ""
@export_global_dir var global_dir := ""
@export_global_file("*.png") var global_file := ""
@export_flags("Fire", "Water", "Earth:8") var elements := 0
@export_flags_2d_navigation var nav_2d := 0
@export_flags_2d_physics var physics_2d := 0
@export_flags_2d_render var render_2d := 0
@export_flags_3d_navigation var nav_3d := 0
@export_flags_3d_physics var physics_3d := 0
@export_flags_3d_render var render_3d := 0
@export_flags_avoidance var avoidance := 0
@export_multiline var notes := "a\nb"
@export_multiline("monospace") var code := ""
@export_node_path("Node2D", "Node3D") var target: NodePath
@export_placeholder("Name here") var nickname := ""
@export_storage var stored := 7
@export_tool_button("Press me", "Callable") var press_button := press


func press() -> void:
	print("pressed")


func test():
	var listed := false
	for property in get_property_list():
		# From the script's own category on: the native class's are the engine's.
		listed = listed or property.name == "export_annotations.gd"
		if listed:
			print(property.name, " type=", property.type, " hint=", property.hint, " hint_string=", property.hint_string, " usage=", property.usage, " class=", property.class_name)
	print(look_size, " ", look_color, " ", easing, " ", custom, " ", dir, " ", notes.c_escape(), " ", stored)
	print(press_button.get_method(), " ", press_button.get_object() == self)
	press_button.call()
	stored = 9
	var copy: Node = duplicate()
	print("duplicate keeps storage: ", copy.get("stored"))
	copy.free()
