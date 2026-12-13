# Strings written into PackedStringArray elements in the engine's memory
# (gdnc::packed_string_set()): typed and untyped arrays, negative indices,
# the same String again (nothing to do, as CowData::_ref()), an empty String
# over a full one and back, the element's old String held only by the array
# (released) or also by a variable (kept), an element written into another,
# an array whose elements a duplicate() shares (written by the engine after
# copying them, so the duplicate keeps its Strings), a variable sharing the
# array (sees the write), a StringName value (the engine's), Strings made
# at run time written many times, and an out-of-bounds write (negative).
func test():
	var names := PackedStringArray(["a", "bee", "", "😀d"])
	names[0] = "first"
	names[-1] = "last"
	names[2] = "é"
	print(names)
	var untyped = PackedStringArray(["x", "y"])
	untyped[1] = "why"
	untyped[-2] = ""
	print(untyped, " ", untyped[0].length())
	var held := "held" + str(names.size())
	names[1] = held
	names[1] = held # The same String again.
	names[1] = "replaced"
	print(held, " ", names[1])
	names[1] = names[0] # An element into another.
	names[0] = "changed"
	print(names)
	var copy := names.duplicate()
	names[2] = "after copy"
	copy[0] = "copy's own"
	print(copy, " ", names)
	var shared = names
	shared[3] = "through untyped"
	print(names[3], " ", shared[3])
	var made := PackedStringArray(["", ""])
	for i in 100:
		made[i % 2] = str(i).repeat(3)
	print(made)
	made[0] = &"name"
	print(made[0], " ", typeof(made[0]))
	print(out_of_bounds(made))


func out_of_bounds(list: PackedStringArray) -> PackedStringArray:
	var k := -3
	list[k] = "no" # Runtime error.
	return list

