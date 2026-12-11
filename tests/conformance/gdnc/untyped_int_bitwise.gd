# Untyped int `&`, `|` and `^` computed inline (gdnc::evaluate_numbers()):
# negatives and the extremes of int, into a target that held a String, a
# target that is also an operand, compound assignment.
func combine(a, b):
	return [a & b, a | b, a ^ b]


func test():
	var values = [0, 1, -1, 0xFFFF, 0x7FFFFFFFFFFFFFFF, -0x7FFFFFFFFFFFFFFF - 1, 0x5555AAAA, -12345]
	for a in values:
		for b in values:
			print(a, " ", b, " ", combine(a, b))
	var total = "text"
	total = values[3] & values[4]
	print(total, " ", typeof(total))
	var x = 0x0F0F
	x = x & 0x00FF
	print(x)
	x |= 0xF000
	print(x)
	x ^= 0xFFFF
	print(x)
	var flags = 0
	for i in 8:
		flags = (flags << 1) ^ (i & 3) | (flags & 0x80)
	print(flags)
