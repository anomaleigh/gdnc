# A script's static variables are initialised before its inner classes': until
# then a typed one holds its type's empty value, not null.
extends Node


class Inner:
	static var text: String = "inner"
	static var name_: StringName = &"inner"
	static var path: NodePath = ^"a/b"
	static var list: Array = [1, 2]
	static var numbers: Array[int] = [1, 2, 3]
	static var table := {"a": 1}
	static var typed_table: Dictionary[String, int] = {"a": 1}
	static var packed: PackedInt32Array = [1, 2]
	static var number := 5
	static var place := Vector3(1, 2, 3)
	static var turn := Transform3D(Basis(), Vector3(1, 2, 3))
	static var call_ := Callable(Node, "new")
	static var untyped = 3
	static var object: Node = null


static var text := Inner.text + "|" + str(Inner.text.length()) + "|" + str(Inner.name_) + "|" + str(Inner.path)
static var lists := str(Inner.list, Inner.list.size(), Inner.numbers, Inner.numbers.size(), Inner.numbers.is_typed(), Inner.packed, Inner.packed.size())
static var tables := str(Inner.table, Inner.table.size(), Inner.typed_table, Inner.typed_table.is_typed(), Inner.table.has("a"))
static var values := str(Inner.number + 1, Inner.place.x, Inner.turn.origin, Inner.call_.is_null(), Inner.untyped, Inner.object)
static var kinds := [typeof(Inner.text), typeof(Inner.name_), typeof(Inner.path), typeof(Inner.list), typeof(Inner.table), typeof(Inner.packed), typeof(Inner.turn), typeof(Inner.untyped)]


func test():
	print(text)
	print(lists)
	print(tables)
	print(values)
	print(kinds)
	print(Inner.text, Inner.numbers, Inner.table, Inner.packed, Inner.turn.origin)
	var other: GDScript = load("res://gdnc/static_defaults_reload.notest.gd")
	print(other.first)
	print(other.reload(), " ", other.first)
