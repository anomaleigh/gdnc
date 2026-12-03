# -0.0 written as a literal, alone and inside array literals. The bytecode
# generator merges constants that compare equal, so in pick() the -0.0 reads
# as the 0.0 before it, interpreted; compiled code must read the same
# (gdnc_recorder.cpp, add_or_get_constant()).
func pick(index: int) -> float:
	var values: Array[float] = [0.0, -0.0, 1.0]
	return values[index]


func local_constant() -> float:
	var zero := 0.0
	const NEGATIVE_ZERO := -0.0
	print(zero)
	return NEGATIVE_ZERO


func test() -> void:
	var alone := -0.0
	var items: Array[float] = [0.0, -0.0]
	var untyped := [-0.0]
	var one := 1.0
	var mixed: Array[float] = [0.0, -0.0, one]
	var big := 1e308
	var inf := big * 10.0
	# NAN, not inf - inf: see inline_math.gd.
	var specials: Array[float] = [0.0, -0.0, inf, -inf, NAN, 1e-40]
	print(var_to_bytes(alone).hex_encode())
	print(var_to_bytes(items[1]).hex_encode())
	print(var_to_bytes(untyped[0]).hex_encode())
	print(var_to_bytes(mixed[1]).hex_encode())
	for value in specials:
		print(var_to_bytes(value).hex_encode())
	var index := 1
	print(var_to_bytes(pick(index)).hex_encode())
	print(var_to_bytes(Vector2(1.0, pick(index))).hex_encode())
	print(var_to_bytes(local_constant()).hex_encode())
