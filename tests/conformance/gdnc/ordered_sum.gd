func test():
	for n in [0, 1, 7, 8, 9, 16, 19]:
		cancellation(n)
	print(feedback(), " ", conditional(), " ", simple())


func cancellation(n: int):
	var a := PackedFloat64Array()
	for i in n:
		a.append([1.0e20, 1.0, -1.0e20, 3.0][i % 4])
	var total := -0.0
	for x in a:
		total += x * 0.5 + 1.0
	var dot := 0.0
	for i in n:
		dot += a[i] * 0.5
		dot += i
	var scalar := 0.0
	for i in range(-2, n):
		scalar += i * 0.125 + 0.5
	print(total, " ", dot, " ", scalar)


func feedback() -> float:
	var total := 1.0
	for i in 10:
		total += total * 0.5 + 1.0
	return total


func conditional() -> float:
	var total := 1.0
	for i in 19:
		if i > 4:
			total += i * 0.5 + 1.0
	return total


func simple() -> float:
	var total := 0.0
	for i in 19:
		total += i * 0.5
	return total
