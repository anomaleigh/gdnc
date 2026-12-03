# get() and has() on untyped values (OPCODE_CALL by name): read natively
# when the value holds a Dictionary (gdnc::dictionary_get(),
# dictionary_has()), called by name otherwise. Dictionaries untyped and
# typed, keys of every kind the native reads take and others, defaults, and
# values that are not Dictionaries but answer get() or has() themselves
# (Array.has(), Object.get(), a script's own get()).

class Box:
	var size := 3

	func has(value) -> String:
		return "Box.has(%s)" % value


func lookup(container, key, fallback = "none"):
	return [container.get(key), container.get(key, fallback), container.has(key)]


func test():
	var d = {1: "one", &"name": "a name", "text": "a text", 2.5: "float", null: "nil", Vector2i(1, 2): "vector"}
	for key in [1, 3, &"name", "name", "text", &"text", 2.5, null, Vector2i(1, 2), Vector2i(), "missing"]:
		print(var_to_str(key), " ", lookup(d, key))
	var typed: Dictionary[String, int] = {"a": 1}
	print(lookup(typed, "a"), " ", lookup(typed, &"a"), " ", lookup(typed, 5))
	var typed_int: Dictionary[int, String] = {7: "seven"}
	print(lookup(typed_int, 7), " ", lookup(typed_int, 7.0), " ", lookup(typed_int, "7"))
	var array = [1, 2, 3]
	print(array.has(2), " ", array.has(5), " ", array.get(1))
	var node := Node2D.new()
	node.position = Vector2(4, 5)
	var untyped_node = node
	print(untyped_node.get("position"), " ", untyped_node.get(&"rotation"), " ", untyped_node.get("nothing"))
	node.free()
	var box = Box.new()
	print(box.has(1), " ", box.get("size"))
	var counts = {}
	var total = 0
	for i in 50:
		var key = i % 7
		if counts.has(key):
			counts[key] += 1
		else:
			counts[key] = 1
		total += counts.get(key, 0)
	print(total, " ", counts)
	var frozen = {"k": 1}
	frozen.make_read_only()
	print(frozen.get("k"), " ", frozen.has("j"))
	var nothing = null
	print(nothing.get("x"))
