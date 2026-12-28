# A constant Array or Dictionary typed with an engine class keeps that type:
# it is given to a parameter of the same type, as in GDScript.
const NO_LOOKS: Dictionary[String, Material] = {"base": null, "glow": null}
const NO_NODES: Array[Node] = [null, null]
const NESTED: Dictionary = {"looks": NO_LOOKS, "nodes": NO_NODES}


func test():
	print(count_looks(NO_LOOKS), " ", count_nodes(NO_NODES))
	print(NO_LOOKS.get_typed_value_class_name(), " ", NO_NODES.get_typed_class_name())
	var looks: Dictionary = NESTED["looks"]
	var nodes: Array = NESTED["nodes"]
	print(looks.get_typed_value_class_name(), " ", nodes.get_typed_class_name(), " ", NO_LOOKS.is_read_only())


func count_looks(looks: Dictionary[String, Material]) -> int:
	return looks.size()


func count_nodes(nodes: Array[Node]) -> int:
	return nodes.size()
