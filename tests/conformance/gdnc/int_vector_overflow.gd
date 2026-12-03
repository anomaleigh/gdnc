# Vector2i, Vector3i and Vector4i components are 32-bit: +, -, * and
# negation wrap on overflow, as do abs() of Vector2i and Vector3i, as the
# engine's operators and methods give them. Inlined as plain C++ on int32_t,
# the overflow was undefined behaviour and the C++ compiler folded
# `(a - b).sign()` into a comparison of a and b. Found by tools/fuzz.py.
var low := -2147483648
var high := 2147483647


func test():
	var a := Vector2i(low, high)
	var one := Vector2i(1, 1)
	print((a - one).sign(), " ", a - one)
	print((a + one).sign(), " ", a + one)
	print((a * Vector2i(2, 2)).sign(), " ", a * Vector2i(2, 2))
	print((-a).sign(), " ", -a)
	print(a.abs().sign(), " ", a.abs())
	print((a - one).x > a.x, " ", (a + one).y < a.y)

	var b := Vector3i(low, high, low)
	var one3 := Vector3i(1, 1, 1)
	print((b - one3).sign(), " ", b - one3)
	print((b + one3).sign(), " ", b + one3)
	print((b * Vector3i(3, 3, 3)).sign(), " ", b * Vector3i(3, 3, 3))
	print((-b).sign(), " ", -b)
	print(b.abs().sign(), " ", b.abs())

	var c := Vector4i(low, high, low, high)
	var one4 := Vector4i(1, 1, 1, 1)
	print((c - one4).sign(), " ", c - one4)
	print((c + one4).sign(), " ", c + one4)
	print((c * Vector4i(2, 2, 2, 2)).sign(), " ", c * Vector4i(2, 2, 2, 2))
	print((-c).sign(), " ", -c)
