# What a script can do with an object that has been freed, but the calls in
# freed_object_calls.gd: a release build reports the error and goes on.
extends Node


class Held:
	extends Node
	signal pinged
	var number: int = 1

	func help(by: int) -> void: print("helped ", number + by)
	func give() -> int: return number
	func shared(by: int) -> int: return number + by


func shared(by: int) -> int: return by
func quiet(_a = null) -> void: print("called")
func takes(o: Held) -> void: print("took ", is_instance_valid(o))
func takes_node(o: Node) -> void: print("took ", is_instance_valid(o))


func test():
	print("start")
	typed_read()
	typed_write()
	typed_add()
	untyped_read()
	untyped_write()
	engine_read()
	engine_write()
	engine_number_read()
	engine_number_write()
	untyped_index()
	untyped_index_write()
	typed_signal()
	untyped_signal()
	typed_connect()
	method_value()
	awaited()
	name_in()
	in_list()
	compared()
	cast_script()
	cast_engine()
	is_script()
	is_engine()
	as_text()
	into_typed()
	into_engine()
	into_parameter()
	into_engine_parameter()
	matched()
	bound()
	same()
	kind()
	if OS.is_debug_build(): # Neither release build checks before these.
		typed_missing_arguments()
		into_list()
	print("end")


func typed_read() -> void:
	var o: Held = Held.new()
	o.free()
	print(o.number)
	print("after typed_read")


func typed_write() -> void:
	var o: Held = Held.new()
	o.free()
	o.number = 2
	print("after typed_write")


func typed_add() -> void:
	var o: Held = Held.new()
	o.free()
	o.number += 2
	print("after typed_add")


func untyped_read() -> void:
	var o = Held.new()
	o.free()
	print(o.number)
	print("after untyped_read")


func untyped_write() -> void:
	var o = Held.new()
	o.free()
	o.number = 2
	print("after untyped_write")


func engine_read() -> void:
	var o: Node = Held.new()
	o.free()
	print(o.name)
	print("after engine_read")


func engine_write() -> void:
	var o: Node = Held.new()
	o.free()
	o.name = "b"
	print("after engine_write")


func engine_number_read() -> void:
	var o: Node = Held.new()
	o.free()
	print(o.process_priority)
	print("after engine_number_read")


func engine_number_write() -> void:
	var o: Node = Held.new()
	o.free()
	o.process_priority = 2
	print("after engine_number_write")


func untyped_index() -> void:
	var o = Held.new()
	o.free()
	print(o["number"])
	print("after untyped_index")


func untyped_index_write() -> void:
	var o = Held.new()
	o.free()
	o["number"] = 2
	print("after untyped_index_write")


func typed_signal() -> void:
	var o: Held = Held.new()
	o.free()
	o.pinged.emit()
	print("after typed_signal")


func untyped_signal() -> void:
	var o = Held.new()
	o.free()
	o.pinged.emit()
	print("after untyped_signal")


func typed_connect() -> void:
	var o: Held = Held.new()
	o.free()
	o.pinged.connect(quiet)
	print("after typed_connect")


func method_value() -> void:
	var o: Held = Held.new()
	o.free()
	print(o.help.is_valid())
	print("after method_value")


func awaited() -> void:
	var o: Held = Held.new()
	o.free()
	await o.pinged
	print("after awaited")


func name_in() -> void:
	var o = Held.new()
	o.free()
	print("number" in o)
	print("after name_in")


func in_list() -> void:
	var o = Held.new()
	o.free()
	print(o in [1, 2])
	print("after in_list")


func compared() -> void:
	var o = Held.new()
	o.free()
	print(o == null, " ", o == self, " ", not o)
	print("after compared")


func cast_script() -> void:
	var o = Held.new()
	o.free()
	print(is_instance_valid(o as Held))
	print("after cast_script")


func cast_engine() -> void:
	var o = Held.new()
	o.free()
	print(is_instance_valid(o as Node2D))
	print("after cast_engine")


func is_script() -> void:
	var o = Held.new()
	o.free()
	print(o is Held)
	print("after is_script")


func is_engine() -> void:
	var o = Held.new()
	o.free()
	print(o is Node2D)
	print("after is_engine")


func as_text() -> void:
	var o = Held.new()
	o.free()
	print(str(o))
	print("after as_text")


func into_typed() -> void:
	var o = Held.new()
	o.free()
	var kept: Held = o; print(is_instance_valid(kept))
	print("after into_typed")


func into_engine() -> void:
	var o = Held.new()
	o.free()
	var kept: Node = o; print(is_instance_valid(kept))
	print("after into_engine")


func into_parameter() -> void:
	var o = Held.new()
	o.free()
	takes(o)
	print("after into_parameter")


func into_engine_parameter() -> void:
	var o = Held.new()
	o.free()
	takes_node(o)
	print("after into_engine_parameter")


func matched() -> void:
	var o = Held.new()
	o.free()
	match o:
		null: print("null")
		_: print("other")
	print("after matched")


func bound() -> void:
	var o = Held.new()
	o.free()
	var made: Callable = quiet.bind(o); made.call()
	print("after bound")


func same() -> void:
	var o = Held.new()
	o.free()
	print(is_same(o, o))
	print("after same")


func kind() -> void:
	var o = Held.new()
	o.free()
	print(typeof(o), " ", is_instance_of(o, Node))
	print("after kind")


func typed_missing_arguments() -> void:
	var o: Held = Held.new()
	o.free()
	o.call("help")
	print("after typed_missing_arguments")


func into_list() -> void:
	var o = Held.new()
	o.free()
	var kept: Array[Held] = []; kept.append(o); print(kept.size())
	print("after into_list")
