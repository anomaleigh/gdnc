# A packed array made by a constructor or returned by a method, stored
# into a variable or temporary already holding one (gdnc::assign() of a
# packed array about to be discarded, swapped in): each result is its own
# array, never the one an earlier iteration stored, kept or copied
# elsewhere, typed and untyped, of each packed type.
func test():
	var source := [1, 2]
	var kept: Array = []
	var typed: PackedInt32Array
	var untyped = null
	for i in 3:
		typed = PackedInt32Array(source)
		untyped = PackedFloat64Array(source)
		kept.append(typed)
		kept.append(untyped)
		var copy := typed
		typed.append(100 + i)
		source.append(i)
		print(typed, " ", copy, " ", untyped)
	print(kept)
	var names := PackedStringArray(["a", "b", "c"])
	var parts: PackedStringArray
	var sliced: Array = []
	for i in 3:
		parts = names.slice(i)
		sliced.append(parts)
		names.append(str(i))
	print(sliced, " ", names)
	var bytes: PackedByteArray
	var all_bytes: Array = []
	for word in ["x", "yz", ""]:
		bytes = word.to_utf8_buffer()
		all_bytes.append(bytes)
	print(all_bytes)
	var vectors: PackedVector2Array
	var colours: PackedColorArray
	var strings: PackedStringArray
	for i in 2:
		vectors = PackedVector2Array([Vector2(i, 1)])
		colours = PackedColorArray([Color(0, 0, i)])
		strings = PackedStringArray([str(i)])
		print(vectors, colours, strings)
