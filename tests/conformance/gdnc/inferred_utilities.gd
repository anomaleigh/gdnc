# max(), min() and clamp() of ints only or floats only, and lerp() of two
# ints or two floats, whose results type an untyped local (an int, or a
# float) and are computed natively: equal values, signed zeros and NaN in
# each position (the engine keeps the first of equal values and a NaN met
# first), clamp's bounds crossed, lerp() of ints giving a float; typed
# arguments into an untyped temporary; then the cases that stay Variants:
# an int beside a float, a value of a second type.


func test():
	print(counts(5))
	print(reals())
	print(zeros())
	print(nans())
	print(clamps())
	print(lerps(4))
	print(typed_arguments(3, 7, 2.5, -1.5))
	print(kept(2))
	print("done")


func counts(n: int) -> Array:
	var out := []
	for i in n:
		var high = max(i, 2)
		var low = min(i, 2, 3)
		var bounded = clamp(i * 3, 2, 9)
		out.append([high, low, bounded, high + low * bounded, typeof(high), typeof(bounded)])
	return out


func reals() -> Array:
	var a = 1.5
	var b = -2.25
	var high = max(a, b, 0.5)
	var low = min(a, b, 0.5)
	var bounded = clamp(a * 4.0, b, 3.0)
	return [high, low, bounded, high * low, typeof(high), typeof(bounded)]


func zeros() -> Array:
	var zero = 0.0
	var negative = -zero # A literal -0.0 is the constant 0.0 (folded with it).
	var first = max(zero, negative)
	var second = max(negative, zero)
	var third = min(zero, negative)
	var fourth = min(negative, zero)
	var fifth = clamp(negative, zero, 1.0)
	return [str(first), str(second), str(third), str(fourth), str(fifth), str(1.0 / second), str(1.0 / fifth)]


func nans() -> Array:
	var nan = NAN
	var one = 1.0
	var a = max(nan, one)
	var b = max(one, nan)
	var c = min(nan, one)
	var d = min(one, nan)
	var e = clamp(nan, 0.0, one)
	var f = clamp(one, nan, 2.0)
	var g = clamp(0.5, 0.0, nan)
	return [a, b, c, d, e, f, g]


func clamps() -> Array:
	# A low bound above the high one: the high one wins, as it is tested last.
	var i = 5
	var a = clamp(i, 8, 3)
	var x = 0.25
	var b = clamp(x, 0.75, 0.5)
	var c = clamp(-10, -3, 3)
	return [a, b, c, typeof(a), typeof(b)]


func lerps(n: int) -> Array:
	var out := []
	for i in n:
		var a = lerp(0, 10, i / 4.0)
		var b = lerp(2.0, -2.0, i)
		var c = lerp(i, i * 2, 0.5)
		out.append([a, b, c, a + b, typeof(a), typeof(c)])
	return out


func typed_arguments(p: int, q: int, x: float, y: float) -> Array:
	var values := [max(p, q), min(p, q), clamp(p, q, 10), max(x, y), lerp(x, y, 0.5), lerp(p, q, 0.25)]
	var types := []
	for value in values:
		types.append(typeof(value))
	return [values, types]


func kept(n: int) -> Array:
	var out := []
	var mixed = max(n, 1.5)
	var other = max(1.5, n)
	var text = "skipped" if n > 5 else 3
	var changing = 0
	for i in n:
		changing = max(changing, i) if i == 0 else max(0.5, 0.25)
	out.append([mixed, other, typeof(mixed), typeof(other), text, changing, typeof(changing)])
	return out
