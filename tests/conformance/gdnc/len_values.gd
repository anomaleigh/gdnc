# len() of every value that has a length, read natively (gdnc_utility.cpp:
# len()): Strings (with characters of more than one byte), StringNames,
# Arrays (typed, read-only, empty), Dictionaries and every packed array type,
# held typed and untyped.
func test():
	var values = ["héllo", &"name", "", [1, 2, 3], [], {"a": 1, "b": 2}, {},
		PackedByteArray([1, 2]), PackedInt32Array([1]), PackedInt64Array([1, 2, 3]),
		PackedFloat32Array([0.5]), PackedFloat64Array(), PackedStringArray(["a", "b"]),
		PackedVector2Array([Vector2.ONE]), PackedVector3Array([Vector3.ONE, Vector3.ZERO]),
		PackedColorArray([Color.RED]), PackedVector4Array([Vector4.ONE])]
	var lengths = []
	for value in values:
		lengths.append(len(value))
	print(lengths)
	var typed: Array[int] = [4, 5]
	var frozen = [1, 2, 3, 4]
	frozen.make_read_only()
	var text := "abc"
	var shared = PackedInt32Array([1, 2])
	var copy = shared
	copy.append(3)
	print(len(typed), " ", len(frozen), " ", len(text), " ", len(shared), " ", len(copy), " ", typeof(len(values)))
	print("end")
