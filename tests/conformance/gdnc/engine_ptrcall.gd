# Engine methods called with native arguments and results (ptrcall in
# bridge/src/gdnc_runtime.h): int, float, bool and Vector2 arguments and
# results, a call on self, and the null and freed instance errors.
extends Node


func test():
	var node := Node2D.new()
	node.set_rotation(node.get_rotation() + 0.5)
	node.set_position(Vector2(1, 2) * 3)
	node.set_z_index(7)
	node.set_visible(false)
	print(node.get_rotation(), " ", node.get_position(), " ", node.get_z_index(), " ", node.is_visible())
	var result: Variant = node.get_position()
	print(result)
	set_process_priority(3)
	print(get_process_priority())
	node.free()
	if OS.is_debug_build(): # A release build, Godot's or GDNC's, does not check, and may crash later.
		call_freed()
	call_null()
	print("end")


# Freed here: passed in, a freed object would fail the call to this
# function, not the method's.
func call_freed():
	var node := Node2D.new()
	node.free()
	node.set_rotation(1.0) # Runtime error: freed instance.
	print("not reached")


func call_null():
	var node: Node2D = null
	print(node.get_rotation()) # Runtime error: null instance.
