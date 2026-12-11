# Members of value types that are plain fields (`v.x`, `c.r`,
# `r.position`, `t.origin`, a Transform2D's or Projection's columns) are
# read and written directly, converted as the engine's
# getters and setters convert them; elements of typed arrays and untyped
# values read into typed variables in place.
func test() -> void:
	var v := Vector2(1.5, -2.25)
	v.x = 0.1
	v.y = v.x * 3.0
	print(v, " ", v.x, " ", v.y)
	var vi := Vector2i(3, 4)
	vi.x = 4294967297
	vi.y = -2147483649
	print(vi, " ", vi.x + vi.y)
	var v3 := Vector3(1, 2, 3)
	v3.z += 0.5
	var v3i := Vector3i(1, 2, 3)
	v3i.y *= 7
	var v4 := Vector4(1, 2, 3, 4)
	v4.w = v4.x - v4.z
	var v4i := Vector4i(1, 2, 3, 4)
	v4i.w = v4i.x * 100
	print(v3, " ", v3i, " ", v4, " ", v4i, " ", v3.z, " ", v4i.w)
	var c := Color(0.25, 0.5, 0.75, 1.0)
	c.a = 0.3
	c.r = c.g + 0.1
	print(c, " ", c.r, " ", c.a, " ", c.r8)
	var r := Rect2(1, 2, 3, 4)
	r.position = Vector2(5, 6)
	r.size.x = 10
	print(r, " ", r.position, " ", r.size, " ", r.end)
	var ri := Rect2i(1, 2, 3, 4)
	ri.size = ri.position * 2
	print(ri, " ", ri.size.y)
	var box := AABB(Vector3(1, 2, 3), Vector3(4, 5, 6))
	box.size.z = 1
	print(box.position, " ", box.size)
	var q := Quaternion(0, 0, 0, 1)
	q.w = 0.5
	print(q, " ", q.w)
	var plane := Plane(Vector3(0, 1, 0), 2)
	plane.d = -3
	plane.normal = Vector3(1, 0, 0)
	print(plane, " ", plane.d, " ", plane.x)
	var t3 := Transform3D(Basis.from_euler(Vector3(0.1, 0.2, 0.3)), Vector3(1, 2, 3))
	t3.origin = Vector3(4, 5, 6)
	t3.origin.y += 1
	t3.basis = t3.basis.scaled(Vector3(2, 2, 2))
	print(t3, " ", t3.origin, " ", t3.basis)
	var t2 := Transform2D(0.5, Vector2(1, 2))
	t2.origin = Vector2(7, 8)
	t2.x = Vector2(1, 0)
	t2.y.y = 3
	print(t2, " ", t2.x, " ", t2.y, " ", t2.origin)
	var projection := Projection.IDENTITY
	projection.w = Vector4(1, 2, 3, 1)
	projection.x.x = 5
	projection.z = projection.y * 2
	print(projection, " ", projection.x, " ", projection.y, " ", projection.z, " ", projection.w)
	var loose_transforms = [t3, t2, projection]
	print(loose_transforms[0].origin, " ", loose_transforms[0].basis, " ", loose_transforms[1].origin, " ", loose_transforms[1].y, " ", loose_transforms[2].w)

	var squares: Array[Vector2i] = [Vector2i(1, 2), Vector2i(-3, 4)]
	var total := 0
	for i in squares.size():
		var at := squares[i]
		total += at.x * at.y
	print("total ", total)
	var colours: Array[Color] = [Color.RED, Color(0.1, 0.2, 0.3)]
	var second := colours[1]
	print(second.g)
	var untyped = 2.5
	var typed: float = untyped
	var whole = 7
	var count: int = whole
	var flag = true
	var on: bool = flag
	var corner = Vector2(9, 8)
	var at_corner: Vector2 = corner
	print(typed, " ", count, " ", on, " ", at_corner.y)

	# Operator results read into typed variables, and value types passed
	# to the engine as Variants.
	const CORNERS: Array[Vector2i] = [Vector2i(0, 0), Vector2i(4, 4)]
	var corner_hits := 0
	for square: Vector2i in [Vector2i(4, 4), Vector2i(1, 1), Vector2i(0, 0)]:
		var hit: bool = square in CORNERS
		if hit:
			corner_hits += 1
	print("corner hits ", corner_hits)
	var loose = Vector2(1, 2)
	var scaled: Vector2 = loose * 2
	var half: float = loose.x / 2
	var sum: int = whole + 3
	var same: bool = loose == Vector2(1, 2)
	print(scaled, " ", half, " ", sum, " ", same)
	var keyed := {Vector2i(1, 2): "a", Color.RED: "red"}
	print(keyed[Vector2i(1, 2)], " ", keyed.get(Color.RED), " ", keyed.has(Rect2(0, 0, 1, 1)))
	var packed := PackedVector2Array([Vector2(1, 1)])
	packed.append(Vector2(2, 3))
	print(packed, " ", str(Vector4i(1, 2, 3, 4)), " ", [Plane(1, 0, 0, 2), Quaternion(0, 0, 0, 1)])
