# The script of a resource, naming an editor-only class.
extends Resource

@export var title: String


func pick():
	return EditorInterface.get_base_control()
