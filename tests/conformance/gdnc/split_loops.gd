# Long loops, which web release builds run in batches of passes (the
# emitter's split loops, ScriptEmitter::close_loop()): what a pass leaves
# for the next, for the code after the loop and for the caller, with every
# way out of a loop taken long after its first batch.
class Ticker:
	extends RefCounted
	signal tick


var member := 0


func sums(n: int, scale: float) -> String:
	var total := 0
	var weight := 0.5
	var odd := false
	var last = null
	for i in range(n):
		total = (total * 31 + i) % 1000003
		weight = weight * 0.999 + scale
		odd = not odd
		last = i
		member += 1
	return "%d %.6f %s %s" % [total, weight, odd, last]


# Parameters and a typed local array changed in the loop.
func changed(n: int, left: int) -> Array[int]:
	var seen: Array[int] = [7]
	for i in range(n):
		left -= i % 3
		if i % 1000 == 999:
			seen.append(left)
	seen.append(left)
	return seen


func breaks(n: int, at: int) -> int:
	var passes := 0
	for i in range(n):
		if i % 2 == 0:
			continue
		if i > at:
			break
		passes += 1
	return passes


func returns(n: int, at: int) -> Variant:
	var text := "none"
	for i in range(n):
		text = "pass"
		if i == at:
			return [text, i]
	return text


func returns_inside(n: int, at: int) -> int:
	var count := 0
	for i in range(n):
		for j in range(i % 5):
			count += j
			if count >= at:
				return i * 10 + j
	return -1


func leaves(n: int) -> void:
	for i in range(n):
		member = i
		if i == 5000:
			return
	member = -1


func whiles(n: int) -> int:
	var steps := 0
	while n != 1:
		n = n / 2 if n % 2 == 0 else n - 1
		steps += 1
		if n == 1 and steps < 4000:
			n = 1000 + steps
	while steps > 10:
		steps -= 3
		if steps % 1000 == 1:
			continue
	return steps


func steps(from: int, to: int, step: int) -> String:
	var total := 0
	var last := 0
	for i in range(from, to, step):
		total += i
		last = i
	for i in range(from, to, -3):
		total -= i
		last += 1
	for i in range(to, from, 2):
		total ^= i
	return "%d %d" % [total, last]


# Bounds whose distance does not fit in an int.
func extremes() -> Array[int]:
	var seen: Array[int] = []
	var passes := 0
	for i in range(-9223372036854775807, 9223372036854775807):
		passes += 1
		if passes == 3000:
			seen.append(i)
			break
	for i in range(9223372036854775000 - 2500, 9223372036854775000):
		passes += 1
		seen[0] ^= i
	for i in range(9223372036854775807 - 2500, 9223372036854775807):
		passes += 1
		seen[0] ^= i
	seen.append(passes)
	return seen


# Set in some passes only, and read in later ones and after the loop.
func kept(n: int) -> String:
	var best := -1
	var where := -1.5
	for i in n:
		var here: int
		if i % 700 == 3:
			here = i
			best = here
		if i == 2000:
			where = float(best) + here
	return "%d %.1f" % [best, where]


func nested(n: int) -> int:
	var total := 0
	for i in range(n):
		var row: Array[int] = []
		for j in range(4):
			row.append(i + j)
		var k := 0
		while k < row.size():
			total += row[k]
			k += 1
			if total % 7 == 0:
				break
	return total


func calls(n: int) -> int:
	var total := 0
	var add := func(value: int) -> int: return total + value
	var ticker := Ticker.new()
	ticker.tick.connect(func() -> void: member += 2)
	for i in range(n):
		total = add.call(i) % 1000
		ticker.tick.emit()
	return total


# A read that fails long after the first batch.
func fails(n: int) -> String:
	var items: Array[int] = [1, 2, 3]
	var got := 5
	var total := 0
	for i in range(n):
		got = items[4 if i == 3000 else i % 3]
		total += got
	return "%d %d" % [got, total]


func fails_untyped(n: int) -> String:
	var items = [1, 2, 3]
	var got = 5
	var total := 0
	for i in range(n):
		got = items[4 if i == 3000 else i % 3]
		total += 1
	return "%s %d" % [got, total]


func waits(ticker: Ticker) -> void:
	var total := 0
	for i in range(3000):
		total += i
		if i % 1000 == 500:
			await ticker.tick
	print("waited ", total)


func test():
	print(sums(0, 0.25), " | ", sums(1, 0.25), " | ", sums(256, 0.25), " | ", sums(257, 0.25), " | ", sums(1281, 0.25), " | ", sums(20000, 0.25), " | ", member)
	print(changed(5000, 100))
	print(breaks(10000, 100), " ", breaks(10000, 256), " ", breaks(10000, 7001), " ", breaks(10000, 20000))
	print(returns(10000, 3), returns(10000, 256), returns(10000, 9999), returns(10000, -1))
	print(returns_inside(10000, 5), " ", returns_inside(10000, 9000), " ", returns_inside(100, 9000))
	leaves(10000)
	print(member)
	leaves(4000)
	print(member)
	print(whiles(123456789))
	print(steps(0, 9000, 2), " | ", steps(9000, 0, -2), " | ", steps(5, 5, 1), " | ", steps(-4000, 4000, 1))
	print(extremes())
	print(kept(5000), " | ", kept(1))
	print(nested(3000))
	member = 0
	print(calls(3000), " ", member)
	var ticker := Ticker.new()
	waits(ticker)
	for i in 3:
		ticker.tick.emit()
	print(fails(5000))
	print(fails_untyped(5000))
