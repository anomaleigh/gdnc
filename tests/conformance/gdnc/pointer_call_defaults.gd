# Engine methods left to fill in math, String, StringName and null-object
# defaults, called by pointer: the defaults are the engine's. Typed-array
# results (the method's own array, typed as the method types it) stored in
# untyped and typed variables alike.
func test():
	var root := Node.new()
	for i in 3:
		var child := Node2D.new()
		child.name = "C%d" % i
		root.add_child(child)
		child.owner = root # find_child() and find_children() default to owned nodes only.
	var kids := root.get_children()
	var typed: Array[Node] = root.get_children()
	var untyped = root.get_children()
	print(kids.size(), " ", typed.size(), " ", untyped.size(), " ", kids.is_typed(), " ", typed.get_typed_class_name(), " ", untyped.get_typed_class_name())
	for kid in root.get_children():
		print(kid.name)
	var found := root.find_children("C*")
	print(found.size())
	var target := Node2D.new()
	target.position = Vector2(4, 3)
	print(target.position.move_toward(Vector2.ZERO, 1.0))
	print(target.to_global(Vector2(1, 1)))
	print(root.get_node_or_null(^"C1").name)
	var sorted := PackedStringArray(["b", "a"])
	sorted.sort()
	print(sorted, " ", "a,b,,c".split(","), " ", "a b".split(" ", false))
	var tween_owner := Node.new()
	print(tween_owner.has_meta(&"m"), " ", tween_owner.get_meta(&"m", 5))
	print(root.find_child("C2").name, " ", root.find_child("C2", false).name)
	var turned := Node3D.new()
	turned.look_at_from_position(Vector3(1, 2, 3), Vector3.ZERO)
	print(turned.basis.z.snappedf(0.001), " ", turned.position)
	turned.look_at_from_position(Vector3(0, 0, 5), Vector3.ZERO, Vector3.RIGHT, true)
	print(turned.basis.x.snappedf(0.001))
	print(turned.tr("hello"), " ", turned.tr("hello", &"ctx"))
	turned.free()
	tween_owner.free()
	target.free()
	root.free()
