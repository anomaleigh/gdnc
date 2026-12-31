# Unary -, + and ~ on untyped numbers are computed in place (evaluate_at() in
# bridge/src/gdnc_runtime_operators.h), as the engine's evaluators compute
# them: ints wrap, -0.0 keeps its sign, and a place whose first run had
# another type, or none that is valid, goes on as the interpreter's does.
var bound = 2.5


func negated(value):
	return -value


func positive(value):
	return +value


func inverted(value):
	return ~value


func negated_first_text(value):
	return -value


func inverted_first_float(value):
	return ~value


func show(value) -> void:
	print(value, " ", type_string(typeof(value)))


func negated_in_place(value):
	for i in 3:
		value = -value
	return value


func negated_over_text(value):
	var held = "text"
	held = -value
	return held


func outside(place) -> int:
	var hits = 0
	for i in 4:
		if place < -self.bound:
			hits += 1
		elif place > self.bound:
			hits -= 1
		place += 1.5
	return hits


func test():
	for value in [5, -5, 0, 9223372036854775807, -9223372036854775807 - 1, 1.5, -0.0, 0.0, INF, NAN, Vector2(1, -2), Vector3i(1, 2, -3), 7]:
		show(negated(value))
		show(positive(value))
	print(1.0 / negated(0.0), " ", 1.0 / positive(-0.0))
	for value in [0, 5, -1, 9223372036854775807]:
		show(inverted(value))
	show(negated_in_place(4))
	show(negated_in_place(0.25))
	show(negated_over_text(3))
	print(outside(-5.0), " ", outside(2))
	bound = 1
	print(outside(-5), " ", outside(2.5))
	print(negated_first_text("a"))
	show(negated_first_text(3))
	print(inverted_first_float(1.5))
	show(inverted_first_float(6))
	print(negated(null))
	print(negated(true))
	print("end")
