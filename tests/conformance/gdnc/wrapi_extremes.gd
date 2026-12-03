# wrapi() with bounds far enough apart that the engine's arithmetic
# overflows: it wraps at run time, and compiled code (which computes
# wrapi() inline for int arguments) must give the same, whether the
# arguments are variables or constants the C++ compiler can see.
func test():
	var big := 9223372036854775807
	var low := -1
	var high := 1
	print(wrapi(big, low, high))
	print(wrapi(big, -big, big))
	print(wrapi(-big - 1, 0, big))
	print(wrapi(5, big, -big))
	print(wrapi(-7, -big, big))
	print(wrapi(9223372036854775807, -1, 1))
	print(wrapi(-9223372036854775807, 9223372036854775807, -9223372036854775807))
