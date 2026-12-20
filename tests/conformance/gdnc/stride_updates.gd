func test():
	for step in [1, 2, 3, 19]:
		mark(6, 19, step, false)
		mark(6, 19, step, true)
	mark(6, 5, 1, false)
	mark(4, 8, 2, false)
	var values: Array[int] = [7, 4, 3]
	for i in [0, 1, -1]:
		print(square(values, i), " ", rounded(values, i), " ", branched(values, i))
	print(changed(values, 1))
	counters()
	print(changing_step(), " ", negative_step())
	var frozen := {1: 3}
	frozen.make_read_only()
	readonly(frozen)
	print(frozen)


func mark(start: int, limit: int, step: int, shared: bool):
	var marks := PackedByteArray()
	marks.resize(14)
	var origin := 6
	var copy := PackedByteArray()
	if shared:
		copy = marks
	var i := start
	while i <= limit:
		marks[i - origin] = 3
		i += step
	print(i, " ", marks, " ", copy)


func square(a: Array[int], i: int) -> int:
	return a[i] * a[i]


func rounded(a: Array[int], i: int) -> int:
	return floori(31 / a[i]) * a[i]


func change(a: Array[int], i: int) -> int:
	a[i] = 8
	return 1


func changed(a: Array[int], i: int) -> int:
	return a[i] + change(a, i) + a[i]


func counters():
	var counts: Dictionary[String, int] = {}
	var alias := counts
	var name := "score"
	for i in 4:
		counts[name] = counts.get(name, 7) + 2
	print(alias)
	var index := 2
	var data = {2: 1.5}
	data[index] += 1
	print(data)
	data[index] += 0.125
	print(data)
	data = [1, 2, 3]
	data[index] += 1
	print(data)
	var floats := {&"key": 2.0}
	var label := &"key"
	floats[label] += 0.25
	print(floats)
	var more := {2: 2.5}
	more[index] += 1
	print(more)
	var other := "bonus"
	counts[other] = counts.get(name, 0) + 1
	print(counts)


func readonly(d: Dictionary):
	var key := 1
	var table := d
	table[key] += 1
	print("continued")


func branched(a: Array[int], i: int) -> int:
	var x := a[i]
	if x > 0:
		x += a[i]
	return x + a[i]


func changing_step():
	var data := PackedInt32Array()
	data.resize(16)
	var i := 0
	var step := 1
	while i < 16:
		data[i] = 7
		i += step
		step += 1
	return data


func negative_step():
	var data := PackedInt64Array()
	data.resize(8)
	var i := 7
	var step := -2
	while i >= 0:
		data[i] = -1
		i += step
	return data
