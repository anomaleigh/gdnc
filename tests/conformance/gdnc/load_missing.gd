# A load() that fails: the engine's errors, then null. Compiled, the engine
# adds one line of its own (docs/debugging.md, "Engine messages").
func test():
	print(load("res://gdnc/missing_resource.tres"))
	var path := "res://gdnc/missing_resource.unknown"
	print(load(path))
	# A script with no file, as one the export preset leaves out: GDScript's
	# loader fails on it, compiled as interpreted.
	print(load("res://gdnc/missing_script.gd"))
