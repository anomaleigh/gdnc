# A property read and then written on the same object in one line
# (`node.position += v`), where compiled code checks the object once: engine
# nodes, two objects on one line, a node whose script intercepts the
# property (_get/_set, by name), and a null object (the error).
class Hooked extends Node2D:
	func _get(property: StringName) -> Variant:
		if property == &"position":
			return Vector2(100, 100)
		return null

	func _set(property: StringName, value: Variant) -> bool:
		if property == &"position":
			print("_set position ", value)
			return true
		return false


func test():
	var node := Node2D.new()
	var other := Node2D.new()
	var step := Vector2(1.5, -0.5)
	for i in 3:
		node.position += step
		node.rotation += 0.25
		other.position = node.position * 2.0
		node.scale = node.scale * 1.5
	print(node.position, " ", node.rotation, " ", other.position, " ", node.scale)
	var hooked := Hooked.new()
	hooked.position += step
	print(hooked.position)
	hooked.free()
	node.free()
	other.free()
	var missing: Node2D = null
	missing.position += step
	print("unreached")
