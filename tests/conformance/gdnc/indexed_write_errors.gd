# Failed writes by int index, as the interpreter words them: an Array, and
# a packed array given a value of another type, take the generic SET_KEYED
# ("Invalid assignment of index ..."); a packed array given a value of its
# element type takes SET_INDEXED_VALIDATED ("Out of bounds set index ...");
# read-only containers say so. Release builds go on.
func array_out_of_bounds():
	var array: Array = [1, 2]
	array[5] = 3
	print("array ", array)


func packed_other_type():
	var packed: PackedInt32Array = [1]
	packed[4] = 2.5
	print("packed float ", packed)


func packed_element_type():
	var packed: PackedInt32Array = [1]
	packed[4] = 2
	print("packed int ", packed)


func read_only_array():
	var array: Array = [1]
	array.make_read_only()
	array[0] = 2
	print("read-only ", array)


func typed_array_negative():
	var array: Array[int] = [1, 2]
	array[-5] = 7
	print("typed ", array)


func test():
	array_out_of_bounds()
	packed_other_type()
	packed_element_type()
	read_only_array()
	typed_array_negative()
	print("end")
