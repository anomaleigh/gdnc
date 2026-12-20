# `for` over typed packed arrays of numbers, vectors and colours, which
# compiled code runs as an index into its own copy, as the interpreter's
# ITERATE_PACKED_* opcodes: every such type, typed and untyped loop
# variables, an int array into a float variable, an empty array, the
# array grown and changed inside its loop (a Variant copy of a packed
# array shares it, so the loop sees both), the variable given another
# array inside its loop (the loop keeps the first), break and continue, a String array (the engine's
# iteration), and a coroutine awaiting inside the loop.
signal step


func walk() -> Array:
	var out := []
	for b in PackedByteArray([1, 255]):
		out.append(b)
	for n in PackedInt32Array([-5, 7]):
		out.append([n, typeof(n)])
	for n: int in PackedInt64Array([1 << 40]):
		out.append(n)
	for f in PackedFloat32Array([0.1, 2.5]):
		out.append([f, typeof(f)])
	for f: float in PackedFloat64Array([0.1]):
		out.append(f)
	for f: float in PackedInt32Array([3]):
		out.append([f, typeof(f)])
	for v in PackedVector2Array([Vector2(1, 2)]):
		out.append(v)
	for v: Vector3 in PackedVector3Array([Vector3(1, 2, 3)]):
		out.append(v)
	for v in PackedVector4Array([Vector4(1, 2, 3, 4)]):
		out.append(v)
	for c: Color in PackedColorArray([Color.RED]):
		out.append(c)
	for s in PackedStringArray(["a", "b"]):
		out.append(s)
	for n in PackedInt32Array():
		out.append("never")
	return out


func changed() -> Array:
	var out := []
	var values := PackedInt32Array([1, 2, 3])
	for n in values:
		if n == 1:
			values.append(4)
			values[2] = 30
		if n == 2:
			continue
		out.append(n)
	out.append(values)
	var replaced := PackedInt32Array([1, 2])
	for n in replaced:
		replaced = PackedInt32Array([7, 8, 9])
		out.append(n)
	var points := PackedVector2Array([Vector2.ONE, Vector2.ZERO, Vector2.UP])
	for p in points:
		if p == Vector2.ZERO:
			break
		out.append(p)
	return out


func suspended() -> int:
	var total := 0
	for n: int in PackedInt32Array([2, 3]):
		await step
		total += n
	return total


func test():
	reused(1)
	rewritten()
	inferred()
	dynamic(false)
	dynamic(true)
	print(walk())
	print(changed())
	var waiter := func(): print(await suspended())
	waiter.call()
	step.emit()
	step.emit()


# Each local keeps a packed array, even when append converts its input.
func inferred():
	var ids = PackedInt32Array()
	ids.append(3.75)
	var sum = 0
	for id in ids:
		sum += id
		if id == 3:
			ids.append(4)
	print(sum, " ", typeof(sum))
	var samples = PackedFloat32Array()
	samples.append(2)
	for sample in samples:
		print(sample, " ", typeof(sample))
	var points = PackedVector2Array()
	points.append(Vector2(1, 2))
	for point in points:
		print(point.x + point.y)
	var names = PackedStringArray()
	names.append("first")
	for label in names:
		print(label)
	var text = "aβ"
	for character in text:
		print(character)


# Changing the container or the loop variable must keep dynamic behaviour.
func dynamic(use_strings):
	var items = PackedInt32Array()
	items.append(7)
	if use_strings:
		items = ["text"]
	for item in items:
		print(item, " ", typeof(item))
	var values = PackedInt64Array()
	values.append(9)
	for value in values:
		value = "changed"
		print(value)


# The three inner loops share a slot. Skipping either numeric loop must
# not change the type used by the next one or the next outer iteration.
func reused(skip):
	var weights = PackedFloat64Array()
	weights.append(0.25)
	var ids = PackedInt64Array()
	ids.append(1 << 40)
	var label = "β"
	var total = 0.0
	var hits = 0
	for turn in range(3):
		if turn != skip:
			for weight in weights:
				total += weight
		for id in ids:
			if id > 100:
				hits += 1
		for letter in label:
			print(letter)
	print(total, " ", hits, " ", typeof(total), " ", typeof(hits))


# A write other than the iterator assignment disqualifies this slot.
func rewritten():
	var ids = PackedInt32Array()
	ids.append(1)
	var weights = PackedFloat32Array()
	weights.append(0.5)
	for id in ids:
		id = "other"
		print(id)
	for weight in weights:
		print(weight)
