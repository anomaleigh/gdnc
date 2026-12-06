# Calls of overridden methods, on self and on a value of the base's type,
# reach the override of the object's class: with typed arguments and
# results, a default argument, an object argument (null and a freed one
# included), and a class that keeps the base's method.
class Shape:
	func area(scale: float) -> float:
		return 0.0

	func label(prefix := "shape") -> String:
		return prefix

	func owner_name(node: Node) -> String:
		return "shape " + (node.name if node != null else "none")

	func describe() -> String:
		return "%s %s" % [label(), area(2.0)]


class Square extends Shape:
	var side := 3.0

	func area(scale: float) -> float:
		return side * side * scale

	func label(prefix := "square") -> String:
		return prefix + "!"

	func owner_name(node: Node) -> String:
		return "square " + (node.name if node != null else "none")


class BigSquare extends Square:
	func area(scale: float) -> float:
		return super(scale) * 10


class Plain extends Shape:
	pass


func test():
	var shapes: Array[Shape] = [Shape.new(), Square.new(), BigSquare.new(), Plain.new()]
	var node := Node.new()
	node.name = "N"
	for shape: Shape in shapes:
		print(shape.describe(), " ", shape.area(1.5), " ", shape.label(), " ", shape.label("x"), " ", shape.owner_name(node), " ", shape.owner_name(null))
	var total := 0.0
	for i in 100:
		for shape: Shape in shapes:
			total += shape.area(i)
	print(total)
	node.free()
	var square: Shape = shapes[1]
	print(square.owner_name(node))
	print("not reached")
