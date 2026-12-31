@tool
# Script.is_tool() says whether the script's file starts with @tool, for its
# inner classes too; a script extending a @tool one is none itself.
# Helpers: script_is_tool_child.notest.gd, script_value_helper.notest.gd.
class Inner:
	pass


func test():
	var script: GDScript = get_script()
	print(script.is_tool())
	var inner: GDScript = Inner
	print(inner.is_tool())
	var child: GDScript = load("res://gdnc/script_is_tool_child.notest.gd")
	print(child.is_tool(), " ", child.get_base_script().is_tool())
	var in_child: GDScript = child.get_script_constant_map()["InChild"]
	print(in_child.is_tool())
	print(load("res://gdnc/script_value_helper.notest.gd").is_tool())
