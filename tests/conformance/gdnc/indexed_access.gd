# Indexed and keyed access on typed bases (gdnc::get_indexed, set_indexed,
# get_keyed, set_keyed): native and Variant results, negative indices,
# out-of-bounds reads and writes, read-only arrays, and a variable that is
# both the base and the target.
const FIXED: Array[int] = [1, 2]


func test():
	var values := PackedFloat64Array([1.5, 2.5, 3.5])
	var items: Array[float] = [0.5, 1.5]
	var names: Array = ["a", "b"]
	values[1] = values[0] + values[-1]
	items[0] = values[1]
	var first: float = items[0]
	var any = names[1]
	print(values, " ", items, " ", first, " ", any)
	var nested: Array = [[1, 2], [3]]
	var chain = nested
	chain = chain[0]
	print(chain)
	var table: Dictionary = {"k": 1}
	var count: int = table["k"]
	table["k"] = count + 1
	print(table)
	read_out_of_bounds(values)
	write_out_of_bounds(values)
	write_read_only()
	print("end")


func read_out_of_bounds(values: PackedFloat64Array):
	print(values[10]) # Runtime error.


func write_out_of_bounds(values: PackedFloat64Array):
	values[-10] = 1.0 # Runtime error.


func write_read_only():
	var fixed: Array[int] = FIXED
	fixed[0] = 5 # Runtime error: read-only.
