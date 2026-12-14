# Values typed as objects compared with == and != (each other, null, a
# freed object, self), a null object held as one (an engine method's
# null result), get_class() and is_class() on values typed as classes a
# compiled script or a coroutine's state can and cannot be, and StringName
# results of engine methods, compared with the interpreter.

class Waiter:
	signal go

	func waits() -> int:
		await go
		return 1


class Holder:
	var node: Node
	var other: Node


func compare(a: Node, b: Node) -> Array:
	return [a == b, a != b, b == a, b != a]


func compare_counted(a: RefCounted, b: RefCounted) -> Array:
	return [a == b, a != b]


func test():
	var first := Node.new()
	var second := Node.new()
	var none: Node = null
	print("nodes ", compare(first, second), " ", compare(first, first), " ", compare(first, none), " ", compare(none, none))
	var holder := Holder.new()
	holder.node = first
	print("members ", holder.node == holder.other, " ", holder.other == none, " ", holder.node != holder.other)
	print("self ", first == self, " ", self == first, " ", none != self, " ", self == self)
	var counted := RefCounted.new()
	var also: RefCounted = counted
	print("counted ", compare_counted(counted, also), " ", compare_counted(counted, RefCounted.new()), " ", compare_counted(counted, null))

	# An engine method's null object, held as an object.
	var missing = first.get_node_or_null("missing")
	var typed_missing: Node = first.get_node_or_null("missing")
	print("missing ", typeof(missing), " ", missing == null, " ", typed_missing == none, " ", typed_missing == first, " ", is_instance_valid(missing))
	print("missing compared ", compare(typed_missing, none), " ", compare(typed_missing, first))

	var gone := Node.new()
	var kept = gone
	gone.free()
	print("freed ", kept == null, " ", kept == missing, " ", kept != first)

	# Reflection: a script and a coroutine's state held as RefCounted, Resource and Object.
	var script: RefCounted = get_script()
	var resource: Resource = get_script()
	var waiter := Waiter.new()
	var state: RefCounted = waiter.call("waits")  # The state, not awaited.
	var object: Object = state
	print("classes ", script.get_class(), " ", resource.get_class(), " ", state.get_class(), " ", object.get_class(), " ", counted.get_class(), " ", first.get_class())
	for name in [&"GDScript", &"Script", &"Resource", &"RefCounted", &"GDScriptFunctionState", &"GDNCFunctionState", &"GDNCScript", &"ScriptExtension", &"Node"]:
		print("is_class ", name, " ", script.is_class(name), " ", resource.is_class(name), " ", state.is_class(name), " ", object.is_class(name), " ", counted.is_class(name), " ", first.is_class(name))
	print("is ", script is GDScript, " ", script is Script, " ", script is ScriptExtension, " ", resource is ScriptExtension, " ", state is RefCounted)
	print("is_class strings ", script.is_class("GDScript"), " ", state.is_class("GDScriptFunctionState"), " ", counted.is_class("RefCounted"))
	waiter.go.emit()
	print("state done")

	# StringName results, into typed and untyped variables, and compared.
	first.name = &"First"
	var name: StringName = first.get_name()
	var untyped_name = first.get_name()
	var domain: StringName = first.get_translation_domain()
	print("names ", name, " ", untyped_name, " ", typeof(untyped_name), " ", domain, " ", name == &"First", " ", first.get_name() == second.get_name())
	for i in 3:
		name = second.get_name()
	print("names again ", name, " ", typeof(name))
	first.free()
	second.free()
