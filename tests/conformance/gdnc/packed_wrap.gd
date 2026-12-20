func test():
	for start in [-2, 0, 2, 9]:
		for stop in [0, 3, 5, 19]:
			cycle_values(start, stop)
	print(reassigned())


func cycle_values(start: int, stop: int):
	var a := PackedInt32Array([1, 3, 5, 7, 9])
	var b := PackedByteArray([255, 2, 3, 4, 5])
	var total := 0
	for i in range(start, stop):
		var j := i % a.size()
		b[j] = (b[j] + a[j]) & 255
		total += b[j] + j + i
	print(total, " ", b)
	var snapshot := b
	for i in range(start, stop):
		var j := i % b.size()
		b[j] = 1
	print(snapshot, " ", b)


func reassigned() -> int:
	var a := PackedInt32Array([1, 2, 3])
	var total := 0
	for i in 8:
		var j := i % a.size()
		j = 1
		total += a[j]
	return total
