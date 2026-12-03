# Packed arrays and Strings read and written natively (gdnc::packed_get,
# packed_set, packed_size, string_length): every packed element type, values
# that do not fit the element type, negative indices, copies that share the
# elements (a write unshares them, or not, exactly as the engine does),
# empty arrays and Strings, and out-of-bounds reads and writes.
func test():
	var bytes := PackedByteArray([1, 2, 3])
	bytes[0] = 300
	bytes[-1] = -1
	var ints := PackedInt32Array([1, 2])
	ints[1] = 5_000_000_000
	var longs := PackedInt64Array([1])
	longs[0] = -9_000_000_000
	var floats := PackedFloat32Array([0.5])
	floats[0] = 0.1
	var doubles := PackedFloat64Array([0.5])
	doubles[-1] = 0.1
	print(bytes, " ", ints, " ", longs, " ", floats, " ", doubles, " ", floats[0], " ", ints[-2])
	var points := PackedVector2Array([Vector2(1, 2), Vector2(3, 4)])
	points[1] = points[0] * 2.0
	var spots := PackedVector3Array([Vector3(1, 2, 3)])
	spots[0] = spots[-1] + Vector3.ONE
	var colors := PackedColorArray([Color.RED])
	colors[0] = Color(colors[0].r, 0.5, 0.25)
	var quads := PackedVector4Array([Vector4(1, 2, 3, 4)])
	quads[0] = quads[0] / 2.0
	var first: Vector3 = spots[0]
	print(points, " ", spots, " ", colors, " ", quads, " ", first)

	# Copies share the elements until one of them is written.
	var original := PackedInt32Array([1, 2, 3])
	var copy := original
	copy[0] = 10
	var any = original
	original[1] = 20
	var typed: PackedInt32Array = any
	typed[2] = 30
	modify(original)
	print(original, " ", copy, " ", any, " ", typed)

	var empty := PackedFloat64Array()
	var text := "héllo"
	var nothing := ""
	print(empty.size(), " ", empty.is_empty(), " ", spots.size(), " ", spots.is_empty(), " ", PackedStringArray(["a", "b"]).size())
	print(text.length(), " ", text.is_empty(), " ", nothing.length(), " ", nothing.is_empty(), " ", "constant".length(), " ", (text + text).length())
	read_out_of_bounds(empty)
	write_out_of_bounds(spots)
	print("end")


func modify(values: PackedInt32Array):
	values[0] = -1
	print(values.size(), " ", values)


func read_out_of_bounds(values: PackedFloat64Array):
	print(values[0]) # Runtime error.


func write_out_of_bounds(values: PackedVector3Array):
	values[1] = Vector3.ZERO # Runtime error.
