# A variable of a built-in type whose first value cannot be converted to it:
# a debug build stops the function; a release build goes on, with the type's
# empty value, as the variable has no earlier one to keep. Godot's own leaves
# null in it, and crashes where the code goes on to use it.
extends Node

signal resumed

var member_list: Array = lost(1)
var member_map: Dictionary = lost(1)
static var static_list: Array = lost(1)


static func lost(_step: int) -> Variant:
	return null


func test():
	from_locals()
	from_texts()
	from_objects()
	from_loop([5, null, { "a": 1 }])
	from_loop_locals()
	from_reused_slot()
	from_default()
	from_captured()
	from_match(3)
	from_coroutine()
	resumed.emit()
	from_members()
	print(typeof(from_result()))
	print("end")


func from_locals() -> void:
	var list: Array = lost(1)
	print("list ", list.size(), " ", list.is_empty(), " ", list)
	for item in list:
		print("never ", item)
	list.append(1)
	print(list, " ", list[0])
	var map: Dictionary = lost(2)
	print("map ", map.size(), " ", map.is_empty(), " ", map.has("a"), " ", map.get("a", 4))
	for key in map:
		print("never ", key)
	map["a"] = 1
	print(map)
	var ints: PackedInt32Array = lost(3)
	print("ints ", ints.size(), " ", ints)
	for number in ints:
		print("never ", number)
	ints.append(1)
	var bytes: PackedByteArray = lost(4)
	bytes.append(1)
	var texts: PackedStringArray = lost(5)
	texts.append("a")
	var points: PackedVector2Array = lost(6)
	points.append(Vector2.ONE)
	print(ints, " ", bytes, " ", texts, " ", points)


func from_texts() -> void:
	var text: String = lost(1)
	print("text ", text.length(), " ", text + "b", " ", text == "")
	text += "c"
	var called: StringName = lost(2)
	print("name ", called == &"", " ", called.length())
	var path: NodePath = lost(3)
	print("path ", path.is_empty(), " ", path.get_name_count())


func from_objects() -> void:
	var callable: Callable = lost(1)
	print("callable ", callable.is_valid(), " ", callable.is_null())
	var pinged: Signal = lost(2)
	print("signal ", pinged.is_null())
	var rid: RID = lost(3)
	print("rid ", rid.is_valid())
	var transform: Transform3D = lost(4)
	print("transform ", transform.origin)
	var projection: Projection = lost(5)
	print("projection ", projection.x)


func from_loop(items: Array) -> void:
	for item: Dictionary in items:
		print("item ", item.size(), " ", item.has("a"))


func from_loop_locals() -> void:
	for step in 3:
		var list: Array = lost(step) if step != 1 else [step]
		print("step ", list.size())
		list.append(step)


# The second block's variables take the place of the first's.
func from_reused_slot() -> void:
	if true:
		var map: Dictionary = { "a": 1 }
		var text := "first"
		print(map, text)
	if true:
		var list: Array = lost(1)
		var path: NodePath = lost(2)
		print("reused ", list.size(), " ", path.is_empty())


func from_default(list: Array = lost(1), map: Dictionary = lost(2), text: String = lost(3)) -> void:
	print("default ", list.size(), " ", map.size(), " ", text.length())


func from_captured() -> void:
	var list: Array = lost(1)
	var use := func() -> int: return list.size() + 5
	print("captured ", use.call())


func from_match(value: int) -> void:
	match value:
		3:
			var list: Array = lost(1)
			print("match ", list.size())


func from_coroutine() -> void:
	var list: Array = await lost(1)
	var map: Dictionary = lost(2)
	await resumed
	print("coroutine ", list.size(), " ", map.size())


func from_members() -> void:
	print("members ", member_list.size(), " ", member_map.has("a"), " ", static_list.is_empty())


func from_result() -> Array:
	var list: Array = lost(1)
	return list
