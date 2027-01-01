# Array's front(), back(), has() and find(), which compiled code reads in the
# engine's memory (gdnc::array_element(), gdnc::array_find()): every kind of
# value it compares itself and those it leaves to the engine, typed, untyped,
# constant (read-only) and empty Arrays, Strings beside StringNames, NaN and
# -0.0, freed objects, a value a typed Array converts or refuses, and a result
# written over the Array it came from.
const FIXED := [3, "three", &"three", null]
const NONE := []


class Item:
	var n := 0

	func _init(p_n: int) -> void:
		n = p_n


class Child extends Item:
	pass


func ends() -> void:
	var ints: Array[int] = [4, 5, 6]
	var first: int = ints.front()
	var last: int = ints.back()
	print(first, " ", last, " ", FIXED.front(), " ", FIXED.back())
	var one := ["only"]
	print(one.front(), " ", one.back())
	var nested := [[1, 2], {"a": 1}]
	nested.front().append(3) # The same Array, not a copy.
	nested.back().b = 2
	print(nested)
	var items: Array[Item] = [Item.new(7), Item.new(8)]
	var item: Item = items.back()
	items.clear()
	print(item.n)
	var chain := [[["deep"], 1], 2]
	chain = chain.front() # Over the Array that holds it.
	print(chain)
	chain = chain.front()
	print(chain)
	var wide: float = [1, 2].front()
	print(wide)


func searches() -> void:
	var mixed := [null, true, 1, 1.0, "a", &"b", "", Vector2i(1, 2), Vector3i(1, 2, 3), Vector4i(1, 2, 3, 4), Rect2i(1, 2, 3, 4), Vector2(1, 2), Color.RED, [1], {"k": 1}, NAN, -0.0, ^"a", 1]
	for value in [null, true, false, 1, 0, 2, 1.0, 0.0, 2.5, NAN, "a", &"a", "b", &"b", "", &"", "zz", Vector2i(1, 2), Vector2i(2, 1), Vector3i(1, 2, 3), Vector4i(1, 2, 3, 4), Rect2i(1, 2, 3, 4), Vector2(1, 2), Color.RED, [1], [2], {"k": 1}, ^"a"]:
		print(value, " ", mixed.has(value), " ", mixed.find(value))
	print(FIXED.has(3), FIXED.has("three"), FIXED.find(&"three"), FIXED.has(null), FIXED.find(4))
	print(NONE.has(1), NONE.find("x"))
	print(mixed.find(1, 3), " ", mixed.find(1, -1), " ", mixed.find(1, 99))
	var names: Array[StringName] = [&"run", &"jump", &""]
	print(names.has(&"jump"), names.find(&"walk"), names.has("jump"), names.find("run"), names.find(&""))
	var texts: Array[String] = ["run", "jump", ""]
	print(texts.has("jump"), texts.find("walk"), texts.has(&"jump"), texts.find(&"run"), texts.find(""))
	var floats: Array[float] = [1.0, 2.5]
	print(floats.has(1), floats.find(2.5), floats.has(2))
	var bools: Array[bool] = [false]
	print(bools.has(true), bools.find(false))
	var at: int = names.find(&"jump")
	var there: bool = names.has(&"jump")
	print(at, there)


func objects() -> void:
	var a := Item.new(1)
	var b := Child.new(2)
	var loose := [a, null, b]
	print(loose.has(a), loose.find(b), loose.find(null), loose.has(Item.new(1)))
	var typed: Array[Item] = [a, b]
	print(typed.has(b), typed.find(a), typed.has(null), typed.find(Item.new(1)))
	var node := Node.new()
	var other := Node.new()
	var nodes := [node, other]
	print(nodes.find(other), nodes.has(self))
	other.free()
	print(nodes.find(other), nodes.has(other), nodes.find(node), nodes.find(null), nodes.has(self))
	node.free()
	print(nodes.find(other), nodes.find(node), nodes.has(null), nodes.size())
	var last = nodes.back()
	print(is_instance_valid(last), is_instance_valid(nodes.front()))
	var kept: Array[Node] = [Node.new()]
	var gone = kept.front()
	gone.free()
	print(kept.size(), is_instance_valid(kept.back()), kept.has(null))


func empty_front() -> void:
	var empty := []
	print(empty.front())


func empty_back() -> void:
	var empty: Array[int] = []
	print(empty.back())


func refused_has() -> void:
	var ints: Array[int] = [1, 2]
	print(ints.has("text"))


func refused_find() -> void:
	var ints: Array[int] = [1, 2]
	print(ints.find("text"))


func refused_object() -> void:
	var children: Array[Child] = [Child.new(1)]
	print(children.has(Item.new(1)))


func test():
	ends()
	searches()
	objects()
	empty_front()
	empty_back()
	refused_has()
	refused_find()
	refused_object()
