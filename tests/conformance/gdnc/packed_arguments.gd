# A borrowed read must not affect the copy-on-write behaviour of a second
# argument, a nested call, or a returned value.
func first(values: PackedInt32Array) -> int:
	return values[0]


func change(values: PackedInt32Array, other: PackedInt32Array) -> PackedInt32Array:
	values[0] = 7
	print(first(other), " ", first(values))
	return values


func append_one(values: PackedInt32Array) -> void:
	values.append(1)
	print(values)


func test() -> void:
	var values := PackedInt32Array([3, 4])
	print(change(values, values))
	append_one(values)
	print(values)
