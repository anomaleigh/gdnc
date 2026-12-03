# str() of one and several values, which compiled code joins in the runtime
# (each value's operator String(), as the engine's join_string()): ints,
# floats, bools, null, Strings, StringNames, vectors, containers (nested and
# self-containing), objects, a freed object, and an untyped value.
class Named:
	func _to_string() -> String:
		return "Named!"


func test():
	var n := 42
	var f := 1.5
	var untyped = Vector2i(3, 4)
	print(str(n), " ", str(f), " ", str(true), " ", str(null), " ", str("text"), " ", str(&"name"))
	print(str(n, f, "x", null, Vector3(1, 2, 3), [1, [2, "b"]], {"k": 1.25}))
	print(str(untyped), str(-0.0), str(1e20), str(INF), str(NAN), str(PackedByteArray([1, 2])))
	var looped := []
	looped.append(looped)
	print(str(looped))
	var named := Named.new()
	var node := Node.new()
	var freed := Node.new()
	freed.free()
	print(str(named), " ", str(node).begins_with("<Node#"), " ", str(freed))
	node.free()
	var text := ""
	for i in 5:
		text += str(i * 3, ",")
	print(text)
