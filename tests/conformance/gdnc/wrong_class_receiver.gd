# A typed variable keeps an object of another class in release builds. An
# engine method of the variable's class called on it would use its memory as
# that class's: Godot's release interpreter does, and crashes. A compiled one
# reports the call and leaves the function. In debug builds the assignment
# stops each function.
extends Node

class Holder extends Node:
	signal said(what)
	var count := 3
	var list: Array[int] = [1]

	func own() -> int:
		return 1


var kept: Node


func leaves(object):
	var typed: Node = object
	typed.queue_free()
	print("not reached, or right ", typed.is_queued_for_deletion())


func counts(object):
	var typed: Node2D = object
	print("position ", typed.to_local(Vector2(3, 4)))


func by_script(object):
	var typed: Holder = object
	print("children ", typed.get_child_count())


func with_variants(object):
	var typed: Node = object
	typed.set_meta("a", 1)
	typed.propagate_call("own", [])
	print("propagated ", typed.get_meta("a"))


func by_member(object):
	kept = object
	print("member ", kept.get_child_count())


func on_result(object):
	var typed: Node = object
	print("name ", typed.get_path_to(typed))


# What is looked up by name, or tested where it is used, finds nothing.
func others(object):
	var typed: Holder = object
	print("own ", typed.own())
	print("count ", typed.count, " ", typed.list)
	typed.count += 1
	typed.list.append(2)
	typed.said.connect(func(what): print("said ", what))
	typed.said.emit("x")
	typed.name = "n"
	print("name ", typed.name)
	print("callable ", typed.get_child_count.is_valid())
	print("others done")


func looped(objects: Array):
	for typed: Node in objects:
		print("loop ", typed.get_child_count())


func returned(object) -> Node:
	return object


func on_returned(object):
	print("returned ", returned(object).get_child_count())


func waits(object):
	var typed: Node = object
	await typed.tree_exited
	print("waited")


func freed(object):
	var typed: Node = object
	typed.free()
	print("free done")


func test():
	var right := Holder.new()
	var other := Node2D.new()
	for object in [RefCounted.new(), Resource.new(), right, other, null]:
		print("- ", object is Node, " ", object is Holder)
		counts(object)
		by_script(object)
		with_variants(object)
		by_member(object)
		on_result(object)
		others(object)
		looped([object])
		on_returned(object)
		waits(object)
	kept = null
	freed(RefCounted.new())
	if not OS.is_debug_build(): # Godot's debug interpreter leaks it after the error.
		var counted = Resource.new()
		counted.free()
		print("still here ", counted.resource_name == "")
	leaves(RefCounted.new())
	leaves(right)
	leaves(other)
	# Calls on objects of the right class still work after the errors.
	var fresh: Node = Holder.new()
	fresh.add_child(Node.new())
	print("fresh ", fresh.get_child_count())
	fresh.free()
	print("done")
