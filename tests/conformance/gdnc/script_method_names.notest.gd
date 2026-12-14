# Helper for script_value_engine_names.gd: script functions named as
# methods of the Script object itself.
class_name ScriptMethodNames


static func get_name() -> String:
	return "static get_name"


static func is_tool() -> String:
	return "static is_tool"


func get_path() -> String:
	return "instance get_path"
