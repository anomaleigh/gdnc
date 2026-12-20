# Untyped locals the compiler types as format arguments (`%`, whose
# errors stop the function as OPCODE_OPERATOR's do, not the validated
# evaluator's engine errors), in match, loops with break and continue,
# comparisons across types.


func test():
	agreed(true, 9223372036854775807)
	agreed(false, 5)
	agreed(false, -5)
	disputed(false)
	disputed(true)
	print(format_fine())
	format_too_few_int()
	format_too_few_float()
	format_wrong_type_vector()
	format_name_too_few()
	print(matched(2), matched(5), matched(9))
	print(loops(6))
	print(comparisons())
	print(slot_reuse(true), slot_reuse(false))
	print(self_assign())
	print("done")


func format_fine() -> String:
	var n = 3
	var f = 1.5
	var b = true
	var v = Vector2(1, 2)
	return "%d %.2f %s %s" % [n, f, b, v] + " " + ("%d" % n) + ("%s" % v)


func format_too_few_int() -> void:
	var n = 3
	var text = "%d %d" % n
	print("after: ", text)


func format_too_few_float() -> void:
	var f = 2.5
	print("%f and %f" % f)
	print("after")


func format_wrong_type_vector() -> void:
	var v = Vector2(1, 2)
	print("%d" % v)
	print("after")


func format_name_too_few() -> void:
	var n = 4
	var name: StringName = &"%d %d"
	print(name % n)
	print("after")


func matched(n: int) -> String:
	var x = n * 2
	match x:
		4:
			return "four"
		10, 12:
			return "ten or twelve"
		var other:
			var half = other / 2
			return "other %d" % half


func loops(n: int) -> Array:
	var out := []
	var total = 0
	for i in n:
		if i == 1:
			continue
		var sq = i * i
		if sq > 16:
			break
		total += sq
		var j = 0
		while true:
			j += 1
			if j >= i:
				break
		out.append(j)
	out.append(total)
	return out


func comparisons() -> Array:
	var i = 1
	var f = 1.0
	var b = true
	var v = Vector2(1, 1)
	var w = Vector2i(1, 1)
	return [i == f, i < f, b == b, b != false, v == Vector2(w), i == 1.0, f >= i, v != v, w < Vector2i(2, 0), -f < f]


func slot_reuse(c: bool) -> Array:
	var out := []
	if c:
		var a = 1
		a += 2
		out.append(a)
	else:
		var b = Vector2(1, 2)
		b *= 2
		out.append(b)
	for k in 2:
		var t = 0.5
		t += k
		out.append(t)
	for k in 2:
		var u
		if k == 1:
			u = 3
		out.append(u)
	return out


func self_assign() -> Array:
	var x = 5
	x = x
	x = -x
	var y = x
	y = y * y
	var z = 2 ** 62
	z = z * 4
	var p = 3 ** -1
	return [x, y, z, p]


# The same local holds a large int and then a float on either path.
# A copy keeps the type proven at the join, even after the source changes.
func agreed(flag, seed: int):
	var value = seed
	var large = value + 1
	if flag:
		value = 1.25
	else:
		if seed > 0:
			value = 2.5
		else:
			value = -3.5
	var copy = value
	value = "done"
	print(large, " ", copy * 2.0 + 0.5, " ", value)


# A skipped assignment, different branch types or a loop back edge can
# leave a String here. Addition must still concatenate in that case.
func disputed(flag):
	var value = 3
	if flag:
		value = "x"
	print(value + value)
	if flag:
		value = 2.5
	else:
		value = "y"
	print(value + value)
	value = 4
	for i in 2:
		print(value + value)
		value = "z"
	print(value + value)
