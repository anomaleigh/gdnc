# range() whose span or step count overflows int: the engine computes them
# with wrapping int arithmetic (gdscript_utility_functions.cpp, with
# Math::division_round_up()), so a span that wraps negative reaches
# Array::resize() and fails ("Cannot resize array."); only range(n) returns
# [] for a count of zero or less. Cases whose wrapped count would leave the
# loop writing past the array (a crash in the engine) are left out.
const LOW = -9223372036854775807 - 1
const HIGH = 9223372036854775807


func make(a: int, b: int, c := 0):
	return range(a, b) if c == 0 else range(a, b, c)


func test():
	print(make(-3, 4), " ", make(4, -3, -3), " ", make(HIGH - 2, HIGH, 1), " ", make(LOW, LOW + 3, 2))
	print(make(LOW, HIGH))
	print("after two-argument span")
	print(make(0, HIGH, 4611686018427387904))
	print("after step count")
	print(make(HIGH, LOW, -1))
	print("after negative step")
	print(range(0), range(-5))
