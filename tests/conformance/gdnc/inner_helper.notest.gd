# Helper for inner_classes.gd: inner classes of a class_name script, whose
# fully qualified names start with the class name, not the path.
class_name InnerHelper


class Point:
	var x := 0
	var y := 0

	func _init(p_x := 0, p_y := 0):
		x = p_x
		y = p_y

	func length_squared() -> int:
		return x * x + y * y


static func origin() -> Point:
	return Point.new()
