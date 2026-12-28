# `as` results, which the cast helpers write with gdnc::clear() and
# assign() and the emitter moves into the target: a value cast to its own
# builtin type (copied; an Array or Dictionary shared, a packed array not
# shared, as Variant::construct() makes a new one), casts that convert,
# engine-class and script casts that fit or give null, and a typed target.
class Item:
	var id := 1


class Other:
	var id := 2


func test():
	var text = "abc"
	var number = 3
	var list = [1, 2]
	var map = { "a": 1 }
	var packed = PackedInt32Array([1, 2])
	var same_text = text as String
	var same_list = list as Array
	var same_map = map as Dictionary
	var same_packed = packed as PackedInt32Array
	same_list.append(3)
	same_map["b"] = 2
	same_packed.append(3)
	print(same_text, " ", number as int, " ", list, " ", map, " ", packed, " ", same_packed)
	print(number as float, " ", "12" as String, " ", list as PackedInt32Array, " ", Vector2i(3, 4) as Vector2)

	var node: Variant = Node2D.new()
	var as_node = node as Node
	var as_control = node as Control
	var item: Variant = Item.new()
	var as_item = item as Item
	var as_other = item as Other
	print(as_node == node, " ", as_control, " ", as_item == item, " ", as_other)
	var typed: Item = item as Item
	print(typed.id)
	for i in 3:
		var again = list as Array
		again = node as Node2D
	node.free()
	test_null_casts()
	print("end")


# A cast that finds no object: to a script class a plain null
# (OPCODE_CAST_TO_SCRIPT), to an engine class the null object it was given.
class Part extends Node:
	var id := 3


func test_null_casts() -> void:
	var holder := Node.new()
	var part := holder.get_node_or_null("missing") as Part
	var node := holder.get_node_or_null("missing") as Node2D
	var untyped = holder.get_node_or_null("missing") as Part
	print(typeof(part), " ", typeof(node), " ", typeof(untyped))
	holder.free()
