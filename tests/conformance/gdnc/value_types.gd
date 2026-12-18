# Typed Vector2, Color etc. are stored natively in compiled code. Their
# operators, members and methods must behave exactly as in the interpreter,
# including changes made in place and conversions at every boundary.
var member_point := Vector2(1, 2)

func scaled(v: Vector2, by: float) -> Vector2:
	return v * by

func as_vector2(v: Vector2i) -> Vector2:
	return v

func test():
	var a := Vector2(1.5, -2.25)
	var b := Vector2(0.5, 4)
	print(a + b, " ", a - b, " ", a * b, " ", a / b, " ", -a, " ", a * 3, " ", a / 2.0)
	print(a == b, " ", a != b, " ", a < b)
	print(a.length(), " ", a.normalized(), " ", a.dot(b), " ", a.lerp(b, 0.25), " ", a.angle())

	# Members, read and set in place on locals, members and temporaries.
	a.x = 10.0
	a.y += 1.0
	member_point.y = 7.0
	print(a, " ", a.x, " ", member_point)
	var color := Color(0.2, 0.4, 0.6)
	color.a = 0.5
	print(color, " ", color.h, " ", color.r8)
	color.h = 0.5
	print(color)

	# Indexed set writes back to the variable.
	var c := Vector3(1, 2, 3)
	c[1] = 9.0
	print(c)

	# Integer vectors: conversions and the checked division.
	var i := Vector2i(7, -9)
	print(i / 2, " ", i % 4, " ", i / Vector2i(2, 3), " ", i * 2.5, " ", as_vector2(i))
	var f: Vector2 = i
	print(f, " ", scaled(f, 0.5), " ", Vector2i(f * 1.5))
	var untyped = Vector2(3, 4)
	var typed: Vector2 = untyped
	print(typed.length())

	# Value types copy on assignment.
	var d := a
	d.x = -1.0
	print(a, " ", d)

	var t := Transform2D(0.5, Vector2(1, 2))
	print(t * Vector2(1, 0), " ", t.basis_xform(Vector2.UP), " ", t.affine_inverse())
	var q := Quaternion(Vector3.UP, 0.25)
	print(q * Vector3(1, 0, 0), " ", q.normalized())
	print(Rect2(0, 0, 4, 4).has_point(Vector2(1, 1)), " ", AABB(Vector3(), Vector3.ONE).get_center())
	print(contains(Vector2(4, 4)), " ", contains(Vector2(-4, 4)), " ", contains(Vector2(4, -4)))

	print(i / Vector2i(1, 0))


func contains(size: Vector2) -> bool:
	# Keep the size dynamic. Negative sizes report an engine error in debug.
	var rect := Rect2(Vector2.ZERO, size)
	return rect.has_point(Vector2.ONE)
