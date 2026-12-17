# Constants Godot folds through a step whose result depends on the CPU or
# the math library, outside the operators and calls folded_math_constants.gd
# covers: a float constant converted to an int out of range where it is
# assigned, returned, passed, cast or put in a typed array (x86 gives the
# lowest int, ARM the nearest); Color's OKHSL components (powf, cbrtf,
# atan2f) and 8-bit components out of range; a shift by 64 or more; a
# vector type's INF, which is not the global INF, as an integer vector. Run on
# another CPU than the build machine's (--target linux-x86_64 from an ARM
# Mac) to see a difference.
const BIG: int = 1e19
const NOT_A_NUMBER: int = NAN
const INFINITE: int = -INF
const HUE = Color(0.8, 0.3, 0.2).ok_hsl_h
const RED_BYTE = Color(1e10, 0, 0).r8
const SHIFTED = 1 << 64
const FLOAT_BIG = 1e19
const FROM_NAME: int = FLOAT_BIG
const CELL: Vector3i = Vector3.INF
# A float folded out of a recipe that holds an object, read as a float.
const WEAPONS = [[preload("res://gdnc/folded_math_helper.notest.gd"), sin(0.5)]]

var start_cell := Vector2i.ZERO


func returns_big() -> int:
	return 1e19


func scaled(x: float) -> float:
	return x * WEAPONS[0][1]


func takes(n: int) -> int:
	return n


func test():
	print(BIG, " ", NOT_A_NUMBER, " ", INFINITE, " ", FROM_NAME)
	var n: int = -1e19
	print(n)
	print(returns_big(), " ", takes(1e19), " ", 1e19 as int)
	var typed: Array[int] = [1e19]
	print(typed)
	print(var_to_bytes(HUE).hex_encode())
	print(RED_BYTE, " ", SHIFTED, " ", Color(NAN, 0, 0).r8)
	print(var_to_bytes(scaled(3.0)).hex_encode())
	# Plain constants Godot keeps in one slot (0.0 and -0.0 compare equal):
	# no recipe, so nothing to refuse.
	var keyed := {}
	keyed[0.0] = -0.0
	print(keyed)
	start_cell = Vector2.INF
	print(start_cell, " ", CELL, " ", Vector4.INF as Vector4i)
