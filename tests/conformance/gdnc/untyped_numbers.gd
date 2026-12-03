# Untyped arithmetic and comparisons on ints and floats are computed in
# place (evaluate_numbers() in bridge/src/gdnc_runtime.h), as the engine's
# evaluators compute them: int results wrap, mixed operands are floats, and
# int division and modulo by zero are the engine's runtime error.
func show(a, b) -> void:
	print(a + b, " ", a - b, " ", a * b, " ", a / b)
	print(a == b, " ", a != b, " ", a < b, " ", a <= b, " ", a > b, " ", a >= b)


func test() -> void:
	show(7, 2)
	show(-7, 2)
	show(7, 2.0)
	show(7.5, 2)
	show(7.5, 2.5)
	show(2, 2.0)
	show(9223372036854775807, 1)
	show(-9223372036854775808, -1)
	show(1.0, 0.0)
	show(NAN, 1)
	var a = 7
	var b = -3
	print(a % b, " ", -a % 3, " ", -9223372036854775808 % b)
	var total = 0
	for i in 10:
		total = total + i * 2
		total = total - 1
	print("total ", total, " ", typeof(total) == TYPE_INT)
	var mixed = 1
	mixed = mixed + 0.5
	print("mixed ", mixed, " ", typeof(mixed) == TYPE_FLOAT)
	mixed = mixed < 2
	print("compared ", mixed, " ", typeof(mixed) == TYPE_BOOL)
	var held = "text"
	held = a + b
	print("held ", held)
	var zero = 0
	print(a / zero)
	print("not reached")
