# Methods of typed Strings, Arrays and Dictionaries with Variant parameters
# (`get(key, default)`, `has(value)`) are called directly, as the call by
# name the interpreter makes reaches the same method: results, defaults,
# changes to the variable, and the engine's own errors are the same.
const FIXED := [1, "two", Vector2i(3, 3)]


func test() -> void:
	var table := {"a": 1, 2: "b", Vector2i(1, 1): [3]}
	print(table.get("a"), " ", table.get("missing"), " ", table.get("missing", -1), " ", table.get(Vector2i(1, 1), null))
	print(table.has(2), " ", table.has(2.0), " ", table.find_key("b"), " ", table.find_key("none"))
	var key = "a"
	var fallback := 7
	print(table.get(key, fallback), " ", table.get(&"a", fallback))
	print(table.erase("a"), " ", table.erase("a"), " ", table.size())
	var list: Array = [1, 2.5, "x", null]
	print(list.has(1), " ", list.has(1.0), " ", list.has(null), " ", list.find("x"), " ", list.count(2.5))
	list.append(Vector2(1, 2))
	list.push_front(table)
	list.erase(2.5)
	print(list.size(), " ", list[-1], " ", list.front() == table)
	var numbers: Array[int] = [3, 1, 2]
	numbers.append(4)
	print(numbers, " ", numbers.has(4), " ", numbers.bsearch(2), " ", numbers.pick_random() in numbers)
	print(FIXED.has("two"), " ", FIXED.find(Vector2i(3, 3)), " ", FIXED.get(0))
	var counts := {}
	for word in ["a", "b", "a", "c", "a"]:
		counts[word] = counts.get(word, 0) + 1
	print(counts)
	var held: Dictionary = counts
	held.merge({"d": 1})
	print(counts.get("d"), " ", held.get_or_add("e", 5), " ", counts.has("e"))
	FIXED.append(4)
	print("after read-only append ", FIXED.size())
