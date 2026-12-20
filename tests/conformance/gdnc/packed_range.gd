# Element-wise arithmetic, a reduction and the checked fallback.
func test():
	for size in [0, 1, 3, 8, 17, 65]:
		print(transform(size))
	var values := PackedInt32Array([2, 4, 6])
	var alias := values
	for i in range(3):
		values[i] = values[i] * 3
	print(values, " ", alias)
	for i in range(-3, 0):
		values[i] = values[i] + 1
	print(values)
	var origin := 3
	for i in range(3, 6):
		print(values[i - origin])
	var count := 0
	for i in range(3, 6):
		if values[i - origin] > 10:
			count += 1
	print(count)
	print(changing_origin(), " ", changing_index())


func transform(size: int) -> float:
	var a := PackedFloat32Array()
	var b := PackedFloat64Array()
	a.resize(size)
	b.resize(size)
	for i in size:
		a[i] = i * 0.25
		b[i] = i * 0.5
	for i in range(size):
		b[i] = a[i] * 3.0 + b[i]
	var total := 0.0
	for i in size:
		total += b[i]
	return total


func changing_origin() -> int:
	var a := PackedByteArray([1, 2, 3])
	var origin := 0
	var total := 0
	for i in range(3):
		total += a[i - origin]
		origin += 1
	return total


func changing_index() -> int:
	var a := PackedByteArray([1, 2, 3])
	var total := 0
	for i in range(3):
		i = 1
		total += a[i]
	return total
