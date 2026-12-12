# == and != between packed arrays held untyped (read from an Array, so the
# operator is the generic one): every packed type, equal and different
# elements, different sizes, empty arrays, NaN (unequal even to the same
# array), -0.0 and 0.0, and Strings beyond ASCII.


func pairs() -> Array:
	var nan_floats := PackedFloat64Array([1.0, NAN])
	return [
		[PackedByteArray([1, 2, 3]), PackedByteArray([1, 2, 3])],
		[PackedByteArray([1, 2, 3]), PackedByteArray([1, 2, 4])],
		[PackedByteArray(), PackedByteArray()],
		[PackedByteArray([1]), PackedByteArray([1, 0])],
		[PackedInt32Array([-5, 7]), PackedInt32Array([-5, 7])],
		[PackedInt32Array([-5, 7]), PackedInt32Array([-5, 8])],
		[PackedInt64Array([1 << 40, -1]), PackedInt64Array([1 << 40, -1])],
		[PackedInt64Array([1 << 40]), PackedInt64Array([1 << 41])],
		[PackedFloat32Array([0.5, -0.0]), PackedFloat32Array([0.5, 0.0])],
		[PackedFloat32Array([NAN]), PackedFloat32Array([NAN])],
		[PackedFloat64Array([0.1, 0.2]), PackedFloat64Array([0.1, 0.2])],
		[nan_floats, nan_floats],
		[PackedFloat64Array([1.0, 2.0]), PackedFloat64Array([1.0])],
		[PackedStringArray(["a", "hé€😀"]), PackedStringArray(["a", "hé€😀"])],
		[PackedStringArray(["a", "b"]), PackedStringArray(["a", "B"])],
		[PackedStringArray(["", "x"]), PackedStringArray(["", "x"])],
		[PackedStringArray(["ab"]), PackedStringArray(["a", "b"])],
		[PackedVector2Array([Vector2(1, 2)]), PackedVector2Array([Vector2(1, 2)])],
		[PackedVector2Array([Vector2(NAN, 2)]), PackedVector2Array([Vector2(NAN, 2)])],
		[PackedVector3Array([Vector3(1, 2, 3)]), PackedVector3Array([Vector3(1, 2, -3)])],
		[PackedVector3Array([Vector3(-0.0, 0, 0)]), PackedVector3Array([Vector3.ZERO])],
		[PackedColorArray([Color.RED, Color(0.1, 0.2, 0.3, 0.4)]), PackedColorArray([Color.RED, Color(0.1, 0.2, 0.3, 0.4)])],
		[PackedColorArray([Color(NAN, 0, 0)]), PackedColorArray([Color(NAN, 0, 0)])],
		[PackedVector4Array([Vector4(1, 2, 3, 4)]), PackedVector4Array([Vector4(1, 2, 3, 4)])],
		[PackedVector4Array([Vector4(1, 2, 3, 4)]), PackedVector4Array([Vector4(1, 2, 3, 5)])],
	]


func test():
	for pair in pairs():
		var a = pair[0]
		var b = pair[1]
		print(type_string(typeof(a)), " ", a == b, " ", a != b, " ", b == a)
	var held = PackedInt32Array([3, 4])
	var same = held
	same.append(5) # A copy now: the two differ.
	print(held == same, " ", held == PackedInt32Array([3, 4]))
