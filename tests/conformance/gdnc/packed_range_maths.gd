# Maths functions, negation and float division in loops over packed arrays,
# which release builds may compute several elements at a time: the same bits
# for NaN, infinities, signed zeros, the smallest int and rounded floats, at
# sizes with and without a remainder; and calls that keep the checked loop.
func floats(size: int) -> PackedFloat64Array:
	var special := [0.0, -0.0, NAN, INF, -INF, 1.5, -2.25, 1e300, -1e-310, 4.0, 0.1]
	var out := PackedFloat64Array()
	for i in size:
		out.append(special[i % special.size()] if i % 3 else i * 0.7 - 5.0)
	return out


func float_maths(size: int, low: float, high: float) -> void:
	var a := floats(size)
	var b := floats(size)
	b.reverse()
	var small := PackedFloat32Array()
	small.resize(size)
	var out := PackedFloat64Array()
	out.resize(size)
	for i in size:
		out[i] = absf(a[i])
	print(hash(out.to_byte_array()))
	for i in size:
		out[i] = -a[i]
	print(hash(out.to_byte_array()))
	for i in size:
		out[i] = clampf(a[i], low, high)
	print(out)
	for i in size:
		out[i] = maxf(a[i], b[i]) - minf(b[i], a[i])
	print(out)
	for i in size:
		out[i] = a[i] / b[i]
	print(out)
	for i in size:
		small[i] = sqrt(absf(b[i])) / 3
	print(small)
	for i in size:
		out[i] = lerpf(a[i], 2, low)
	print(out)
	var total := 0.0
	for i in size:
		total += absf(small[i]) * 0.5 + minf(small[i], 1.0) * maxf(small[i], low)
	print(total)
	var largest := -INF
	for value in small:
		largest = maxf(largest, value)
	print(largest)


func int_maths(size: int, low: int, high: int) -> void:
	var a := PackedInt64Array()
	var b := PackedInt32Array()
	var bytes := PackedByteArray()
	for i in size:
		a.append(-9223372036854775808 if i == 2 else i * 37 % 23 - 11)
		b.append(i * 91 % 57 - 28)
	bytes.resize(size)
	var out := PackedInt64Array()
	out.resize(size)
	for i in size:
		out[i] = absi(a[i])
	print(out)
	for i in size:
		out[i] = -a[i]
	print(out)
	for i in size:
		b[i] = clampi(b[i] * 3, low, high)
	print(b)
	for i in size:
		bytes[i] = maxi(b[i], 0) + mini(bytes[i], 7)
	print(bytes)
	for i in size:
		out[i] = maxi(a[i], b[i])
	print(out)


func others(size: int) -> void:
	# A divisor that may be 0, and int division: the checked loop.
	var a := PackedInt64Array()
	a.resize(size)
	for i in size:
		a[i] = i / 2 + posmod(i, 5) + int(maxf(i, 2))
	print(a)
	for i in size:
		a[i] = max(a[i], 4)
	print(a)
	# Values held untyped.
	var low = 1
	var values := PackedFloat32Array([0.5, 1.5, -2.5])
	for i in values.size():
		values[i] = maxf(values[i], low)
	print(values)
	# Shared with a copy: written after copying.
	var copy := values
	for i in values.size():
		values[i] = -values[i] / 2.0
	print(values, copy)


func test():
	for size in [0, 1, 3, 8, 33]:
		float_maths(size, -1.5, 2.0)
		int_maths(size, -20, 200)
	float_maths(9, NAN, 1.0)
	float_maths(9, 3.0, -3.0)
	int_maths(9, 5, -5)
	others(11)
