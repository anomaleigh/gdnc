# A script that does not load in an exported game (it names an editor-only
# class) and names itself: one that extends it does not load either, nor one
# that extends that. Its helpers: failed_script_named_itself_base.notest.gd,
# failed_script_named_itself_child.notest.gd, failed_script_named_itself_last.notest.gd.
func test():
	print("last")
	print(load("res://gdnc/failed_script_named_itself_last.notest.gd").can_instantiate())
	print("own ", own())
	print("made ", made())


func own():
	return load("res://gdnc/failed_script_named_itself_last.notest.gd").own_last()


func made():
	return load("res://gdnc/failed_script_named_itself_last.notest.gd").new() != null
