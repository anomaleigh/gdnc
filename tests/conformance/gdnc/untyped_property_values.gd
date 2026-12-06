# Engine properties set from untyped values, and fields of untyped values:
# a value of the setter's type (an int for a float) goes to the setter
# directly; anything else by name, which converts it (a Vector2i into a
# Vector2) or reports it. A field (`.x`, `.a`, `.position`) of a value
# holding a vector, Color or Rect2 is read in place; a Dictionary's key,
# an object's property or a null go by name.
class Mover extends Node2D:
	func move(to, turn) -> String:
		position = to
		rotation = turn
		return "%s %s" % [position, rotation]


class Holder:
	var x = 42


func test():
	var node := Node2D.new()
	var at = Vector2(3, 4)
	var whole = 2
	var grid = Vector2i(5, 6)
	node.position = at
	node.rotation = whole
	node.skew = 0.25
	print(node.position, " ", node.rotation, " ", node.skew)
	node.position = grid
	print(node.position)
	var mover := Mover.new()
	print(mover.move(at, whole), " ", mover.move(grid, 0.5))
	mover.free()
	var values = [Vector2(1.5, 2.5), Vector2i(7, 8), Vector3(1, 2, 3), Vector4i(1, 2, 3, 4), Quaternion(0, 0, 0, 1), {"x": "key"}, Holder.new()]
	for value in values:
		print(value.x)
	var colour = Color(0.1, 0.2, 0.3, 0.4)
	var rect = Rect2(1, 2, 3, 4)
	print(colour.a, " ", colour.r, " ", rect.position, " ", rect.size.y)
	var from_int: float = values[1].x
	var from_float: float = values[0].y
	print(from_int, " ", from_float)
	var nowhere = ["nowhere"][0]
	node.position = nowhere
	print("not reached")
	node.free()
