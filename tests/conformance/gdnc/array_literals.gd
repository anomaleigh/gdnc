# Array literals with elements, which compiled code makes in their target and
# fills through set_indexed(): mixed element types (ints, floats, vectors,
# Strings, objects, null, nested literals), a literal that reads its own
# target (`x = [x, 1]`), and a literal used once as a `%` argument.
func test():
	var name := "Godot"
	var count := 3
	var node := RefCounted.new()
	var mixed := [count, 1.5, Vector2i(1, 2), name, node, null, [count, [name]]]
	print(mixed.size(), " ", mixed[0], " ", mixed[2], " ", mixed[3], " ", mixed[4] == node, " ", mixed[5], " ", mixed[6])
	var x: Variant = 7
	x = [x, 1]
	x = [x, x]
	print(x)
	for i in 3:
		var row := [i, i * i, str(i)]
		print("%d %d %s" % row, " ", "%s-%d" % [name, i])
	var typed: Array[int] = [count, count + 1]
	print(typed, " ", typed.is_typed())
