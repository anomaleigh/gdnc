# Values stored in typed variables, parameters and returns from untyped
# ones: the type check and conversion read the value's type in place, and a
# value that already has the type is stored as it is (gdnc::convert() in
# bridge/src/gdnc_runtime.h); one of another type is converted by the engine.
func takes_packed(values: PackedInt32Array, name: StringName) -> int:
	return values.size() + name.length()


func returns_string(value) -> String:
	return value


func test() -> void:
	var untyped_dictionary = { "a": 1 }
	var dictionary: Dictionary = untyped_dictionary
	dictionary["b"] = 2
	print(untyped_dictionary, " ", dictionary)
	var untyped_packed = PackedInt32Array([1, 2, 3])
	var packed: PackedInt32Array = untyped_packed
	packed.push_back(4)
	print(untyped_packed, " ", packed)
	var untyped_array = [5, 6]
	var converted: PackedInt32Array = untyped_array
	converted.push_back(7)
	print(untyped_array, " ", converted)
	var untyped_string = "name"
	var name: StringName = untyped_string
	print(name, " ", typeof(name) == TYPE_STRING_NAME)
	var total := 0
	for i in 1000:
		total += takes_packed(untyped_packed if i % 2 == 0 else untyped_array, untyped_string)
	print("total ", total)
	print(returns_string(&"interned"), " ", typeof(returns_string(&"interned")))
	var vector: Vector2 = Vector2i(3, 4) as Variant
	print(vector)
	var wrong = 1.5
	var array: Array = wrong
	print("not reached ", array)
