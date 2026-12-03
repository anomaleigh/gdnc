# Code that types a loaded script as GDScript, as real projects' test
# runners do. Compiled, every project script is a GDNCScript: the runtime
# counts it as a GDScript for typed values, `as` and `is`, and containers
# typed with GDScript hold Scripts, which the engine's own checks accept.
const HELPERS: Array[GDScript] = [preload("res://gdnc/static_helper.notest.gd")]
const BY_NAME: Dictionary[String, GDScript] = {"helper": preload("res://gdnc/static_helper.notest.gd")}


func test():
	var script: GDScript = load("res://gdnc/static_helper.notest.gd")
	print(script != null)
	print(script.can_instantiate())
	print(script.call(&"twice", 4))
	var cast := (load("res://gdnc/static_helper.notest.gd") as Resource) as GDScript
	print(cast != null)
	print(cast is GDScript)
	print(script.new() != null)
	var scripts: Array[GDScript] = [script]
	scripts.append(cast)
	print(scripts.size())
	var named: Dictionary[String, GDScript] = {"a": script}
	print(named.size())
	print(HELPERS[0] == script, " ", BY_NAME["helper"] == script)
