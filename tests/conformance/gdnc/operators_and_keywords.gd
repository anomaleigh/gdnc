# Operators and keywords no other test uses (tools/feature_map.py), typed
# (native code) and untyped (Variant operations).


func test():
	var a := 0b1100
	var b := 0b1010
	print(a ^ b, " ", a >> 2, " ", a << 1, " ", +a, " ", 2 ** 10, " ", 2.0 ** 0.5)
	var u: Variant = 12
	var w: Variant = 3
	print(u ^ w, " ", u >> w, " ", +u, " ", u ** w, " ", 1.5 ** w)
	print(a > b && b > 0, " ", a < b || b < 0, " ", u > w && true, " ", false || u < w)

	var c := 3
	c **= 3
	print(c)
	c <<= 2
	print(c)
	c >>= 1
	print(c)
	c |= 1
	print(c)
	c ^= 0xff
	print(c)
	var v: Variant = 2
	v **= 5
	v <<= 1
	v >>= 2
	v |= 1
	v ^= 6
	print(v)

	for i in 6:
		if i % 2 == 0:
			continue
		print("odd ", i)

	assert(c > 0, "c is positive")
	# Without a debugger attached, a breakpoint does nothing.
	breakpoint
	print(TAU, " ", PI, " ", TAU / 2 == PI)

	match [1, 2, 3]:
		[1, ..]:
			print("starts with 1")
	match {"k": 1, "rest": 2}:
		{"k": 1, ..}:
			print("has k")
