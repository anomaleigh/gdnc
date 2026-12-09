# Constructors compiled code builds natively: int(), float() and bool() of
# untyped values holding an int, float or bool (and through the engine
# otherwise: a String to parse, a value with no conversion), and math
# values made from math values, constants among them.
# Each conversion in its own function: one with no constructor (bool of a
# String, any of null) is a runtime error that ends only that function.
func as_int(value):
	return int(value)


func as_float(value):
	return float(value)


func as_bool(value):
	return bool(value)


func test():
	var values: Array = [7, -2.75, 0.5, true, false, 0, 0.0, -0.0, "42", "3.5x", null]
	for value in values:
		print(as_int(value), " ", as_float(value), " ", as_bool(value))
	var nan = NAN
	print(bool(nan), " ", float(nan))
	var x := Vector3(1, 2, 3)
	var y := Vector3(-4, 5.5, 6)
	var z := Vector3(0.25, 0, -1)
	var basis := Basis(x, y, z)
	print(basis, " ", Transform3D(basis, z), " ", Transform3D(x, y, z, Vector3.ONE), " ", Basis(x, Vector3.UP, z), " ", Transform3D(Basis.IDENTITY, x))
	print(AABB(x, y), " ", Rect2(Vector2(1, 2), Vector2(3.5, -4)), " ", Rect2i(Vector2i(1, 2), Vector2i(-3, 4)))
	print(Transform2D(Vector2(1, 0), Vector2(0.5, 1), Vector2(10, -3)), " ", Plane(y, 0.1), " ", Plane(y, 2))
	var shape = Vector2(1, 2)
	print(int(shape)) # Runtime error: no conversion.
