# Names an editor-only class: it does not load in an exported game.
extends RefCounted

static var count := 1


func base_name() -> String:
	return EditorInterface.get_base_control().name
