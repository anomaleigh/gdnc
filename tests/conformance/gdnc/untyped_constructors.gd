# Constructors of untyped arguments (ScriptEmitter::emit_construct()): the
# constructor Variant::construct() picks, called directly where each
# argument holds exactly its parameter's type, including the copy
# constructor reading a source it converts from (THROUGH_COPY); any other
# argument type through the engine (an int for a float, a wrong type's
# error). Copies of String, StringName and NodePath (typed and untyped),
# packed array copies that do not share, and a typed temporary swapped
# into an untyped variable whose old value (an object) is released at
# the assignment, as the interpreter's copy releases it. Typed heap results
# built inside the target (gdnc::construct_in()).
class Noisy:
	var name := ""
	func _init(p_name: String) -> void:
		name = p_name
	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)


func untyped(value) -> Variant:
	return value


func test():
	var t2 = untyped(Transform2D(0.5, Vector2(1, 2)))
	var t3 = untyped(Transform3D(Basis(Vector3.UP, 0.25), Vector3(1, 2, 3)))
	var q = untyped(Quaternion(Vector3.RIGHT, 0.75))
	var b = untyped(Basis(Vector3.FORWARD, 1.5))
	var p = untyped(Projection.create_perspective(60.0, 1.5, 0.1, 100.0))
	print(Transform2D(t2), " ", AABB(untyped(AABB(Vector3(1, 2, 3), Vector3(4, 5, 6)))))
	print(Transform3D(t3), " ", Basis(b))
	print(Basis(q), " ", Quaternion(b))
	print(Projection(t3), " ", Transform3D(p))
	print(Projection(p) == p, " ", Projection(b))
	var big = untyped(Vector3(1e10, -2.5, NAN))
	print(Vector3i(big), " ", Vector2i(untyped(Vector2(-7.9, 7.9))), " ", Vector4i(untyped(Vector4(1.5, -1.5, INF, -INF))))
	print(Vector3(untyped(Vector3i(1, -2, 3))), " ", Vector2(untyped(Vector2i(4, 5))), " ", Vector4(untyped(Vector4i(6, 7, 8, 9))))
	print(Transform2D(untyped(0.5), untyped(Vector2(3, 4))), " ", Transform2D(untyped(1), untyped(Vector2(3, 4))))
	print(AABB(untyped(Vector3(1, 2, 3)), untyped(Vector3(4, 5, 6))), " ", AABB(untyped(Vector3i(1, 2, 3)), untyped(Vector3(4, 5, 6))))
	print(Transform3D(untyped(Basis()), untyped(Vector3(1, 1, 1))), " ", Basis(untyped(Vector3.UP), untyped(2)))
	print(Transform2D(untyped(Vector2(1, 0)), untyped(Vector2(0, 1)), untyped(Vector2(5, 6))))
	var sn = untyped(&"name")
	var np = untyped(NodePath("a/b:c"))
	var s = untyped("text")
	var typed_sn: StringName = &"typed"
	var typed_s := "typed text"
	print(StringName(sn), " ", typeof(StringName(sn)), " ", NodePath(np), " ", String(sn), " ", StringName(s), " ", String(np))
	print(StringName(typed_sn), " ", String(typed_s), " ", typeof(String(typed_sn)))
	var ints = untyped(PackedInt32Array([1, 2]))
	var copy = PackedInt32Array(ints)
	copy.append(3)
	var from_array = PackedInt32Array(untyped([4, 5.5]))
	print(ints, " ", copy, " ", from_array, " ", PackedStringArray(untyped(["x", 1])))
	# Typed heap results built inside the variable's Variant
	# (gdnc::construct_in()): from a packed array, a conversion, and a
	# variable built from itself (its arguments read before it changes).
	var typed_ints := PackedInt32Array([7, 8])
	var as_array: Array = Array(typed_ints)
	var name_text := "a name"
	var as_name: StringName = StringName(name_text)
	var path: NodePath = NodePath(name_text)
	var self_built: Array = [1, Noisy.new("in self_built")]
	self_built = Array(self_built)
	var dict := {"k": 1}
	var dict_copy: Dictionary = Dictionary(dict)
	dict_copy["k"] = 2 # Shared: a Dictionary's copy constructor shares.
	print(as_array, " ", as_name, " ", typeof(as_name), " ", path, " ", self_built.size(), " ", dict)
	self_built = []
	var r = Noisy.new("old")
	r = PackedInt32Array() # The object is freed here.
	print("after the assignment ", r)
	r = "x" + str(1)
	print(r)
	print(bad_constructor())


func bad_constructor() -> Variant:
	var result = "kept"
	result = Transform2D(untyped(Basis())) # Runtime error.
	return result
