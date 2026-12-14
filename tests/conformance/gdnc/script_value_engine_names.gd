# A script function named as a method of the Script object (get_name,
# is_tool, get_path), called through the script held as an untyped value:
# as GDScript::callp(), the script's own function comes first, before the
# engine's method of that name. Helper: script_method_names.notest.gd.
func test():
	calls(ScriptMethodNames)
	non_static(ScriptMethodNames)


func calls(script):
	print(script.get_name())
	print(script.is_tool())
	# An engine method no script function shadows still goes to the engine.
	print(script.can_instantiate())


# A non-static function of that name: an error, not the engine's method.
func non_static(script):
	print(script.get_path())
