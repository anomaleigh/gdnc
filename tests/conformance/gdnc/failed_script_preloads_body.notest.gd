# Names an editor-only class, after and before what it preloads.
extends RefCounted

const FIRST = preload("res://gdnc/failed_script_preloads_first.tres")


func pick():
	var second = preload("res://gdnc/failed_script_preloads_second.tres")
	return [EditorInterface.get_base_control(), second]
