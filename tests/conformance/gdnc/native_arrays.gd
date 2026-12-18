# Typed local Arrays of bools, ints, floats and Vector2i that never leave their
# function, which compiled code holds as plain values
# (gdnc::NativeArray): each operation it allows (indexing, negative too,
# size, resize, fill, clear, append), a variable reset by its declaration
# in a loop, one declared without a value, resize()'s int argument and its
# errors; then the same types used in ways that keep the Array (returned,
# printed, iterated, compared, captured, written with another type).


func test():
	print(sieve(50))
	print(numbers(5))
	print(reals())
	print(points())
	point_out_of_bounds()
	print(in_loop())
	print(declared_only())
	print(sizes())
	print(escapes())
	read_out_of_bounds()
	write_out_of_bounds()
	print("done")


func sieve(limit: int) -> Array:
	var marks: Array[bool] = []
	marks.resize(limit)
	var cleared := marks[3]
	marks.fill(true)
	var primes := []
	for p in range(2, limit):
		if marks[p]:
			primes.append(p)
			for m in range(p * p, limit, p):
				marks[m] = false
	return [cleared, marks.size(), marks[-1], marks[-3], primes]


func numbers(count: int) -> Array:
	var values: Array[int] = []
	for i in count:
		values.append(i * i)
	values[-1] = -7
	values[0] = values[1] + values[2]
	var untyped = values[3]
	var total := 0
	for i in values.size():
		total += values[i]
	values.resize(count + 2)
	return [total, untyped, typeof(untyped), values[count], values[-1], values.size()]


func reals() -> Array:
	var values: Array[float] = []
	values.append(0.5)
	values.append(-2.25)
	values.resize(4)
	values.fill(1.5)
	values[1] = 3.0
	var sum := 0.0
	for i in values.size():
		sum += values[i]
	values.clear()
	return [sum, values.size()]


func points() -> Array:
	var values: Array[Vector2i] = [Vector2i(-3, 9)]
	var first := values[0]
	values.append(Vector2i(7, 8))
	values[-1] = first + Vector2i(1, 2)
	var last = values[-1]
	values.resize(5)
	var zero := values[4]
	values.fill(Vector2i(-1, -2))
	var filled := values[2]
	values.clear()
	values.resize(1)
	var shared: Array[Vector2i] = [Vector2i.ZERO]
	var alias := shared
	alias[0] = first
	return [first, last, zero, filled, values[0], shared[0]]


func point_out_of_bounds():
	var values: Array[Vector2i] = []
	values.append(Vector2i(3, 4))
	print(values[1])


func in_loop() -> Array:
	var sizes := []
	for round in 3:
		var seen: Array[int] = []
		for i in round + 1:
			seen.append(i)
		sizes.append(seen.size())
	return sizes


func declared_only() -> Array:
	var flags: Array[bool]
	flags.append(true)
	flags.append(false)
	return [flags.size(), flags[0], flags[1]]


func sizes() -> Array:
	var values: Array[int] = []
	var ok := values.resize(3)
	var wrapped := values.resize(4294967298) # Array::resize() takes an int: 2.
	var size_after := values.size()
	var negative := values.resize(-1)
	return [ok, wrapped, size_after, negative, values.size()]


func escapes() -> Array:
	var returned := make()
	var printed: Array[int] = []
	printed.append(4)
	print(printed)
	var iterated: Array[float] = []
	iterated.append(2.5)
	var sum := 0.0
	for value in iterated:
		sum += value
	var compared: Array[bool] = []
	compared.append(true)
	var same: bool = compared == [true]
	var captured: Array[int] = []
	captured.append(9)
	var read_back := func(): return captured[0]
	var converted: Array[float] = []
	converted.append(1)
	return [returned, sum, same, read_back.call(), converted[0], typeof(converted[0])]


func make() -> Array[int]:
	var values: Array[int] = []
	values.append(1)
	return values


# Each in a function of its own: the error ends it.
func read_out_of_bounds() -> void:
	var values: Array[int] = []
	values.append(1)
	print(values[1])
	print("not reached")


func write_out_of_bounds() -> void:
	var values: Array[bool] = []
	values.resize(2)
	values[-3] = true
	print("not reached")
