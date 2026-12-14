# Machine-dependent constants (a math-library call inside) passed to
# utility functions that take ints: each argument is converted as the
# utility's pointer call converts it (gdnc::fold_int()), floats truncated.
const SNAPPED = snappedi(sin(1.0) * 100.0, 3)
const WRAPPED = wrapi(int(cos(0.5) * 10.0), 0, 5)
const WRAPPED_FLOAT = wrapi(cos(0.5) * 10.0, -2, 5)
const MODULO = posmod(int(tan(1.0) * -10.0), 3)
const POWER = nearest_po2(int(exp(2.5)))
const LIMITED = clampi(int(sqrt(50.0) * 3.0), -4, 9)
const NESTED: Array = [snappedi(atan(2.0) * 1000.0, 7), wrapi(log(90.0), 1, 3)]


func test() -> void:
	print(SNAPPED, " ", WRAPPED, " ", WRAPPED_FLOAT, " ", MODULO, " ", POWER, " ", LIMITED)
	print(var_to_bytes(NESTED).hex_encode(), " ", NESTED.is_read_only())
	print(typeof(SNAPPED), " ", typeof(WRAPPED_FLOAT))
