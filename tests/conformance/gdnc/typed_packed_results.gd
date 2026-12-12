# Typed operators whose result is a packed array: a Transform2D or
# Transform3D times a packed array of vectors (both orders), and two
# packed arrays joined with +, for every packed type; empty operands, the
# result written into one of its operands, and a copy of the old value
# left as it was.


func test():
	var t2 := Transform2D(0.5, Vector2(2, 3))
	var points := PackedVector2Array([Vector2(1, 0), Vector2(0, 1), Vector2(-1.5, 2.25)])
	var moved: PackedVector2Array = t2 * points
	var back: PackedVector2Array = points * t2
	print(moved, " ", back, " ", t2 * PackedVector2Array())
	var t3 := Transform3D(Basis(Vector3.UP, 0.25), Vector3(1, 2, 3))
	var corners := PackedVector3Array([Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(0, 0, -1)])
	print(t3 * corners, " ", corners * t3)
	var kept := points
	points = t2 * points # Into its own operand; the copy keeps the old value.
	print(points, " ", kept)
	var bytes := PackedByteArray([1, 2])
	var ints := PackedInt32Array([3])
	var longs := PackedInt64Array([1 << 40])
	var floats := PackedFloat32Array([0.5])
	var doubles := PackedFloat64Array([0.25])
	var names := PackedStringArray(["a", "é"])
	var v2 := PackedVector2Array([Vector2(1, 2)])
	var v3 := PackedVector3Array([Vector3(1, 2, 3)])
	var colors := PackedColorArray([Color.RED])
	var v4 := PackedVector4Array([Vector4(1, 2, 3, 4)])
	print(bytes + bytes, ints + ints, longs + longs, floats + floats, doubles + doubles)
	print(names + names, v2 + v2, v3 + v3, colors + colors, v4 + v4)
	var joined := bytes
	for i in 3:
		joined = joined + bytes
	print(joined, " ", bytes, " ", PackedInt32Array() + PackedInt32Array())
