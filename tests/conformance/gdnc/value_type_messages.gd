# What an error calls the value given where another type is needed: a typed
# container with its element types, an object with its class and script. An
# untyped value given to a typed container was called by its plain type.

class Thing:
	var x := 1


var numbers: Array[int] = [1]
var table: Dictionary[String, int] = {}


func put_array(value) -> void:
	numbers = value


func put_table(value) -> void:
	table = value


func give_array(value) -> Array[int]:
	return value


func give_table(value) -> Dictionary[String, int]:
	return value


func give_plain_array(value) -> Array:
	return value


func give_packed(value) -> PackedInt32Array:
	return value


func give_vector(value) -> Vector2:
	return value


func give_node(value) -> Node:
	return value


func give_thing(value) -> Thing:
	return value


func test() -> void:
	var strings: Array[String] = ["a"]
	var things: Array[Thing] = [Thing.new()]
	var names: Dictionary[String, Thing] = {}
	var freed := Node.new()
	freed.free()
	for value in [table.keys(), strings, things, names, Thing.new(), Resource.new(), freed, null, 1, "text", Node, Thing]:
		put_array(value)
		put_table(value)
		give_array(value)
		give_table(value)
		give_plain_array(value)
		give_packed(value)
		give_vector(value)
		give_node(value)
		give_thing(value)
	print(numbers, table)
