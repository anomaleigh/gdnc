# A static function called through a script held as a value: untyped
# (`script.twice(1)`), and by name with call() and callv() on a Script, as
# real projects' test runners do. The engine cannot route these to an
# extension class, so compiled code calls the static function through the
# runtime (gdnc::call_script_static) when the engine finds no such method.
func test():
	var script = StaticHelper
	print(script.twice(1))
	var typed: Script = StaticHelper
	print(typed.call(&"twice", 2))
	print(typed.callv(&"twice", [3]))
	# Engine methods of the script still go to the engine.
	print(typed.call(&"can_instantiate"))
	print(script.new().get_script() == script)
	print("after")
