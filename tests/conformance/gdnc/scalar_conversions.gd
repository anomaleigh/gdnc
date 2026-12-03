# int(), float() and bool() of typed int, float and bool values, compiled
# as C++ conversions: they must match the engine's constructors, including
# truncation toward zero, negative zero and NaN.
func test() -> void:
	var floats: Array[float] = [3.7, -3.7, 0.0, -0.0, 1e18, -1e-9, NAN]
	for f: float in floats:
		var as_int := int(f) if not is_nan(f) else 0
		print(as_int, " ", bool(f), " ", float(f))
	var ints: Array[int] = [0, 1, -1, 9007199254740993, -9223372036854775807]
	for i: int in ints:
		print(float(i), " ", bool(i), " ", int(i))
	var t := true
	var f := false
	print(int(t), " ", int(f), " ", float(t), " ", bool(t), " ", bool(f))
	var untyped: Variant = int(2.9)
	print(untyped, " ", typeof(untyped))
	var total := 0.0
	for i in 1000:
		total += float(i % 13) + int(total) % 3 + int(i % 5 > 2)
	print(total)
