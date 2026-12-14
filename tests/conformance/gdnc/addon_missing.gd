# A script naming an add-on's class (GDNCTestAddon) or singleton
# (GDNCTestAddonSingleton) does not load where the add-on's library is
# missing (every conformance export leaves the test add-on out), as a script
# naming an editor-only class does not; nor one naming both. A script
# depending on one, loaded first, fails with it.
func test():
	var dependent = load("res://gdnc/addon_missing_dependent.notest.gd")
	print(dependent.can_instantiate())
	print(dependent.count)
	for path in ["res://gdnc/addon_missing_class.notest.gd", "res://gdnc/addon_missing_singleton.notest.gd", "res://gdnc/addon_missing_and_editor.notest.gd"]:
		var script = load(path)
		print(script == null)
		if script != null:
			print(script.can_instantiate())
