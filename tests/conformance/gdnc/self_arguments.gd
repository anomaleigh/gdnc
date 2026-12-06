# `self` passed as an argument: to a compiled function's native entry and to
# engine methods, without the type check another object needs (it cannot be
# freed while its own function runs), its Variant made in place; the
# callee gets the same object.
class Counted:
	var label := "counted"

	func label_of(other: Counted) -> String:
		return other.label

	func pass_self() -> String:
		return "%s %s %s" % [label_of(self), described(self), [self].has(self)]

	func described(value) -> String:
		return value.label


class Child extends Node:
	func depth_of(node: Node) -> int:
		return node.get_index() + 1

	func run(parent: Node) -> String:
		var parts := []
		parts.append(depth_of(self))
		parts.append(parent.is_ancestor_of(self))
		parts.append(is_ancestor_of(self))
		parts.append(parent.get_children().has(self))
		parts.append(own(self) == self)
		var holder := Node.new()
		holder.set_meta(&"who", self)
		parts.append(holder.get_meta(&"who") == self)
		holder.free()
		return str(parts)

	func own(node: Child) -> Child:
		return node


func test():
	var counted := Counted.new()
	print(counted.pass_self())
	var parent := Node.new()
	parent.add_child(Node.new())
	var child := Child.new()
	parent.add_child(child)
	print(child.run(parent))
	parent.free()
