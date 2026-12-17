# A script loaded again: every cache mode gives the one script there is
# (GDScriptCache::get_full_script()). The modes that ignore the cache reload
# it in place, as reload(true); the others leave its state alone.
signal go


func test():
	var path := "res://gdnc/script_cache_modes_helper.notest.gd"
	var first = load(path)
	var object = first.new()
	for mode in [ResourceLoader.CACHE_MODE_REUSE, ResourceLoader.CACHE_MODE_IGNORE, ResourceLoader.CACHE_MODE_REPLACE, ResourceLoader.CACHE_MODE_IGNORE_DEEP, ResourceLoader.CACHE_MODE_REPLACE_DEEP]:
		first.state = 77
		object.wait(go)
		var again = ResourceLoader.load(path, "", mode)
		print("mode ", mode, ": state ", again.state, ", the object's ", object.read(), ", same script ", again == first, " ", object.get_script() == again, ", path ", again.resource_path)
		go.emit()
	first_ignored()


# The first load ignores the cache, which then has the script all the same.
func first_ignored():
	var path := "res://gdnc/script_cache_modes_first.notest.gd"
	var first = ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE)
	print(first.resource_path, " ", ResourceLoader.has_cached(path))
	first.state = 5
	print(load(path) == first, " ", load(path).state)
