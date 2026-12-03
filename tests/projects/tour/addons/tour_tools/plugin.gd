# The addon's editor plugin. Exported games compile it like every script,
# though EditorPlugin only exists in the editor.
@tool
extends EditorPlugin


func _enter_tree() -> void:
	add_custom_type("TourMarker", "Node", preload("res://addons/tour_tools/tour_marker.gd"), null)


func _exit_tree() -> void:
	remove_custom_type("TourMarker")
