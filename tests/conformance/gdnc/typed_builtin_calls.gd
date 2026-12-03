# Methods of String, Array, Dictionary and packed arrays on typed values,
# called through the engine's method pointers on the value inside the
# Variant (emit_variant_builtin_method): results of every kind, methods
# that modify the variable in place, members, and constants as the base.
var member_text: String
var member_ints: PackedInt32Array


func test():
	var text: String = "hello world"
	print(text.length(), " ", text.substr(6, 5), " ", text.begins_with("hello"), " ", text.find("o", 5))
	var parts: PackedStringArray = text.split(" ", false, 0)
	print(parts)
	var ints := PackedInt32Array()
	ints.push_back(3)
	ints.push_back(4)
	print(ints, " ", ints.size(), " ", ints.has(4))
	member_ints.push_back(5)
	print(member_ints)
	print(member_text.length(), " ", member_text.is_empty())
	var items: Array = [1, 2, 3]
	print(items.size(), " ", items.pop_back(), " ", items)
	var table: Dictionary = {"a": 1}
	print(table.size(), " ", table.keys(), " ", table.is_empty())
	print("constant".to_upper())
	var name := &"node"
	print(name.length())
