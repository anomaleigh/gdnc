# `a[i]` and `a[i] = v` with an untyped index on an Array (OPCODE_GET_KEYED,
# OPCODE_SET_KEYED): Variant::get() and set() take the Array's indexed
# getter and setter for an int index, which compiled code reads and writes
# natively (gdnc::get_keyed() and set_keyed() into get_indexed() and
# set_indexed()). Untyped and typed Arrays, negative indexes, the result
# written over the base or the index, a shared Array written (copy on
# write), and the errors: out of bounds, a read-only Array, a value of the
# wrong type for a typed Array.

func read_out_of_bounds(a, i):
	return a[i]


func write(a, i, v):
	a[i] = v
	return a


func test():
	var a = [10, "two", 3.5, null, [5]]
	var i = 1
	print(a[i], " ", a[-1], " ", a[0 + i * 2], " ", a[3])
	var j = -2
	print(a[j], " ", a[j][0])
	a[i] = "TWO"
	a[-1] = 50
	print(a)
	var copy = a.duplicate()
	var shared = a
	shared[0] = 11
	print(a, " ", copy)
	var typed: Array[int] = [1, 2, 3]
	var t = typed
	var k = 2
	t[k] = 30
	print(typed, " ", t[k], " ", t[-3])
	var index = 0
	var lookup = [2, 0, 1]
	index = lookup[index]
	print(index)
	var nested = [[1, 2], [3, 4]]
	nested = nested[1]
	print(nested)
	var float_index = 1.0
	print(a[float_index])
	print(read_out_of_bounds([1, 2], 2))
	print(read_out_of_bounds([1, 2], -3))
	var frozen = [1, 2]
	frozen.make_read_only()
	print(write(frozen, 0, 5))
	print(write(typed, 0, "text"))
	print(write([1], 4, 0))
