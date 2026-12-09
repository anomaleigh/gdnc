# A script reloaded while coroutines of its own functions or of its inner
# classes wait at an await: as GDScript recompiles it, every one of them is
# cancelled (GDScript::cancel_pending_functions()), with a warning each in
# debug builds, and never resumes. A coroutine
# of another script goes on.
signal go

const Helper = preload("res://gdnc/coroutine_reload_helper.notest.gd")

var log_lines: Array[String] = []


class Capture:
	extends Logger
	var lines: Array[String]

	func _log_error(_function: String, _file: String, _line: int, code: String, rationale: String, _editor_notify: bool, error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		if error_type == ERROR_TYPE_WARNING:
			lines.append("warning: %s %s" % [code, rationale])


func wait_here() -> void:
	await go
	log_lines.append("other script resumed")


func test():
	var capture := Capture.new()
	capture.lines = log_lines
	OS.add_logger(capture)
	var start_static: Callable = Helper.wait_static
	start_static.call(go, log_lines)
	Helper.Inner.wait_inner(go, log_lines)
	var member := Helper.new()
	member.wait_member(go, log_lines)
	wait_here()
	var script: GDScript = Helper
	print("reload: ", error_string(script.reload(true)))
	print("connections left: ", go.get_connections().size())
	go.emit()
	OS.remove_logger(capture)
	for entry in log_lines:
		print(entry)
