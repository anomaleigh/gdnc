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
	call_freed(node)
	call_null()
	print("end")


func call_freed(node: Node2D):
	node.set_rotation(1.0) # Runtime error: freed instance.
	print("not reached")


func call_null():
	var node: Node2D = null
	print(node.get_rotation()) # Runtime error: null instance.
