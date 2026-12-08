# Names an editor-only class: export templates have no such class.
extends RefCounted


func base_name() -> String:
	return EditorInterface.get_base_control().name


func plain() -> int:
	return 7
