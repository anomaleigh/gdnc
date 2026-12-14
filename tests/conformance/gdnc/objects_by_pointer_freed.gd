# A freed object given to an engine method whose parameter compiled code
# passes by pointer (objects_by_pointer.gd): the call takes Variants, so
# that the engine reports it as the interpreter's call does. On its own, as
# some platforms' Godot builds crash here, interpreted too
# (tools/conformance.py, WINDOWS_SET_ASIDE).


func test():
	var parent := Node.new()
	var freed := Node.new()
	freed.free()
	parent.add_child(freed)
	print(parent.get_child_count())
	parent.free()
