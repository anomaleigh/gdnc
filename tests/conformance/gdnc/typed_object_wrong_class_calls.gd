# A typed variable keeps an object of another class in release builds. Passed
# on from there, a script function's typed parameter refuses it, in release
# builds too (GDScriptFunction::call() checks every argument), and so does a
# typed member set from outside (GDScriptInstance::set()), while a typed
# return leaves the function. In debug builds the assignment stops each function.
extends Node

signal resumed


class Holder:
	var held: Node2D
	var kept: Node2D

	func _init(first: Node2D = null):
		kept = first

	func take(item: Node2D):
		print("holder took ", item is Node2D)


class Heir extends Holder:
	func take(item: Node2D):
		super(item)
		print("heir took ", item is Node2D)


func take(item: Node2D) -> int:
	print("took ", item is Node2D)
	return 5


func take_second(count: int, item: Node2D):
	print("took second ", count, " ", item is Node2D)


# A parameter of a base class of the variable's, which the object is not of either.
func take_base(item: CanvasItem):
	print("took base ", item is CanvasItem)


static func take_static(item: Node2D):
	print("took static ", item is Node2D)


func take_waiting(item: Node2D):
	await resumed
	print("took waiting ", item is Node2D)


func own(object):
	var typed: Node2D = object
	take(typed)
	print("own done")


func second(object):
	var typed: Node2D = object
	take_second(3, typed)
	print("second done")


func base(object):
	var typed: Node2D = object
	take_base(typed)
	print("base done")


func statics(object):
	var typed: Node2D = object
	take_static(typed)
	print("static done")


func waiting(object):
	var typed: Node2D = object
	take_waiting(typed)
	print("waiting done")


func method(object, holder: Holder):
	var typed: Node2D = object
	holder.take(typed)
	print("method done")


func made(object):
	var typed: Node2D = object
	var holder = Holder.new(typed)
	print("made ", holder != null and holder.kept is Node2D)


func by_lambda(object):
	var typed: Node2D = object
	var lambda := func(item: Node2D): print("lambda took ", item is Node2D)
	lambda.call(typed)
	print("lambda done")


func member(object, holder: Holder):
	var typed: Node2D = object
	holder.held = typed
	print("member ", holder.held)


func give(object) -> Node2D:
	var typed: Node2D = object
	return typed


func given(object):
	var got: Variant = give(object)
	print("given ", got)


func tests(object):
	var typed: Node2D = object
	print("is ", typed is Node2D, " ", typed is CanvasItem, " as ", typed as Node2D)


func test():
	var right := Node2D.new()
	var wrong := RefCounted.new()
	var other := Node.new()
	var holder := Holder.new()
	var heir := Heir.new()
	for object in [right, wrong, other, null]:
		if object != right:
			print("- ", object)
		own(object)
		second(object)
		base(object)
		statics(object)
		waiting(object)
		method(object, holder)
		method(object, heir)
		made(object)
		by_lambda(object)
		if object != right:
			member(object, holder)
			given(object)
			tests(object)
	resumed.emit()
	right.free()
	other.free()
	print("done")
