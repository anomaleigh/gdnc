# Every question a script can be asked about itself, of each kind of script
# (is_tool() of a @tool one: script_is_tool.gd). Helper: script_questions_other.notest.gd.
@abstract class Shape:
	@abstract func area() -> float
	func name_of(a, b := 2): return a
class Square extends Shape:
	var side := 3.0
	func area() -> float: return side
class Empty:
	pass
class Made:
	static var made := 0
	static func _static_init(): made = 1
	func _init(_a := 1): pass
class Remade extends Made:
	pass
class Loud extends RefCounted:
	signal a
	signal b(x: int, y: Node)
	func rest(first, ...more: Array): return more
func test():
	for s: GDScript in [get_script(), Shape, Square, Empty, Made, Remade, Loud, ScriptQuestions, ScriptQuestions.Kid, ScriptQuestions.Deep, ScriptQuestions.Deep.Deeper]:
		print("--- ", s.get_global_name(), " ", s.get_instance_base_type())
		print(s.is_abstract(), " ", s.is_tool(), " ", s.can_instantiate(), " ", s.has_source_code(), " ", s.get_base_script() == null)
		print(s.get_script_signal_list())
		print(s.get_script_property_list())
		for m in s.get_script_method_list():
			print(m)
		print(s.get_script_constant_map().keys())
		print(s.get_rpc_config())
		for n in ["area", "sync", "make", "nothing", "test", "_init", "_static_init", "name_of", "queue_free"]:
			print(n, " ", s.has_script_method(n), " ", s.has_method(n))
		for n in ["moved", "grew", "a", "b", "ready", "nothing"]:
			print(n, " ", s.has_script_signal(n))
		for n in ["speed", "level", "plain", "size", "side", "shared", "nothing"]:
			print(n, " ", s.get_property_default_value(n))
