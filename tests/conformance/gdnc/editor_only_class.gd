# A script naming an editor-only class (EditorInterface), extending one, or
# using them as types does not load in an exported game: export templates
# have no such class. load() still returns the script, which cannot be
# instantiated.
func test():
	for path in ["res://gdnc/editor_only_class_helper.notest.gd", "res://gdnc/editor_only_base.notest.gd", "res://gdnc/editor_only_type.notest.gd"]:
		var script = load(path)
		print(script == null)
		if script != null:
			print(script.can_instantiate())
