# A script's own engine properties (`position = ...` inside a Node2D
# script) go straight to the engine class, as the interpreter's SET_MEMBER
# and GET_MEMBER do (ClassDB::set_property()): the script's _set() and _get()
# never see them. Through another reference (`node.position`), they do.
class Hooked extends Node2D:
	func _set(property, value):
		if property == &"position" or property == &"material":
			print("_set ", property)
		return false

	func _get(property):
		if property == &"position":
			print("_get ", property)
		return null

	func run():
		position = Vector2(1, 2)
		print(position)
		material = CanvasItemMaterial.new()
		print(material != null)
		material = null
		print(material)


func test():
	var hooked := Hooked.new()
	hooked.run()
	var node: Node2D = hooked
	node.position = Vector2(3, 4)
	print(node.position)
	hooked.free()
