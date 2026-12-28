# A constant list or dictionary made from the constants of a script that does
# not load in an exported game: what uses one of its elements reports that
# there is no list, too.
# Uses editor_only_constants_used.notest.gd.
# Uses editor_only_constants_lists.notest.gd.
# Uses editor_only_constants_read.notest.gd.
func test():
	print(load("res://gdnc/editor_only_constants_read.notest.gd").can_instantiate())
