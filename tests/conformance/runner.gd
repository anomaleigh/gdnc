# Runs one of Godot's GDScript runtime tests, the way Godot's own test runner
# does (modules/gdscript/tests/gdscript_test_runner.cpp): instantiate the
# script's native base class, attach the script, call test(). The test path
# is the first user argument (`godot --path <project> -- res://runtime/features/x.gd`).
# tools/conformance.py runs this interpreted and compiled, so it must itself
# compile with GDNC.
extends Node


# The engine's errors and warnings during the test, as code and rationale.
# A desktop log prints one line for both (the rationale, or the code if
# there is none), so a compiled error with the right message but the wrong
# code looked identical there; an iOS log and a game's own Logger see both.
# Printed after the test, so conformance.py compares them with its output.
class EngineErrors extends Logger:
	var lines: Array[String] = []
	var mutex := Mutex.new()

	func _log_error(_function: String, _file: String, _line: int, code: String, rationale: String, _editor_notify: bool, error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		if error_type == ERROR_TYPE_ERROR or error_type == ERROR_TYPE_WARNING:
			mutex.lock()
			lines.append("GDNC: engine error code [%s] rationale [%s]" % [code, rationale])
			mutex.unlock()


func _ready() -> void:
	var test: String = ""
	for arg: String in OS.get_cmdline_user_args():
		if not arg.begins_with("--"):
			test = arg
	# On iOS and Android the engine's own messages (an OpenGL shader dump in
	# the simulator) share the log with the test's: tools/test_targets.py
	# reads the output between this line and the one after the test.
	var shared_log := OS.get_name() in ["iOS", "Android"]
	if shared_log:
		print("GDNC: test start")
	# Release builds print engine errors without their code (conformance.py
	# compares no errors there). The iOS log has both parts already, and
	# printing every error again there is slow (inline_methods.gd has 8,000).
	var errors := EngineErrors.new()
	var logged := OS.is_debug_build() and OS.get_name() != "iOS"
	if logged:
		OS.add_logger(errors)
	var script: Script = load(test)
	var instance: Object = ClassDB.instantiate(script.get_instance_base_type())
	instance.set_script(script)
	instance.call("test")
	if not instance is RefCounted:
		instance.free()
	if logged:
		OS.remove_logger(errors)
	for line: String in errors.lines:
		print(line)
	# An iOS app keeps running after quit().
	if shared_log:
		print("GDNC: test done")
	get_tree().quit()
