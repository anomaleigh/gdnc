# is_instance_of() with a script of the project as the type, which compiled
# code answers natively (gdnc::script_instance_of()): instances of the
# script and of scripts extending it, other objects, null, values that are
# not objects, an object whose script was replaced, the script itself, and
# a freed object, whose error the full call reports.
class Base:
	pass


class Child extends Base:
	pass


class Other:
	pass


func test() -> void:
	var base := Base.new()
	var child := Child.new()
	var other := Other.new()
	print(is_instance_of(base, Base), " ", is_instance_of(child, Base), " ", is_instance_of(base, Child))
	print(is_instance_of(other, Base), " ", is_instance_of(null, Base), " ", is_instance_of(3, Base))
	var untyped: Variant = child
	print(is_instance_of(untyped, Child), " ", is_instance_of(Base, Base))
	var swapped := Base.new()
	swapped.set_script(Other)
	print(is_instance_of(swapped, Base), " ", is_instance_of(swapped, Other))
	var node := Node.new()
	print(is_instance_of(node, Base))
	node.free()
	print(is_instance_of(node, Base))
