# str() of values held natively (int, float, bool, vectors, Color), which
# compiled code stringifies from a gdnc::LocalVariant, alone and mixed with
# Strings, nil, containers and objects.
func test():
	var i := -42
	var big := 9223372036854775807
	var floats: Array[float] = [0.0, -0.0, 1.5, 1.0 / 3.0, 1e20, 1e-7, INF, -INF, NAN]
	var flag := true
	var v2 := Vector2(1.5, -2.0)
	var v3i := Vector3i(1, -2, 3)
	var color := Color(0.25, 0.5, 1.0, 0.75)
	var rect := Rect2(1, 2, 3, 4)
	print(str(i), " ", str(big), " ", str(flag), " ", str(v2), " ", str(v3i), " ", str(color), " ", str(rect))
	for f in floats:
		print(str(f), "|", str(f, i, flag))
	var node := Node.new()
	print(str(i, "x", null, [i, v2], { "k": color }, node == null, v2.x))
	node.free()
	var total := ""
	for n in 5:
		total += str(n * 2.5, ",")
	print(total)
