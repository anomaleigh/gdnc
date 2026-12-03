# A project script where a GDScript is expected: in a compiled game every
# project script is compiled, and must still count as one (typed arrays and
# dictionaries of GDScript, is GDScript).
func test():
	var scripts: Array[GDScript] = []
	scripts.append(StaticHelper)
	scripts.append(load("res://gdnc/static_helper.notest.gd"))
	print(scripts.size(), " ", scripts[0] == StaticHelper, " ", StaticHelper is GDScript)
	var by_name: Dictionary[String, GDScript] = {}
	by_name["helper"] = StaticHelper
	print(by_name.size())
