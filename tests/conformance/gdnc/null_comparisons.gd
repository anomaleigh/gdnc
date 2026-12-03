# `x == null` and `x != null`, either way round, are answered in place
# (gdnc::is_null()): nil equals null, an object does when it is null or
# freed, anything else does not, and the comparison never fails. Each kind,
# typed and untyped, into a bool and into a Variant, and null passed as a
# value (an argument, a default, a Dictionary.get() fallback).

class Thing:
	var name := "thing"


func pass_through(value: Variant = null) -> Variant:
	return value


func test() -> void:
	var freed := Node.new()
	freed.free()
	var held := RefCounted.new()
	var node := Node.new()
	var values: Array = [null, true, false, 0, 7, 0.0, NAN, "", "a", &"", [], {}, Vector2(), Color(), Callable(), PackedInt32Array(),
			NodePath(), RID(), Transform3D(), held, freed, node, Thing.new()]
	for value in values:
		var equal := value == null
		var not_equal := value != null
		var reversed := null == value
		var reversed_not := null != value
		var untyped = value == null
		print(type_string(typeof(value)), " ", [equal, not_equal, reversed, reversed_not, untyped, value != null])

	var typed_node: Node = node
	var untyped_freed = freed
	var typed_thing: Thing = null
	var count := 0
	if typed_node != null:
		count += 1
	if untyped_freed == null:
		count += 10
	if typed_thing == null:
		count += 100
	typed_thing = Thing.new()
	if null != typed_thing:
		count += 1000
	print("count ", count)
	node.free()
	print("after free ", typed_node == null, " ", typed_node != null)

	var i := 3
	var text := "x"
	var vector := Vector2(1, 2)
	print(i == null, " ", text != null, " ", vector == null, " ", null == null, " ", null != null)

	print(pass_through(), " ", pass_through(null), " ", [null, pass_through(null) == null])
	var d := {"a": 1}
	print(d.get("b"), " ", d.get("a"), " ", d.get("b", null), " ", d.get("a", null))
	var untyped_d = d
	print(untyped_d.get("b", null), " ", untyped_d.get("missing"))
