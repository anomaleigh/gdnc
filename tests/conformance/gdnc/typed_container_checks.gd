# Typed-container checks, which compiled code makes against an empty
# container of the type built once (gdnc::typed_example()): `is` tests,
# typed parameters called untyped (accepted, converted, refused), typed
# assignments and returns. Builtin and engine-class elements, a
# subclass's element type (not the same type), untyped containers, a
# dictionary typed only in its key or value (is compares only typed
# parts; assignment needs both equal), and a script element type (more
# of those: typed_script_containers.gd). A refused return:
# typed_container_returns.gd.
class Item:
	var id := 0


func takes_ints(values: Array[int]) -> int:
	return values.size()


func takes_nodes(values: Array[Node]) -> int:
	return values.size()


func takes_scores(values: Dictionary[String, int]) -> int:
	return values.size()


func takes_items(values: Array[Item]) -> int:
	return values.size()


func give_ints(values) -> Array[int]:
	return values


func test():
	var ints: Array[int] = [1, 2]
	var floats: Array[float] = [1.0]
	var plain := [1, 2]
	var nodes: Array[Node] = []
	var node2ds: Array[Node2D] = []
	var items: Array[Item] = [Item.new()]
	var values: Array = [ints, floats, plain, nodes, node2ds, items, PackedInt32Array([1]), 3]
	for value in values:
		print(value is Array[int], " ", value is Array[float], " ", value is Array[Node], " ", value is Array[Item])

	var scores: Dictionary[String, int] = { "a": 1 }
	var key_only: Dictionary[String, Variant] = { "a": "x" }
	var value_only: Dictionary[Variant, int] = { 1: 2 }
	var names: Dictionary[StringName, int] = { &"a": 1 }
	var untyped := { "a": 1 }
	for value in [scores, key_only, value_only, names, untyped]:
		print(value is Dictionary[String, int], " ", value is Dictionary[String, Variant], " ", value is Dictionary[Variant, int])

	var call := Callable(self, "takes_ints")
	print(call.call(ints), " ", call.call(PackedInt32Array([4, 5, 6])))
	print(Callable(self, "takes_nodes").call(nodes), " ", Callable(self, "takes_scores").call(scores))
	print(Callable(self, "takes_items").call(items))
	print(give_ints(ints))
	var holder: Dictionary[String, int] = scores
	print(holder)
	refuse_floats(floats)
	refuse_value_only(value_only)
	print("end")


func refuse_floats(p_floats):
	print(Callable(self, "takes_ints").call(p_floats)) # Error: invalid argument.


func refuse_value_only(p_value_only):
	print(Callable(self, "takes_scores").call(p_value_only)) # Error: invalid argument.
