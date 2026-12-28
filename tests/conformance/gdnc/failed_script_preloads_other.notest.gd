# Names an editor-only class; loaded only as a dependency.
extends RefCounted

const FOURTH = preload("res://gdnc/failed_script_preloads_fourth.tres")


func pick():
	return EditorInterface.get_base_control()
