# Calls that leave out arguments with defaults, which compiled code passes
# itself to take the engine's pointer calls: builtin methods on Strings,
# Arrays, Dictionaries and Signals (int, bool and nil defaults, and a
# Variant parameter's), and engine methods with int and bool defaults;
# their results, and that a shallow duplicate() stays shallow.
signal done(value: int)

var heard := 0


func test():
	var text := "hello world, hello"
	print(text.substr(6), " ", text.find("hello"), " ", text.find("hello", 1), " ", text.split(","), " ", text.rfind("o"))
	var table := {"a": [1, 2], "b": null}
	var copy := table.duplicate()
	copy["a"].append(3)
	print(table.get("a"), " ", table.get("missing"), " ", table.get("missing", 5), " ", copy, " ", table.has("b"))
	var items: Array = [3, 1, [4, 5]]
	var shallow := items.duplicate()
	shallow[2].append(6)
	print(items.slice(1), " ", items.find(1), " ", items, " ", shallow, " ", items.pick_random() != null)
	done.connect(func(value: int) -> void: heard += value)
	done.emit(4)
	print(heard)
	var parent := Node.new()
	parent.add_child(Node.new())
	parent.add_child(Node.new())
	print(parent.get_child_count(), " ", parent.get_child(1).get_index())
	parent.free()
