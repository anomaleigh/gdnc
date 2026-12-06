# Engine methods with Variant parameters or results (set_meta(), get_meta(),
# ConfigFile, Object.get()/set(), callv()) take the pointer call: each
# Variant argument by its address, a missing one as its default, the result
# written into a Variant. Values of every kind go through unchanged, and
# errors are the Variant call's.
class Holder:
	var value = 5

	static func twice(x: int) -> int:
		return x * 2


func test():
	var node := Node.new()
	var values = [1, 2.5, true, "text", &"name", Vector2(1, 2), [1, [2]], {"k": "v"}, null, node, Holder.new()]
	for value in values:
		node.set_meta(&"m", value)
		var back = node.get_meta(&"m")
		print(type_string(typeof(back)), " ", back is Object or back == value)
	var typed: int = node.get_meta(&"missing", 7)
	print(typed)
	print(node.get_meta(&"missing", null))
	var config := ConfigFile.new()
	config.set_value("s", "k", [1, 2])
	print(config.get_value("s", "k"))
	print(config.get_value("s", "absent", "fallback"))
	print(config.get_value("s", "absent"))
	var holder := Holder.new()
	holder.set("value", "changed")
	print(holder.get("value"), " ", holder.get("absent"))
	var as_float: float = holder.get("value") if false else node.get_meta(&"missing", 1.5)
	print(as_float)
	print(holder.callv("twice", [21]))
	print(node.has_meta(&"m"), " ", node.get_meta_list())
	node.remove_meta(&"m")
	print(node.has_meta(&"m"))
	node.free()
	print("done")
