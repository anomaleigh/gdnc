# @static_unload is meant to let a script's static variables go with it once
# nothing holds it. Godot keeps the script all the same, so they stay, as they
# do without it; this notices a Godot that frees it.
# Helpers: static_unload_*.notest.gd.
func test():
	for path in ["res://gdnc/static_unload_annotated.notest.gd", "res://gdnc/static_unload_plain.notest.gd"]:
		print(count(path), " ", count(path))
		print(ResourceLoader.has_cached(path))


func count(path: String) -> int:
	return load(path).add()
