# Dictionary.get() with an empty Array or Dictionary as the default builds
# the default only when the key is missing (gdnc::dictionary_get_or_empty()):
# every miss still gets a new empty container, the engine's own lookup
# (keys it cannot read in place) gets the default too, and a default used
# any other way is built where it is written.
const TABLE := {1: [1], 2: {2: 2}}


func test() -> void:
	var lists := {0: [0], 1: [1, 1]}
	for key in [0, 1, 2, 3]:
		var items: Array = lists.get(key, [])
		items.append(9)
		var row: Dictionary = lists.get(key, {}) if key > 1 else {}
		print(key, " ", items, " ", row, " ", lists.get(key, []))
	print(lists)
	var named := {&"a": {"x": 1}}
	print(named.get(&"a", {}), " ", named.get(&"b", {}), " ", named.get("a", {}))
	var by_vector := {Vector2(1, 2): [3]}
	print(by_vector.get(Vector2(1, 2), []), " ", by_vector.get(Vector2(), []))
	var typed: Dictionary[int, Array] = {5: [5]}
	print(typed.get(5, []), " ", typed.get(6, []))
	print(TABLE.get(1, []), " ", TABLE.get(3, []), " ", TABLE.get(2, {}).is_read_only(), " ", TABLE.get(4, {}).is_read_only())
	lists.get(7, [])
	var both: Array = lists.get(0, []) + lists.get(8, [])
	print(both, " ", fetch(lists, 1), " ", fetch(lists, 9))
	var defaults := []
	for i in 2:
		defaults.append(lists.get(100, []))
	defaults[0].append(1)
	print(defaults)


func fetch(table: Dictionary, key: int) -> int:
	return table.get(key, []).size()
