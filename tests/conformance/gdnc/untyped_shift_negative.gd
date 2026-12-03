# Untyped shifts with a negative operand. The interpreter evaluates untyped
# operators with the validated evaluator it caches on the first run
# (OPCODE_OPERATOR), which has no negative check: no error, unlike
# Variant::evaluate() in a debug build. Counts outside 0-63 give the
# engine's own result. Found by tools/fuzz.py.
func test():
	var a = -2147483648
	var b = 3
	print(a >> b)
	print(a << b)
	print(-8 >> b)
	var c = 5
	var d = -1
	print(c << d)
	print(c >> d)
	var big = 70
	print(c << big)
	print(a >> big)
	for i in 3:
		var x = i - 1
		print(x << 2, " ", x >> 1)
	print("done")
