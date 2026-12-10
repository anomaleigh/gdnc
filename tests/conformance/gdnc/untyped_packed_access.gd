# Numeric packed arrays held in untyped variables, read and written natively
# (get_indexed_engine(), set_indexed_engine(), get_keyed(), set_keyed()):
# every numeric element type, an int index and an untyped one, negative
# indices, values that do not fit the element type, a float written into an
# integer array and an int into a float one, copies that share the elements
# (a write unshares them exactly as the engine does), and out-of-bounds and
# wrong-type reads and writes.
func test():
	var bytes = PackedByteArray([1, 2, 3])
	var ints = PackedInt32Array([1, 2])
	var longs = PackedInt64Array([1])
	var floats = PackedFloat32Array([0.5])
	var doubles = PackedFloat64Array([0.5, 1.5])
	var i := 0
	var k = 1
	bytes[i] = 300
	bytes[-1] = -1
	bytes[k] = 2.75
	ints[k] = 5_000_000_000
	longs[i] = -9_000_000_000
	floats[i] = 0.1
	doubles[-1] = 7
	doubles[k - 1] = 0.25
	print(bytes, " ", ints, " ", longs, " ", floats, " ", doubles)
	print(bytes[i], " ", bytes[k], " ", ints[-1], " ", longs[0], " ", floats[k - 1], " ", doubles[k], " ", typeof(bytes[0]), " ", typeof(floats[0]))
	var total = 0
	for j in range(bytes.size()):
		total += bytes[j]
	print(total)

	# Copies share the elements until one of them is written.
	var original = PackedInt64Array([1, 2, 3])
	var copy = original
	copy[0] = 10
	var typed: PackedInt64Array = original
	original[k] = 20
	typed[2] = 30
	print(original, " ", copy, " ", typed)

	read_out_of_bounds(doubles)
	write_out_of_bounds(ints)
	write_wrong_type(bytes)
	read_untyped_out_of_bounds(longs, 5)
	print("end")


func read_out_of_bounds(values):
	print(values[2]) # Runtime error.


func write_out_of_bounds(values):
	values[-3] = 1 # Runtime error.


func write_wrong_type(values):
	values[0] = "text" # Runtime error.


func read_untyped_out_of_bounds(values, index):
	print(values[index]) # Runtime error.
