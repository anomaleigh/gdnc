# `d[key] = value` on a key a Dictionary already holds is written in the
# engine's memory where Dictionary::set() would only store the value
# (dictionary_overwrite() in bridge/src/gdnc_runtime_dictionary.cpp); everything else
# goes to the engine, with its conversions and errors.
class Tracked:
	var label := ""

	func _init(p_label: String) -> void:
		label = p_label

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", label)


# An error ends only this function.
func write_float(p_floats: Dictionary[int, float], p_value) -> void:
	p_floats[1] = p_value


func test():
	var counts = {}
	for i in 40:
		var key = i % 7
		if counts.has(key):
			counts[key] += 1
		else:
			counts[key] = 1
	print(counts)

	var names = { "a": 1, &"b": 2, 3: "three" }
	names["a"] = [1, 2]
	names[&"b"] = { "inner": true }
	names[3] = 3.5
	names[&"a"] = "a StringName equal to the String key"
	names["b"] = "a String equal to the StringName key"
	names[4] = "new"
	names[3] = names[3]
	print(names, " ", names.keys())

	var holder = { "item": Tracked.new("first") }
	holder["item"] = Tracked.new("second")
	print("replaced")
	holder["item"] = null
	print("cleared")

	var nested = { "self": null }
	nested["self"] = nested
	nested["self"] = 0
	print(nested)

	var floats: Dictionary[int, float] = { 1: 1.0, 2: 2.0 }
	floats[1] = 1.5
	floats[2] = 7
	print(floats, " ", typeof(floats[2]))
	write_float(floats, "text") # Runtime error: a String in a Dictionary[int, float].
	print(floats)

	var vectors: Dictionary[StringName, Vector2i] = { &"at": Vector2i(1, 2) }
	vectors[&"at"] = Vector2i(3, 4)
	vectors["at"] = Vector2i(5, 6)
	print(vectors)

	var nodes: Dictionary[int, Node] = { 1: null }
	var node := Node.new()
	nodes[1] = node
	print(nodes[1] == node)
	node.free()

	var shared = { 1: 1 }
	var alias = shared
	alias[1] = 2
	print(shared)

	const FIXED = { 1: 1 }
	var fixed = FIXED
	write_fixed(fixed)
	print(fixed)


# The error ends only this function.
func write_fixed(p_fixed) -> void:
	p_fixed[1] = 2 # Runtime error: a constant is read-only.
	print("not reached")
