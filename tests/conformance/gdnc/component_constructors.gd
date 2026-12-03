# Value types built from typed components (Vector2(x, y), Vector2i(i, j),
# Color(r, g, b)...) are constructed natively, with the engine's casts:
# floats narrowed to the vector's precision, ints wrapped to 32 bits, and
# ints for float components converted to double first.
func test() -> void:
	var f := 0.1
	var big := 16777217.0
	var i := 7
	var wide := 4294967296 + 5
	var negative := -2147483649
	print(Vector2(f, big), " ", Vector2(INF, NAN), " ", Vector2(-0.0, 1e40))
	print(Vector2i(i, wide), " ", Vector2i(negative, -i))
	print(Vector3(f, big, -f), " ", Vector3i(wide, negative, i))
	print(Vector4(f, big, 1e-50, -1e40), " ", Vector4i(i, wide, negative, 0))
	print(Rect2(f, f, big, -f), " ", Rect2i(i, wide, negative, i))
	print(Plane(f, big, 0.5, -f), " ", Quaternion(f, 0.2, 0.3, 0.9))
	print(Color(f, 0.5, big), " ", Color(f, 0.25, 2.0, f))
	var odd := 16777217
	var huge := 18014399583223809  # 2^54 + 2^30 + 1: rounds to a different float through double
	print(Vector2(odd, f), " ", Vector3(huge, -huge, i), " ", Color(1, 0, odd), " ", Rect2(i, -i, huge, 0.5))
	var untyped: Variant = Vector2(f, i)
	print(untyped, " ", Vector2i(Vector2(f, f)))
	var total := Vector2()
	for k in 1000:
		total += Vector2(k * f, -k)
	print("total ", total)
