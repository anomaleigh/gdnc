# Calls by name on an object that has been freed, and a loop over one: the
# error, as Godot reports it with a debugger attached. Without one, Godot
# calls into the freed memory in debug builds too, and crashes.
extends Node


class Held:
	extends Node
	signal pinged
	var number: int = 1

	func help(by: int) -> void: print("helped ", number + by)
	func give() -> int: return number
	func shared(by: int) -> int: return number + by
	func leave() -> void:
		var me = self
		free()
		me.help(1)


func shared(by: int) -> int: return by
func quiet(_a = null) -> void: print("called")
func takes(o: Held) -> void: print("took ", is_instance_valid(o))
func takes_node(o: Node) -> void: print("took ", is_instance_valid(o))


func test():
	print("start")
	typed_call()
	typed_call_result()
	untyped_call()
	untyped_call_result()
	own_name_call()
	own_name_result()
	untyped_engine_call()
	untyped_engine_void()
	by_name_call()
	by_name_callv()
	by_name_deferred()
	by_name_get()
	by_name_set()
	awaited_call()
	iterated()
	iterated_and_freed_inside()
	freed_self_calls()
	freed_again()
	freed_again_typed()
	print("end")


func typed_call() -> void:
	var o: Held = Held.new()
	o.free()
	o.help(1)
	print("after typed_call")


func typed_call_result() -> void:
	var o: Held = Held.new()
	o.free()
	print(o.give())
	print("after typed_call_result")


func untyped_call() -> void:
	var o = Held.new()
	o.free()
	o.help(1)
	print("after untyped_call")


func untyped_call_result() -> void:
	var o = Held.new()
	o.free()
	print(o.give())
	print("after untyped_call_result")


func own_name_call() -> void:
	var o = Held.new()
	o.free()
	o.shared(1)
	print("after own_name_call")


func own_name_result() -> void:
	var o = Held.new()
	o.free()
	print(o.shared(1))
	print("after own_name_result")


func untyped_engine_call() -> void:
	var o = Held.new()
	o.free()
	print(o.get_child_count())
	print("after untyped_engine_call")


func untyped_engine_void() -> void:
	var o = Held.new()
	o.free()
	o.queue_free()
	print("after untyped_engine_void")


func by_name_call() -> void:
	var o = Held.new()
	o.free()
	print(o.call("give"))
	print("after by_name_call")


func by_name_callv() -> void:
	var o = Held.new()
	o.free()
	print(o.callv("help", [1]))
	print("after by_name_callv")


func by_name_deferred() -> void:
	var o = Held.new()
	o.free()
	o.call_deferred("help", 1)
	print("after by_name_deferred")


func by_name_get() -> void:
	var o = Held.new()
	o.free()
	print(o.get("number"))
	print("after by_name_get")


func by_name_set() -> void:
	var o = Held.new()
	o.free()
	o.set("number", 2)
	print("after by_name_set")


func awaited_call() -> void:
	var o: Held = Held.new()
	o.free()
	await o.help(1)
	print("after awaited_call")


func iterated() -> void:
	var o = Held.new()
	o.free()
	for i in o: print(i)
	print("after iterated")


class Counter:
	extends Node
	func _iter_init(_state: Array) -> bool: return true
	func _iter_next(_state: Array) -> bool: return true
	func _iter_get(_state: Variant) -> int: return 1


func iterated_and_freed_inside() -> void:
	var counter = Counter.new()
	for i in counter:
		print("once")
		counter.free()
	print("after iterated_and_freed_inside")


func freed_self_calls() -> void:
	Held.new().leave()
	print("after freed_self_calls")


func freed_again() -> void:
	var o = Held.new()
	o.free()
	o.free()
	print("after freed_again")


func freed_again_typed() -> void:
	var o: Held = Held.new()
	o.free()
	o.free()
	print("after freed_again_typed")
