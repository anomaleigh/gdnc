# Floats converted to int (int(), floori(), ceili(), roundi(), a float
# stored in or returned as an int) give the engine's result also outside
# int's range (NaN, infinities, |x| >= 2^63), where the C++ conversion is
# undefined: whether the value is only known at run time or C++ can see it
# (`var x := INF`), and from an untyped value.


func test() -> void:
	var x := INF
	var y := NAN
	var z := -1e30
	print(int(x), " ", int(y), " ", int(z), " ", floori(x), " ", ceili(y), " ", roundi(z))
	var values: Array[float] = [INF, -INF, NAN, 1e30, -1e30, 9.3e18, -9.223372036854775808e18, 9.2233720368547748e18, 2.5, -2.5, 0.0]
	for value in values:
		var stored: int = value
		print(value, ": ", int(value), " ", floori(value), " ", ceili(value), " ", roundi(value), " ", stored, " ", as_int(value), " ", twice(value))
		var any = value
		var from_any: int = any
		print("  untyped: ", int(any), " ", from_any)


func as_int(value: float) -> int:
	return value


func twice(value: int) -> int:
	return value * 2
