@tool
extends EditorPlugin
# An export plugin of the project's own, as a game's addon would add one. It
# prints the script class and stored value it is given for main.tscn's
# built-in script, so tools/phase3_check.py sees that other export plugins
# are handed the scene, with its values (docs/exporting.md): the original
# script when they run before GDNC's plugin, as this one does, else GDNC's
# compiled stand-in. It also prints how GDNC's Run Compiled button takes
# focus and is named, and which of GDNC's options the export's preset shows.

# Which of GDNC's options `preset` shows. In a script made as it runs, with
# "@" for one "_": GDNC keeps every name of a project whose own scripts name
# the method that lists properties, and tools/phase6_check.py checks that
# this one's names are stripped.
const OPTIONS := """
static func show(preset: Object) -> void:
	var shown := PackedStringArray()
	for property in preset.get_property@list():
		if property.name.begins_with("gdnc/"):
			shown.append(property.name.trim_prefix("gdnc/"))
	shown.sort()
	print("export witness: GDNC options shown: ", ", ".join(shown))
"""

var witness: Witness


func _enter_tree() -> void:
	witness = Witness.new()
	add_export_plugin(witness)
	_print_button.call_deferred()


func _print_button() -> void:
	for button: Button in EditorInterface.get_base_control().find_children("*", "Button", true, false):
		if button.tooltip_text.begins_with("Run Compiled (GDNC)"):
			print("export witness: Run Compiled button: focus mode ", button.focus_mode, ", named ", button.accessibility_name)


func _exit_tree() -> void:
	remove_export_plugin(witness)


class Witness extends EditorExportPlugin:
	func _get_name() -> String:
		return "ExportWitness"

	func _export_begin(_features: PackedStringArray, _is_debug: bool, _path: String, _flags: int) -> void:
		var options := GDScript.new()
		options.source_code = OPTIONS.replace("@", "_")
		options.reload()
		options.show(get_export_preset())

	func _begin_customize_scenes(_platform: EditorExportPlatform, _features: PackedStringArray) -> bool:
		return true

	# Godot's export cache ignores scene plugins' hashes; tools/phase3_check.py empties it instead.
	func _get_customization_configuration_hash() -> int:
		return 0

	func _customize_scene(scene: Node, path: String) -> Node:
		var node := scene.get_node_or_null("BuiltIn")
		if node != null:
			print("export witness: ", path, " BuiltIn has a ", node.get_script().get_class(), ", greeting ", node.get("greeting"))
		return null
