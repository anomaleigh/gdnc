# Packed arrays returned by builtin methods (slice(), duplicate()...), each
# written into an empty one made without the engine (gdnc::EmptyPacked)
# and stored: typed and untyped targets, empty results, and copies kept
# while later calls return into the same temporaries.
func test():
	var sources = [
		PackedByteArray([1, 2, 3]), PackedInt32Array([4, 5, 6]), PackedInt64Array([7, 8, 9]),
		PackedFloat32Array([0.5, 1.5, 2.5]), PackedFloat64Array([3.5, 4.5, 5.5]), PackedStringArray(["a", "b", "c"]),
		PackedVector2Array([Vector2(1, 2), Vector2(3, 4), Vector2(5, 6)]), PackedVector3Array([Vector3(1, 2, 3), Vector3(4, 5, 6), Vector3(7, 8, 9)]),
		PackedColorArray([Color.RED, Color.GREEN, Color.BLUE]), PackedVector4Array([Vector4(1, 2, 3, 4), Vector4(5, 6, 7, 8), Vector4(9, 10, 11, 12)]),
	]
	for source in sources:
		var kept := []
		for i in 4:
			var part = source.slice(i, i + 2)
			kept.append(part)
		print(kept)
	var strings := PackedStringArray(["x", "y", "z"])
	var typed: PackedStringArray
	var copies: Array[PackedStringArray] = []
	for i in 4:
		typed = strings.slice(i, 3)
		copies.append(typed)
		typed = strings.slice(0, i)
		copies.append(typed)
	print(copies)
	var bytes := PackedByteArray([9, 8, 7])
	var held: PackedByteArray = bytes.duplicate()
	held.append(6)
	print(bytes, " ", held, " ", bytes.slice(1), " ", bytes.slice(5).is_empty())
	var vectors := PackedVector3Array([Vector3.ONE])
	var any = vectors.duplicate()
	any.append(Vector3.ZERO)
	print(vectors, " ", any)
