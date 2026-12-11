# Typed integer vector / and % (gdnc::vector_div(), vector_mod()), by the
# same vector type and by an int: truncation toward zero, negative
# operands, the -1 divisor of the smallest int32 (wraps, as
# Math::division_no_overflow()), an int divisor truncated to 32 bits, and a
# zero divisor or component: a debug build's runtime error, a release
# build's validated evaluator's result. Untyped operands too
# (gdnc::evaluate_vector()), / by a float included.
func test():
	var a2 := Vector2i(7, -7)
	var a3 := Vector3i(9, -9, 10)
	var a4 := Vector4i(17, -17, 5, -2147483648)
	var b2 := Vector2i(2, -3)
	var b3 := Vector3i(4, 4, -3)
	var b4 := Vector4i(5, 3, -1, -1)
	var n := -4
	var wide := 4294967298 # 2 as an int32.
	print(a2 / b2, a2 % b2, a2 / n, a2 % n, a2 / wide)
	print(a3 / b3, a3 % b3, a3 / n, a3 % n, a3 % wide)
	print(a4 / b4, a4 % b4, a4 / n, a4 % n)
	var r: Vector4i = a4 / -1
	var any = a3 % b3
	print(r, " ", any, " ", typeof(any))
	# Twice: each place records its types on its first run.
	untyped_cases(a2, b2, a3, n, a4, b4, 2.5, wide)
	untyped_cases(-a2, b2 * 2, -a3, 3, a4 / 2, -b4, -0.5, -wide)
	print(untyped_divide(a2, b2), untyped_divide(a2, Vector2i(3, 0)))
	print(untyped_modulo(a4, 4), untyped_modulo(a4, 0))
	print(modulo_by_zero_component(a3, Vector3i(1, 0, 2)))
	print(divide_by_zero(a2, 0))


func untyped_cases(a2, b2, a3, n, a4, b4, f, wide):
	print(a2 / b2, a2 % b2, a3 / n, a3 % n)
	print(a4 / b4, a4 % b4, a4 / wide, a4 % wide)
	print(a3 / f, a2 / f, a4 / f)


func untyped_divide(a, b):
	return a / b # Runtime error for a zero divisor.


func untyped_modulo(a, b):
	return a % b # Runtime error for a zero divisor.


func modulo_by_zero_component(a: Vector3i, b: Vector3i) -> Vector3i:
	return a % b # Runtime error.


func divide_by_zero(a: Vector2i, b: int) -> Vector2i:
	return a / b # Runtime error.
