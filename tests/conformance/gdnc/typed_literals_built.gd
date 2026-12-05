# Typed Array and Dictionary literals as OPCODE_CONSTRUCT_TYPED_ARRAY and
# _DICTIONARY build them: one typed container, each element set in order
# (converted, or refused with the engine's error), then stored. A key given
# twice is set twice, so a refused first value is reported even though the
# second replaces it. Empty literals built in a loop, a typed local reset
# at the end of each pass, and a literal returned keep their types.
class Item:
	var id := 0


func moves() -> Array[Vector2i]:
	return [Vector2i(1, 2), Vector2i(3, 4)]


func none() -> Dictionary[String, int]:
	return {}


func test():
	var key = "a"
	var bad = "x"
	var counts: Dictionary[String, int] = { key: bad, "a": 2, "b": 3 }
	print(counts, " ", counts.get_typed_key_builtin(), " ", counts.get_typed_value_builtin())
	var n = 4
	var floats: Array[float] = [1, n, 2.5]
	print(floats, " ", typeof(floats[1]))
	var item := Item.new()
	item.id = 7
	var items: Array[Item] = [item, null]
	print(items.size(), " ", items[0].id, " ", items[1], " ", items.get_typed_script() != null)
	var total := 0
	for i in 5:
		var hits: Array[Vector2i] = []
		hits.append(Vector2i(i, 0))
		var seen: Dictionary[int, bool] = {}
		seen[i] = true
		var marks: Array[String]
		marks.append(str(i))
		total += hits.size() + seen.size() + marks.size()
		if i == 4:
			print(hits.is_typed(), " ", seen.is_typed(), " ", marks.get_typed_builtin())
	print(total)
	print(moves(), " ", moves().get_typed_builtin(), " ", none().is_typed())
	var reused: Array[int] = [1]
	reused = [2, 3]
	print(reused, " ", reused.is_typed())
