# Engine utility functions taking Variants, given typed ints and floats:
# compiled code skips the debug checks such values always pass
# (numbers_pass_check() in the emitter) but keeps lerp()'s, which wants its
# first two of one type: a float and an int fail it, a runtime error.
func test():
	var f: float = 2.5
	var i: int = 3
	print(floor(f), " ", snapped(f, i), " ", wrap(i, 0, 2), " ", max(f, i, 1), " ", clamp(i, 0.5, f), " ", lerp(f, 4.5, 0.5), " ", abs(i), " ", sign(f))
	print(lerp(f, i, 0.5))
	print("unreachable")
