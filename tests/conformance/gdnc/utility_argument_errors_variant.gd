# As utility_argument_errors.gd, for a function taking a Variant parameter
# whose own check fails without a message of its own: max() of a String.
func test():
	var text = "abc"
	print(max(1, text))
	print("unreachable")
