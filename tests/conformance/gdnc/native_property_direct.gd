# Engine properties read and written through their getters and setters
# directly (gdnc::get_native_property()), and where that would not be what
# the interpreter does: a script on the object that answers the name in
# _get()/_set() first, and a freed object.
class Hooked extends Node2D:
	func _get(property):
		if property == &"position":
			return Vector2(7, 7)
		return null

	func _set(property, value):
		if property == &"rotation":
			print("_set rotation ", value)
			return true
		return false


class Mover extends Node2D:
	func step():
		position.x += 2.0
		visible = not visible
		z_index += 3
		return [position, visible, z_index]


func test():
	var node := Node2D.new()
	for i in 3:
		node.position.x += 1.0
	node.visible = false
	node.z_index = 5
	node.rotation = 0.5
	print(node.position, " ", node.visible, " ", node.z_index, " ", snappedf(node.rotation, 0.01))
	node.free()

	var hooked: Node2D = Hooked.new()
	print(hooked.position)
	hooked.rotation = 1.0
	print(hooked.rotation)
	hooked.position.x += 1.0
	print(hooked.position)
	hooked.free()

	var mover := Mover.new()
	print(mover.step())
	print(mover.step())
	mover.free()

	var freed := Node2D.new()
	freed.free()
	print(freed.position)
	print("unreachable")
