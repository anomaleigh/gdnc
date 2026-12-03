# new() on a script whose engine class cannot be instantiated (CanvasItem
# is abstract): the engine's error, then GDScript::_new()'s message as the
# failed call's, and null.
func test():
	var script: Script = load("res://gdnc/new_virtual_base_helper.notest.gd")
	var made = script.new()
	print(made)
	print("after")
