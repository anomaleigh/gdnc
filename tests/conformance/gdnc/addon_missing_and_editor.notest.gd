# Names an add-on's class and an editor-only class.
extends RefCounted


func answer() -> int:
	return GDNCTestAddon.ANSWER


func base_name() -> String:
	return EditorInterface.get_base_control().name
