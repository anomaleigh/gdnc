# `x in [...]` with a list of constants, which compiled code makes once: every
# kind of value on both sides, compared as Array.find() does (an int is no
# float, a String is the StringName of its text, NAN is NAN), lists that are
# not all constants, one list read by many values, and a value of the wrong
# kind. The list is remade in the interpreter, so nothing may change it.
enum Mode { IDLE, RUN = 4 }
const LIMIT := 3


func typed(text: String, name_: StringName, number: int, real: float, flag: bool) -> void:
	print([text in ["a", "b"], text in [&"a", "c"], text in [1, "b", 2.0], text not in ["a", "b"], text in [""]])
	print([name_ in ["a", "b"], name_ in [&"a", &"c"], name_ not in [&"b"]])
	print([number in [1, 2, LIMIT], number in [Mode.IDLE, Mode.RUN], number in [1.0, 3.0], number in [-1, 9223372036854775807], number in [true, false]])
	print([real in [1.0, 0.5], real in [1, 3], real in [NAN], real in [INF, -INF], real in [0.0], real in [-0.0]])
	print([flag in [true], flag in [1, 0], flag in ["true"]])


func untyped(value) -> bool:
	return value in ["a", 1, 2.5, true, &"n"]


func with_variables(value: int, other: int) -> void:
	print([value in [other, 2], value in [other + 1], value in [[1], 2], value in [null], value in []])


func several(text: String) -> int:
	var found := 0
	for i in 3:
		if text in ["x", "y"] or text in ["y", "z"]:
			found += 1
		elif text in ["x", "y", "a"] and i in [0, 2]:
			found += 10
		while found in [1, 2]:
			found += 1
	return found


func effects(log_: Array) -> bool:
	return next(log_) in [1, 2] and next(log_) in [2, 3]


func next(log_: Array) -> int:
	log_.append(log_.size() + 1)
	return log_.size()


func wrong_kind(value) -> void:
	print(value in ["a"])


func test():
	typed("a", &"a", 1, 1.0, true)
	typed("b", &"b", 4, 0.5, false)
	typed("", &"", 3, NAN, true)
	typed("c", &"c", 9223372036854775807, -0.0, false)
	typed("z", &"z", 0, INF, false)
	for value in ["a", &"a", "n", 1, 1.0, 2.5, 2, true, false, null, [1], {}, Vector2(1, 1), self]:
		print(untyped(value))
	with_variables(2, 1)
	with_variables(1, 1)
	print([several("x"), several("z"), several("a"), several("q")])
	var log_ := []
	print(effects(log_), " ", log_)
	var gone := Node.new()
	gone.free()
	wrong_kind(gone)
	wrong_kind("a")
	print("done")
