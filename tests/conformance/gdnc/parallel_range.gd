# Grouped ranges: lanes stop at different times. Consume results in
# order, including the first failed test and any leftover iterations.
func test():
	for limit in [0, 1, 6, 31]:
		for size in [0, 1, 7, 8, 9, 16, 29]:
			print(advance(-3, size - 3, limit), " ", settle(size, limit))
	print(advance(4, -2, 10))
	print(advance(9223372036854775789, 9223372036854775807, 2))
	print(advance(-9223372036854775807, -9223372036854775790, 2))
	print(feedback(18), " ", carried(17), " ", strided(31))


func advance(low: int, high: int, limit: int) -> float:
	var total := 0.0
	for i in range(low, high):
		var x := i * 0.125
		var velocity := 0.75
		var n := 0
		while n < limit and x < 2.5:
			var old := velocity
			velocity = velocity * 0.875 + 0.03125
			x += old
			n += 1
		if n == limit:
			total = total * 0.5 + x
		else:
			total = total * 0.25 - x
	return total


func settle(size: int, limit: int) -> float:
	var sum := 0.0
	for i in size:
		var x := i * 0.1
		var n := 0
		while n < limit:
			x = x * 0.875 + 0.125
			n += 1
		sum += x
	return sum


# The final assignment changes the next iteration's input.
func feedback(size: int) -> float:
	var bias := 0.25
	for i in range(size):
		var x := i * 0.125 + bias
		var n := 0
		while n < 3:
			x = x * 0.75
			n += 1
		bias = x
	return bias


# The inner loop itself carries state between range iterations.
func carried(size: int) -> float:
	var x := 1.0
	for i in range(size):
		var n := 0
		while n < 2:
			x = x * 0.875 + i
			n += 1
	return x


func strided(size: int) -> float:
	var total := 0.0
	for i in range(1, size, 2):
		var x := i * 0.5
		while x > 0.75:
			x *= 0.5
		total += x
	return total
