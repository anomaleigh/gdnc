# `Class.new()` of an engine class is made straight into its target: an
# untyped or typed local, a member, a temporary used at once, or nothing (a
# discarded call), replacing what the target held.
var member: Object
var counted: RefCounted


func test() -> void:
	var untyped = 5
	untyped = RefCounted.new()
	print(untyped.get_class(), " ", untyped.get_reference_count())
	var typed: Node = Node.new()
	print(typed.get_class(), " ", typed.get_child_count())
	typed.free()
	member = Object.new()
	print(member.get_class())
	member.free()
	counted = RefCounted.new()
	var first := counted
	counted = RefCounted.new()
	print(first.get_reference_count(), " ", counted.get_reference_count(), " ", first != counted)
	RefCounted.new()
	print(RefCounted.new().get_reference_count())
	for i in 3:
		untyped = RefCounted.new()
	print(untyped.get_reference_count())
