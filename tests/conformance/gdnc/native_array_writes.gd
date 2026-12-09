# Array element writes, which compiled code makes in the engine's memory
# (gdnc::set_indexed()): untyped and typed Arrays, vectors and other values,
# negative indices, out of bounds (the error), a read-only Array (the
# error), a typed Array given a value to convert (the engine's), an Array
# sharing its elements with a duplicate (copied on write), and Arrays shared
# by reference (the same Array seen through both).
var members: Array[Vector2] = [Vector2.ZERO, Vector2.ONE]


func test():
	var loose := [1, "two", 3.0, null]
	loose[0] = Vector2(1, 2)
	loose[-1] = "last"
	loose[1] = [5, 6]
	var vectors: Array[Vector2] = [Vector2(), Vector2(), Vector2()]
	for i in vectors.size():
		vectors[i] = Vector2(i, i * 2)
	var floats: Array[float] = [0.0, 0.0]
	floats[0] = 3 # Converted by the engine.
	floats[1] = 2.5
	print(loose, " ", vectors, " ", floats)
	var original := [1, 2, 3]
	var copy := original.duplicate()
	copy[0] = 100
	var alias := original
	alias[1] = 200
	print(original, " ", copy, " ", alias)
	for i in 3:
		members[i % 2] = members[i % 2] + Vector2(0.5, 0.25)
	print(members)
	var nested := [[0, 0], [0, 0]]
	nested[1][0] = 7
	print(nested)
	var frozen := [1, 2]
	frozen.make_read_only()
	write_first(frozen)
	print(frozen)
	loose[10] = 1 # Runtime error: out of bounds.
	print("unreached")


# The error ends only this function.
func write_first(p_array: Array) -> void:
	p_array[0] = 5 # Runtime error: read-only.
	print("not reached")
