# `for` over an untyped value holding an Array: gdnc::iter_init(),
# iter_get() and iter_next() read the Array in place, as the engine's
# Variant::iter_*() do; the size is read again at each step, so elements
# added or removed by the loop are seen, and the loop holds the Array it
# started with even if the variable changes.
func test():
	var empty = []
	for e in empty:
		print("never ", e)
	var values = [1, "two", 3.5, null, [4], {5: 6}]
	for value in values:
		print(value)
	var growing = [1, 2]
	for value in growing:
		if growing.size() < 5:
			growing.append(value * 10)
		print("growing ", value)
	var shrinking = [1, 2, 3, 4, 5]
	for value in shrinking:
		shrinking.pop_back()
		print("shrinking ", value)
	var replaced = [1, 2, 3]
	for value in replaced:
		replaced = ["x"]
		print("replaced ", value)
	var changed = [1, 2, 3]
	for value in changed:
		changed[2] = value * 100
		print("changed ", value)
	var read_only = [7, 8]
	read_only.make_read_only()
	for value in read_only:
		print("read only ", value)
	var outer = [[1, 2], [], [3]]
	for row in outer:
		for cell in row:
			print("cell ", cell)
	var container = [1, 2]
	for value in container:
		if value == 1:
			continue
		print("after continue ", value)
	var total := 0
	var numbers = range(10)
	for n in numbers:
		if n == 7:
			break
		total += n
	print("total ", total)
