# NodePath constants (`$Child`, `^"a/b:c"`) are built once and shared, as
# the interpreter shares its constants: every use is the same value, and a
# copy changed elsewhere cannot change the constant.
const PATH = ^"Child/Grandchild:position:x"


func describe(path: NodePath) -> String:
	return "%s names %d subnames %d" % [path, path.get_name_count(), path.get_subname_count()]


func test() -> void:
	for i in 3:
		var path = ^"a/b:c"
		print(path, " ", path == ^"a/b:c", " ", describe(path))
	print(describe(PATH))
	var copy := PATH
	copy = NodePath("other")
	print(PATH, " ", copy)
	var root := Node.new()
	var child := Node.new()
	child.name = "Child"
	root.add_child(child)
	for i in 2:
		print(root.get_node(^"Child").name, " ", root.has_node(^"Missing"))
	root.free()
