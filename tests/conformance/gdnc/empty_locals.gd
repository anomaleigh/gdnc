# Typed locals declared without a value start empty each time their
# declaration runs, as the interpreter's construct with no arguments makes
# them: an Array, a Dictionary, a String and a packed array declared in a
# loop are new each pass, not the previous pass's.
func collect() -> Array:
	var passes := []
	for i in 3:
		var list: Array
		var map: Dictionary
		var text: String
		var packed: PackedInt32Array
		list.append(i)
		map[i] = i
		text += str(i)
		packed.append(i)
		passes.append([list, map, text, packed])
	return passes


func test():
	print(collect())
	var held: Array
	for i in 2:
		var inner: Array
		inner.append(i)
		held = inner
	print(held)
