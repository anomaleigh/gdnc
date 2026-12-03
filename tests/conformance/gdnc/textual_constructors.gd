# String, StringName and NodePath built from one another (the engine's own
# constructor for the argument's type, which compiled code calls directly
# when that type is known): constants, typed variables, a node's name, an
# empty value, and an untyped value (the lookup by argument type).
func test():
	var text := "Path/To:prop"
	var name := &"Spawned7"
	var path := NodePath("Child/Grand:position")
	var empty := ""
	print(String(name), " ", StringName(text), " ", NodePath(text), " ", String(path), " ", String(text))
	print(typeof(String(name)), " ", typeof(StringName(text)), " ", typeof(NodePath(text)), " ", typeof(StringName(name)))
	print(String(name).length(), " ", StringName(text) == &"Path/To:prop", " ", NodePath(text).get_subname_count(), " [", String(StringName(empty)), "]")
	var node := Node.new()
	node.name = &"Hero"
	var total := 0
	for i in 3:
		total += String(node.name).length()
	print(total, " ", String(node.get_path()) == String(NodePath("Hero")))
	node.free()
	var loose = &"loose"
	print(String(loose), " ", typeof(String(loose)))
