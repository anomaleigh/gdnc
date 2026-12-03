# Engine utility functions called with arguments whose types are not known
# when compiling, which the interpreter checks in debug builds: a valid
# call of each checked kind, then a typed parameter given a value it cannot
# take strictly, which is a runtime error.
func test():
	var number = 2.5
	var text = "abc"
	print(floor(number), " ", snapped(number, 1), " ", lerp(number, 4.5, 0.5), " ", wrap(number, 0, 2), " ", max(number, 1, 3), " ", clamp(number, 0, 1))
	print(sin(number) > 0, " ", is_equal_approx(number, 2.5), " ", weakref(null) != null)
	print(sin(text))
	print("unreachable")
