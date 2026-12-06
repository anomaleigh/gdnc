# The utility functions whose parameters are all Variants (max, min, clamp,
# abs, sign, wrap, snapped, hash, is_same, weakref, print...), and those
# with Variant and float parameters (lerp), are called
# through their pointer with the arguments as they are, the result written
# into a local (gdnc::call_utility()), with every kind of argument: typed
# ints, floats and vectors, untyped values, constants, mixed ints and
# floats, more arguments than two, an int for a float parameter, and
# print() itself.
# max(), min(), clamp(), abs() and sign() of ints and floats are computed
# inline as the engine computes them (gdnc::utility::max_numbers() and the
# others): mixed ints and floats compared as doubles, the winning argument's
# own type kept, NaN, negative zero, the most negative int, and clamp()
# with its bounds the wrong way round.
func test() -> void:
	var f := 2.5
	var i := -7
	var v := Vector2(-1.5, 2.0)
	var untyped = 4
	print(max(f, 3.0), " ", min(f, 1.0), " ", max(i, 3, 9, -2), " ", min(i, f), " ", max(untyped, 1.5))
	print(clamp(f, 0.0, 1.0), " ", clamp(i, -3, 3), " ", clamp(untyped, 10, 5), " ", clamp(v, Vector2.ZERO, Vector2.ONE))
	print(abs(i), " ", abs(f - 9.0), " ", abs(v), " ", sign(i), " ", sign(-0.0), " ", sign(v), " ", sign(untyped))
	print(wrap(i, 0, 5), " ", wrap(f, 0.0, 2.0), " ", snapped(f, 0.4), " ", snapped(v, Vector2(0.5, 0.5)))
	print(hash(untyped) == hash(4), " ", is_same(untyped, 4), " ", is_same(v, Vector2(-1.5, 2.0)), " ", weakref(null))
	print(lerp(0.0, f, 0.25), " ", lerp(v, Vector2.ONE, i), " ", lerp(untyped, 10, 0.5), " ", lerp(i, 3, f))
	print("printed")
	print(typeof(max(1, 2)), " ", typeof(max(1, 2.0)), " ", typeof(max(1.0, 2)))
	var total := 0.0
	for n in 5:
		total += max(n, 2.5) + clamp(n * 1.5, 1.0, 4.0)
	print(total)
	var lowest := -9223372036854775807 - 1
	var big := 9007199254740993
	var specials: Array = [0, -0.0, 0.0, NAN, INF, -INF, lowest, big, 9007199254740992.0, 2, 2.0, -3, -3.5]
	for a in specials:
		for b in specials:
			print(a, " ", b, ": ", max(a, b), " ", typeof(max(a, b)), " ", min(a, b), " ", typeof(min(a, b)), " ", clamp(a, b, 1), " ", clamp(a, 1, b), " ", max(a, b, -1), " ", min(1.5, a, b))
		print(a, ": ", abs(a), " ", typeof(abs(a)), " ", sign(a), " ", typeof(sign(a)))
	var not_number = true
	print(max(not_number, 1))
