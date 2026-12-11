# Untyped locals whose every value is an int, a float or a bool, which
# compiled code types (and the temporaries computed from them): loops,
# compound assignments, comparisons, unary operators, mixed int and float
# operands, conditions, ternaries, and/or, calls taking them (a float
# parameter given an int), returns, overflow, a negative shift, a loop's
# locals (cleared each pass); then the cases that stay Variants: a second
# type, a value set only on one branch or pass, one read before its write,
# a String, a capture, an invalid operator; and their runtime errors, an
# inferred index's as GDScript gives an untyped one's. (A failed read into
# a typed temporary leaves nil there in a release interpreter, which a
# compiled int cannot hold: not printed here.)


func test():
	print(counts(10))
	print(reals(4))
	print(flags(6))
	print(mixed(3))
	print(calls(2))
	print(returned(5), " ", typeof(returned(5)))
	print(overflow())
	print(kept(3))
	print(not_set(false), " ", not_set(true))
	print(in_loop(3))
	print(loop_locals(4))
	print(loop_local_unset(4))
	divide_by_zero(0)
	index_out_of_bounds([1, 2])
	print(indexes(PackedInt32Array([4, 5, 6])))
	packed_read_out_of_bounds(PackedInt32Array([1, 2]))
	packed_write_out_of_bounds(PackedInt32Array([1, 2]))
	array_write_out_of_bounds([1, 2])
	vector_read_out_of_bounds(Vector2(1, 2))
	native_read_out_of_bounds()
	shift_negative(-1)
	invalid_operator(2)
	print("done")


func counts(n: int) -> Array:
	var total = 0
	var i = 0
	while i < n:
		total += i * 2
		i += 1
	var step = 3
	step -= 1
	step *= 4
	var quotient = total / step
	var remainder = total % step
	var negated = -total
	var inverted = ~step
	var power = step ** 2
	return [total, i, step, quotient, remainder, negated, inverted, power, typeof(total), typeof(quotient)]


func reals(n: int) -> Array:
	var x = 1.5
	var sum = 0.0
	for k in n:
		sum += x * k
		x /= 2
	var compared = sum > 1.0
	var close = is_equal_approx(sum, 2.0625)
	return [x, sum, compared, close, typeof(x), str(sum), -x]


func flags(n: int) -> Array:
	var done = false
	var steps = 0
	while not done:
		steps += 1
		done = steps >= n
	var both = done and steps > 2
	var either = not done or steps == 0
	var picked = steps if done else -1
	var truth = 1 if both else 0
	return [done, steps, both, either, picked, truth, typeof(done)]


func mixed(n: int) -> Array:
	var whole = n
	var half = whole / 2.0
	var scaled = whole * 1.5
	var equal = whole == 3.0
	var less = half < whole
	var null_test = whole == null
	var vector = whole * Vector2(1, 2)
	return [half, scaled, equal, less, null_test, vector, typeof(half)]


func takes_float(value: float) -> float:
	return value / 4


func calls(n: int) -> Array:
	var count = n + 1
	var ratio = 0.5
	var as_float = takes_float(count)
	var as_string = str(count) + "/" + str(ratio)
	var maximum = maxi(count, 7)
	var vector = Vector2(count, ratio)
	var listed = [count, ratio]
	var keyed = {count: ratio}
	return [as_float, as_string, maximum, vector, listed, keyed, abs(-count)]


func returned(n: int) -> int:
	var result = n * n
	return result


func overflow() -> Array:
	var big = 9223372036854775807
	big += 1
	var small = -9223372036854775807 - 1
	small -= 1
	return [big, small]


func kept(n: int) -> Array:
	var changes = 0
	changes += n
	changes = "now a String"
	var grows = 1
	grows += 0.5
	var text = "a"
	text += "b"
	var later = 2
	var captured = func(): return later + 1
	var looped = 3
	var seen := []
	for k in looped:
		seen.append(k)
	var shifted = 1
	shifted = shifted << 2
	return [changes, grows, text, captured.call(), seen, shifted]


func not_set(branch: bool):
	var value
	if branch:
		value = 3
	return value


func in_loop(n: int) -> Array:
	var seen := []
	for k in n:
		var squared = k * k
		var twice = squared * 2
		seen.append(twice)
	for k in n:
		var flag = k > 0
		seen.append(flag)
	return seen


# Locals of a loop's body, which GDScript clears at the end of each pass;
# one declared with no value is cleared at its declaration.
func loop_locals(n: int) -> Array:
	var out := []
	for k in n:
		var t
		t = k * 3
		var u = t + 1
		out.append(u)
	return out


# Set on some passes only: null on the others.
func loop_local_unset(n: int) -> Array:
	var out := []
	for k in n:
		var t
		if k % 2 == 0:
			t = k
		out.append(t)
	return out


func divide_by_zero(zero: int) -> void:
	var numerator = 10
	var divisor = zero
	print(numerator / divisor)


func index_out_of_bounds(values: Array) -> void:
	var index = 5
	print(values[index])


# Indexes into typed values, negative ones too, and a loop over a count.
func indexes(cells: PackedInt32Array) -> Array:
	var count = cells.size()
	var total = 0
	for i in count:
		total += cells[i]
		cells[i] = total
	var last = -1
	var vector = Vector2(3, 4)
	var axis = 1
	var flags: Array[bool] = [true, false]
	var at = 0
	return [total, cells, cells[last], vector[axis], flags[at], flags[last]]


func packed_read_out_of_bounds(cells: PackedInt32Array) -> void:
	var index = 7
	var _got = cells[index]


func packed_write_out_of_bounds(cells: PackedInt32Array) -> void:
	var index = -9
	cells[index] = 1
	print("after: ", cells)


func array_write_out_of_bounds(values: Array) -> void:
	var index = 4
	values[index] = 1
	print("after: ", values)


func vector_read_out_of_bounds(vector: Vector2) -> void:
	var axis = 2
	var _got = vector[axis]


func native_read_out_of_bounds() -> void:
	var flags: Array[bool] = [true]
	var index = 3
	var _got = flags[index]


func shift_negative(amount: int) -> void:
	var by = amount
	var base = 1
	print(base << by)


func invalid_operator(n: int) -> void:
	var number = n
	var flag = true
	print(number + flag)
