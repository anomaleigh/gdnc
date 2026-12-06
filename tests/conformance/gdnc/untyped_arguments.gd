# Untyped arguments for typed parameters: a compiled function's native entry
# and a typed value's method take them where they hold the parameter's type
# (an int too for a float); anything else goes the generic way, which
# converts it (an int for a bool, a StringName for a String) or reports it.
func scaled(value: float, times: int) -> float:
	return value * times


func label(text: String, at: Vector2) -> String:
	return "%s@%s" % [text, at]


func flag(on: bool) -> String:
	return "on" if on else "off"


func test():
	var half = 0.5
	var three = 3
	var where = Vector2(1, 2)
	var name = "a"
	print(scaled(half, three), " ", scaled(three, three), " ", label(name, where))
	print(label(&"named", where), " ", flag(three), " ", flag(true))
	var from := Vector2(0, 0)
	var other = Vector2(3, 4)
	var factor = 2
	print(from.distance_to(other), " ", from.lerp(other, half), " ", from.lerp(other, factor), " ", Vector2(1, 0).dot(other))
	var grid = Vector2i(1, 1)
	print(from.distance_to(grid))
	var wrong = ["text"][0]
	print(scaled(wrong, 1))
	print("not reached")
