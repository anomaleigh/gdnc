# `for` over an int and over an Array (typed or not), compiled as a count
# and an index as the interpreter's ITERATE_INT and ITERATE_ARRAY: the
# count is taken once, the Array's size at every step.
class Item:
	var value := 0


const NAMES := ["a", "b", "c"]


func test() -> void:
	for k in 3:
		print("k ", k)
	for k in 0:
		print("never")
	for k in -2:
		print("never")
	var n := 3
	for k in n:
		n = 10
		print("n ", k, " ", n)

	var items: Array[Item] = []
	for i in 4:
		var item := Item.new()
		item.value = i * 10
		items.append(item)
	var sum := 0
	for item: Item in items:
		sum += item.value
	print(sum)

	var shrinking := [1, 2, 3, 4, 5]
	for x in shrinking:
		print("x ", x)
		if x == 2:
			shrinking.pop_back()
			shrinking.pop_back()
	for name in NAMES:
		print(name)
	var empty: Array = []
	for x in empty:
		print("never")

	var mixed := [1, "two", 3.0, null]
	for x in mixed:
		if x == null:
			continue
		print(typeof(x), " ", x)
		if x is float:
			break

	var total := 0
	for i in 100:
		for item: Item in items:
			total += item.value
		for k in 4:
			total += k
	print(total)
	await_loop()


func await_loop() -> void:
	var values := [5, 6, 7]
	for v in values:
		await Engine.get_main_loop().process_frame
		print("after await ", v)
