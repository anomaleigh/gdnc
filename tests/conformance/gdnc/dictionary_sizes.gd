# Dictionary size() and is_empty(), which compiled code reads from the
# Dictionary's own count: typed and untyped values, empty, grown, erased,
# cleared, shared and read-only dictionaries, and untyped values holding
# other types (the call by name).
func test():
	var d := {}
	print(d.size(), " ", d.is_empty())
	for i in 40:
		d[i] = i * 2
	d["text"] = 1
	d[&"name"] = 2
	print(d.size(), " ", d.is_empty())
	d.erase(3)
	d.erase(99)
	var shared := d
	shared[100] = 0
	print(d.size(), " ", shared.size())
	var frozen := d.duplicate()
	frozen.make_read_only()
	d.clear()
	print(d.size(), " ", d.is_empty(), " ", frozen.size(), " ", frozen.is_empty())
	var typed: Dictionary[String, int] = { "a": 1, "b": 2 }
	typed["c"] = 3
	print(typed.size(), " ", typed.is_empty())
	var values: Array = [{}, { 1: 2 }, typed, [1, 2, 3], "four", PackedInt32Array([5]), StringName("six")]
	for v in values:
		var empty = v.is_empty()
		if v is String or v is StringName:
			print(v.length(), " ", empty)
		else:
			print(v.size(), " ", empty)
	var total := 0
	for i in 100:
		var grow := {}
		for k in i % 7:
			grow[k] = k
		total += grow.size() + (1 if grow.is_empty() else 0)
	print(total)
