# The global functions that print, report or draw random numbers, and
# Object's own methods, which no other test calls (matrix_check.py leaves
# them out: EXCLUDED). A Logger prints what goes to the error stream, which
# conformance.py does not compare; seed() makes the numbers repeat.
extends Node


class Lines extends Logger:
	var lines: Array[String] = []

	func _log_message(message: String, error: bool) -> void:
		lines.append(("err " if error else "out ") + message.c_escape())

	func _log_error(_function: String, _file: String, _line: int, code: String, rationale: String, _editor_notify: bool, error_type: int, _backtraces: Array[ScriptBacktrace]) -> void:
		lines.append("%d %s|%s" % [error_type, code, rationale])


class Heard:
	extends Node
	var what: Array = []

	func _notification(id: int) -> void:
		if id >= 9000:
			what.append(id)

	func _to_string() -> String:
		return "heard " + str(what)


class Quiet:
	var x := 1


var level := 0:
	set(value):
		level = value
		print("level set to ", value)


func untyped(value):
	return value


func test():
	var logger := Lines.new()
	OS.add_logger(logger)
	output("a", 1, 2.5)
	OS.remove_logger(logger)
	for line in logger.lines:
		print(line)
	randoms(3, 8, 0.5, 2.5)
	randoms_untyped(untyped(3), untyped(8), untyped(0.5), untyped(2.5))
	arrays()
	objects()
	bytes()
	rids()


func output(text: String, i: int, f: float) -> void:
	var any = untyped([text, i, null])
	print()
	print_rich("[b]", text, "[/b] ", i)
	print_rich(any)
	print_rich()
	printerr(text, i, f, any)
	printerr()
	prints(text, i, any)
	printt(text, i, f, any, Vector2i(1, 2))
	printt()
	printraw(text, any, "\n")
	printraw("no newline")
	printraw("\n")
	print_verbose("only with --verbose ", any)
	push_error("an error ", text, i, any)
	push_warning("a warning ", f, any)
	push_error(any)
	push_warning(untyped(null))
	push_error(&"name", ^"path", {1: "%s"})
	for function: Callable in [print_rich, printerr, printt, printraw, push_error, push_warning]:
		function.call(text, i)
		function.callv([any, "\n"])
	var kept = push_warning
	kept.bind("bound").call("kept ")


func randoms(low: int, high: int, from: float, to: float) -> void:
	seed(1234)
	print(randi(), " ", randi() % 100, " ", randf(), " ", randi_range(low, high), " ", randi_range(high, low), " ", randf_range(from, to), " ", randf_range(to, from), " ", randfn(from, to))
	print(rand_from_seed(low), " ", rand_from_seed(-1))
	seed(-5)
	var total := 0
	for k in 100:
		total += randi_range(-low, high)
	print(total)
	seed(7)
	var sum := 0.0
	for k in 100:
		sum += randf() + randf_range(-from, to) + randfn(0.0, 1.0)
	print(sum)
	print(randi_range(-9223372036854775807, 9223372036854775807), " ", randi_range(5, 5))


func randoms_untyped(low, high, from, to):
	seed(untyped(1234))
	print(randi(), " ", randf(), " ", randi_range(low, high), " ", randf_range(from, to), " ", randfn(from, to))
	print(randi_range(from, to), " ", randf_range(low, high), " ", randfn(low, high)) # Converted.
	var made = [randi, randf].map(func(function): return function.call())
	print(made, " ", randi_range.call(1, 6), " ", randf_range.callv([1, 2]))
	randomize()
	var drawn := randi_range(1, 6)
	print(drawn >= 1 and drawn <= 6)


func arrays() -> void:
	seed(99)
	var numbers: Array[int] = [1, 2, 3, 4, 5, 6]
	numbers.shuffle()
	print(numbers, " ", numbers.pick_random())
	var mixed = [1, "two", 3.0, null, [4]]
	mixed.shuffle()
	print(mixed, " ", mixed.pick_random(), " ", mixed.pick_random())
	var one: Array[StringName] = [&"only"]
	print(one.pick_random())


func objects() -> void:
	var heard := Heard.new()
	heard.notification(9001)
	heard.notification(9002, true)
	var loose = untyped(heard)
	loose.notification(9003)
	loose.call("notification", 9004)
	print(heard.to_string(), " ", loose.to_string(), " ", heard, " ", str(loose), " %s" % heard)
	print(is_instance_id_valid(heard.get_instance_id()), " ", instance_from_id(heard.get_instance_id()) == heard)
	var id := heard.get_instance_id()
	heard.free()
	print(is_instance_id_valid(id), " ", is_instance_id_valid(untyped(0)))
	print(Quiet.new().to_string().begins_with("<RefCounted#"))
	set_deferred("level", 5)
	set_deferred(untyped(&"level"), untyped(6))
	call_deferred("set", "level", 7)
	print("level ", level)


func bytes() -> void:
	var curve := Curve2D.new()
	curve.bake_interval = 7.0
	var data := var_to_bytes_with_objects({"curve": curve, "n": [1, 2]})
	var back = bytes_to_var_with_objects(data)
	print(back["curve"].bake_interval, " ", back["n"], " ", back["curve"] != curve)
	print(bytes_to_var(var_to_bytes(untyped([1, "x"]))))
	print(error_string(untyped(ERR_BUSY)), " ", error_string(OK), " ", type_string(untyped(TYPE_AABB)))


func rids() -> void:
	var a := rid_allocate_id()
	var b = rid_allocate_id()
	print(typeof(a) == TYPE_INT, " ", b > a, " ", rid_from_int64(untyped(12)).get_id(), " ", rid_from_int64(a) == rid_from_int64(a), " ", rid_from_int64(a).is_valid())
