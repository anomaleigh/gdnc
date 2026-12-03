# Engine method calls and properties whose arguments or results are Strings,
# StringNames, NodePaths, Arrays, Callables or packed arrays, which compiled
# code passes by pointer when the value's type is exactly the parameter's:
# their results; that a String set is a copy (changing the variable after
# leaves the property); conversions (a String where a StringName goes) and
# typed arrays, which stay on the Variant call; and results stored in
# untyped, same-typed and differently typed variables.
signal ping(value: int)

var heard := 0


func on_ping(value: int) -> void:
	heard += value


func test():
	var text := "GDNC heap values"
	var encoded := Marshalls.utf8_to_base64(text)
	var raw: PackedByteArray = Marshalls.base64_to_raw(encoded)
	print(encoded, " ", raw.size(), " ", Marshalls.raw_to_base64(raw), " ", Marshalls.base64_to_utf8(encoded))
	var untyped = Marshalls.utf8_to_base64(text)
	var name_text: String = Marshalls.utf8_to_base64("")
	print(untyped, " [", name_text, "] ", ClassDB.class_exists(&"Node"), " ", ClassDB.class_exists("Node"), " ", ClassDB.class_exists(&"NoSuchClass"))

	var node := Node.new()
	node.name = &"First"
	print(node.name, " ", node.get_name())
	var second := "Second"
	node.name = second # A String: converted, by name.
	var as_name: StringName = node.name
	var as_text: String = node.name
	var as_untyped = node.name
	print(as_name, " ", as_text, " ", as_untyped, " ", typeof(as_name), " ", typeof(as_text), " ", typeof(as_untyped))
	node.set_meta(&"key", [1, 2])
	print(node.has_meta(&"key"), " ", node.get_meta(&"key"), " ", node.get_meta_list())

	var label := Label.new()
	var caption := "caption"
	label.text = caption
	caption += " changed"
	print(label.text, " ", caption, " ", label.get_text().length())
	label.free()

	var callback := Callable(self, &"on_ping")
	print(is_connected(&"ping", callback), " ", connect(&"ping", callback), " ", is_connected(&"ping", callback))
	ping.emit(3)
	disconnect(&"ping", callback)
	print(heard, " ", is_connected(&"ping", callback))

	var path := NodePath("Child/Grandchild")
	var parent := Node.new()
	var child := Node.new()
	child.name = &"Child"
	parent.add_child(child)
	print(parent.has_node(path), " ", parent.has_node(NodePath("Child")), " ", child.get_path(), " ", parent.get_path_to(child))
	parent.free()
	node.free()

	var children: Array[Node] = []
	var holder := Node.new()
	for i in 3:
		holder.add_child(Node.new())
	children = holder.get_children()
	var loose: Array = holder.get_children()
	print(children.size(), " ", loose.size(), " ", children.is_typed(), " ", loose.is_typed())
	holder.free()

	var values := PackedInt32Array([5, 6])
	var bytes := values.to_byte_array()
	print(bytes.size(), " ", Marshalls.raw_to_base64(bytes), " ", values)
