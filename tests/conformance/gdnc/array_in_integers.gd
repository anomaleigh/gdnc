# `x in array` for values compared by their integers (int, bool, Vector2i,
# Vector3i, Rect2i, Vector4i), which compiled code checks in the engine's
# memory (gdnc::array_has()): typed and untyped Arrays, constants (read-only),
# empty Arrays, elements of other types that look equal (1.0, true, a
# Vector2) and do not match, and a typed Array of another type, where the
# engine converts the value first.
const SQUARES: Array[Vector2i] = [Vector2i(4, 0), Vector2i(0, 4), Vector2i(4, 4)]


func test():
	var squares: Array[Vector2i] = [Vector2i(1, 2), Vector2i(-3, 7)]
	var loose := [1.0, true, Vector2(1, 2), "1", Vector3i(1, 2, 3), Rect2i(0, 0, 2, 2), Vector4i(1, 2, 3, 4), 7]
	var floats: Array[float] = [1.0, 2.5]
	var none: Array[int] = []
	var empty := []
	var hits := []
	hits.append(Vector2i(4, 4) in SQUARES)
	hits.append(Vector2i(4, 1) in SQUARES)
	hits.append(Vector2i(-3, 7) in squares)
	hits.append(Vector2i(1, 2) in loose) # Vector2(1, 2) is another type.
	hits.append(1 in loose) # 1.0 is a float.
	hits.append(7 in loose)
	hits.append(true in loose)
	hits.append(false in loose)
	hits.append(Vector3i(1, 2, 3) in loose)
	hits.append(Rect2i(0, 0, 2, 2) in loose)
	hits.append(Rect2i(0, 0, 2, 3) in loose)
	hits.append(Vector4i(1, 2, 3, 4) in loose)
	hits.append(3 in none)
	hits.append(Vector2i.ZERO in empty)
	hits.append(1 in floats) # The engine converts 1 to 1.0 for an Array[float].
	hits.append(2 in floats)
	var count := 0
	for x in 9:
		for y in 9:
			if Vector2i(x, y) in SQUARES:
				count += 1
	print(hits, " ", count)
