# Math values built from math values and from untyped numbers in place, as
# the engine's constructors build them: copies, Color(c, alpha), vectors
# converted between float and int components (out-of-range, infinite and
# NaN components included), and components held untyped, which go to the
# engine when one is not an int or a float.
func test():
	var v2 := Vector2(1.75, -2.5)
	var v2i := Vector2i(3, -4)
	var v3 := Vector3(1e10, -1e10, NAN)
	var v4 := Vector4(INF, -INF, 2147483647.0, -2147483648.0)
	# A variable: Vector2i() of a constant is folded when the script is
	# compiled, on the build machine's CPU (requirements.md, known
	# differences).
	var edges := Vector2(2147483648.0, -2147483904.0)
	print(Vector2(v2), " ", Vector2(v2i), " ", Vector2i(v2), " ", Vector2i(edges))
	print(Vector3i(v3), " ", Vector3(Vector3i(7, 8, 9)), " ", Vector4i(v4), " ", Vector4(Vector4i(1, 2, 3, 4)))
	var c := Color(0.1, 0.2, 0.3)
	var alpha := 0.123456789
	var whole := 1
	print(Color(c), " ", Color(c, alpha), " ", Color(c, whole), " ", Color(Color.WHITE, 0.5))
	var x = 3
	var y = 2.5
	print(Vector2(x, y), " ", Vector2(x, 1), " ", Vector3(y, 0.5, x), " ", Color(x, y, 0.25), " ", Color(y, y, y, x))
	print(Vector2i(x, x), " ", Vector3i(x, 2, x), " ", Vector4(x, y, x, y))
	var flag = true
	print(Vector2(flag, y))
	var as_float = 2.75
	print(Vector2i(as_float, x))
	var text = ["1"][0]
	print(Vector2(text, y))
	print("not reached")
