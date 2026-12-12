# Native local arrays with inferred indexes and values: out-of-bounds
# reads and writes, negative resize, shrink and grow, clearing in a loop.


func test():
	print(inferred_index_reads())
	inferred_read_oob()
	inferred_write_oob()
	inferred_negative_oob()
	print(negative_resize())
	print(shrink_and_grow())
	print(float_array_int_value())
	print(bool_array())
	print(cleared_in_loop(3))
	print(after_fill())
	print("done")


func inferred_index_reads() -> Array:
	var a: Array[int] = []
	a.resize(4)
	var i = 0
	while i < 4:
		a[i] = i * i
		i += 1
	var last = -1
	var total = 0
	for k in a.size():
		total += a[k]
	return [a[last], total, a[2]]


func inferred_read_oob() -> void:
	var a: Array[int] = []
	a.resize(2)
	var i = 5
	print(a[i])


func inferred_write_oob() -> void:
	var a: Array[float] = []
	a.resize(2)
	var i = 2
	var v = 1.5
	a[i] = v
	print("after")


func inferred_negative_oob() -> void:
	var a: Array[bool] = []
	a.resize(2)
	var i = -3
	print(a[i])


func negative_resize():
	var a: Array[int] = []
	var n = -1
	var err = a.resize(n)
	return [err, a.size()]


func shrink_and_grow() -> Array:
	var a: Array[int] = []
	a.resize(3)
	a.fill(7)
	a.resize(1)
	a.resize(3)
	var out := []
	for k in 3:
		out.append(a[k])
	return out


func float_array_int_value() -> Array:
	var a: Array[float] = []
	a.resize(2)
	var x = 3
	a.fill(x)
	a.append(x)
	var out := []
	for k in a.size():
		out.append(a[k])
	return out


func bool_array() -> Array:
	var a: Array[bool] = []
	a.resize(2)
	a[1] = true
	var b = a[1]
	var c = a[0]
	return [b, c, typeof(b)]


func cleared_in_loop(n: int) -> Array:
	var out := []
	for k in n:
		var a: Array[int] = []
		a.append(k)
		a.append(k * 2)
		out.append(a.size())
		out.append(a[-1])
	return out


func after_fill() -> Array:
	var a: Array[int] = []
	a.fill(3)
	a.resize(2)
	var r = a.resize(2)
	return [a.size(), r]
