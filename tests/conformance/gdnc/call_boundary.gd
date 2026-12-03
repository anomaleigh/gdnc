# Calls into and between compiled functions (Plan 3c): results written in
# place, plain arguments passed without boxing, for every kind of value,
# constants included, through direct calls, dynamic calls and the engine.
func vec_const() -> Vector2:
	return Vector2(1.5, -2.0)


func vec_from(x: float) -> Vector2:
	return Vector2(x, x * 2.0)


func color_const() -> Color:
	return Color(0.25, 0.5, 0.75)


func text(a: int, b: float, c: bool, v: Vector2) -> String:
	return "%d %s %s %s" % [a, b, c, v]


func untyped(value):
	return value


func fails(value: int) -> int:
	if value > 0:
		return value
	var bad = {}
	return bad.missing # Runtime error: the caller gets the empty value 0.


func test():
	print(vec_const(), " ", vec_from(3.0), " ", color_const())
	print(text(1, 2.5, true, Vector2(3, 4)), " ", text(7, -0.0, false, vec_const()))
	var me = self
	print(me.vec_const(), " ", me.text(2, 1.0, false, Vector2.ONE), " ", me.untyped([1, "a"]))
	print(untyped(Vector2i(5, 6)), " ", untyped(null), " ", untyped(Rect2(1, 2, 3, 4)))
	print(fails(4), " ", fails(-1))
	print(call("vec_from", 1), " ", callv("text", [3, 4, true, Vector2.ZERO]))
