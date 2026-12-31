# Loops over a packed array whose elements another array shares, as after
# duplicate(): Godot copies them at the first write (emit_packed_range(),
# PackedLoop). The other array must never change, a loop that writes nothing
# must leave both alone, and `b = a` stays one array.
func doubled(source: PackedVector2Array) -> PackedVector2Array:
	var out := source.duplicate()
	for i: int in out.size():
		out[i] *= 2.0
	return out


func from_other(source: PackedInt32Array) -> void:
	var out := source.duplicate()
	for i in out.size():
		out[i] = source[i] * 2 + out[i]
	print(source, " ", out)


func into_original(source: PackedInt32Array) -> void:
	var values := source.duplicate()
	var kept := values.duplicate()
	for i in values.size():
		values[i] = kept[i] + 1
	print(source, " ", values, " ", kept)


func both_written(source: PackedFloat64Array) -> void:
	var a := source.duplicate()
	var b := source.duplicate()
	for i in a.size():
		a[i] = b[i] + 1.0
		b[i] = a[i] * 3.0
	print(source, " ", a, " ", b)


func read_only(source: PackedFloat32Array) -> void:
	var out := source.duplicate()
	var total := 0.0
	for i in out.size():
		total += out[i] * 2.0 + i
	print(total, " ", source, " ", out)


func sometimes(source: PackedInt64Array, above: int) -> void:
	var out := source.duplicate()
	for i in out.size():
		if out[i] > above:
			out[i] = -1
	print(source, " ", out)


func alias(source: PackedInt32Array) -> void:
	var out := source.duplicate()
	var same := out
	for i in out.size():
		out[i] = same[i] + 1
		same[i] = out[i] * 2
	print(source, " ", out, " ", same)


func ranges(source: PackedInt32Array, from: int, to: int) -> void:
	var out := source.duplicate()
	for i in range(from, to):
		out[i] = i + 100
	print(source, " ", out)


func wrapped(source: PackedInt32Array, passes: int) -> void:
	var out := source.duplicate()
	var other := 0
	for i in range(passes):
		other = i % out.size()
		out[other] = out[other] + i
	print(source, " ", out, " ", other)


func again(source: PackedInt32Array) -> void:
	var out := source
	var kept := []
	for turn in 3:
		out = out.duplicate()
		for i in out.size():
			out[i] += turn + 1
		kept.append(out)
	print(source, " ", kept)


func counted(source) -> int:
	var values = PackedInt32Array(source)
	var other = values.duplicate()
	var total := 0
	for i in range(values.size()):
		if values[i] > 1:
			total += 1
	print(values, " ", other)
	return total


func past_the_end(source: PackedInt32Array) -> void:
	var out := source.duplicate()
	for i in range(out.size() + 1):
		out[i] = 9


func test():
	var points := PackedVector2Array([Vector2(1, 2), Vector2(3, 4)])
	print(doubled(points), " ", points, " ", doubled(PackedVector2Array()))
	var numbers := PackedInt32Array([1, 2, 3])
	from_other(numbers)
	into_original(numbers)
	both_written(PackedFloat64Array([1.0, 2.0]))
	read_only(PackedFloat32Array([0.5, 1.5]))
	for above in [0, 2, 9]:
		sometimes(PackedInt64Array([1, 2, 3]), above)
	alias(numbers)
	for bounds: Vector2i in [Vector2i(0, 3), Vector2i(1, 2), Vector2i(2, 2), Vector2i(3, 1), Vector2i(-2, 1), Vector2i(-3, 0)]:
		ranges(numbers, bounds.x, bounds.y)
	for passes in [0, 1, 7]:
		wrapped(numbers, passes)
	again(numbers)
	print(counted([1, 2, 3]), " ", counted([]))
	print(numbers)
	past_the_end(numbers)
	print("end ", numbers)
