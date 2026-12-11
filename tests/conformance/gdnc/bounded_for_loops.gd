# for over a typed float, Vector2, Vector2i, Vector3, Vector3i or String
# (ITERATE_BEGIN_FLOAT ... ITERATE_STRING): counts over bounds read once,
# fractional, negative, empty and NaN bounds, zero and negative steps, each
# character of a String as a String, typed loop variables that convert,
# the container changed inside the loop (the loop keeps its copy),
# continue and break, and the same in a coroutine.
signal step


func test():
	var size := 2.5
	var nan_size := NAN
	var line: Array = []
	for f in size:
		line.append(f)
	for f in -1.0:
		line.append(f)
	for f in nan_size:
		line.append(f)
	print(line)
	line.clear()
	var v2 := Vector2(1.5, 4.25)
	for f in v2:
		line.append(f)
		v2 = Vector2(0, 100) # The loop keeps its copy.
	for f in Vector2(3, 3):
		line.append(f)
	var v2i := Vector2i(-2, 2)
	for i in v2i:
		if i == 0:
			continue
		line.append(i)
	print(line)
	line.clear()
	var v3 := Vector3(1.0, 2.0, 0.25)
	for f in v3:
		line.append(f)
	var down := Vector3(3.0, -1.0, -1.5)
	for f in down:
		line.append(f)
	var flat := Vector3(1.0, 5.0, 0.0)
	for f in flat:
		line.append(f)
	var v3i := Vector3i(10, 0, -3)
	for i in v3i:
		if i < 3:
			break
		line.append(i)
	for i in Vector3i(0, 7, 2):
		line.append(i)
	print(line)
	var text := "hé€😀!"
	var chars: Array = []
	for c in text:
		chars.append(c)
		text = "" # The loop keeps its copy.
	for c in "":
		chars.append(c)
	print(chars, " ", chars.size())
	var typed_line: Array = []
	for f: float in Vector2i(0, 3):
		typed_line.append(f)
	for c: String in "ab":
		typed_line.append(c)
	for i: int in Vector3i(5, 0, -2):
		typed_line.append(i)
	print(typed_line, " ", typed_line.map(func(x): return typeof(x)))
	print(await waiting_loops())


func waiting_loops() -> Array:
	var seen: Array = []
	for f in Vector2(0, 2):
		seen.append(f)
		step.emit.call_deferred()
		await step
	for c in "xy":
		seen.append(c)
		step.emit.call_deferred()
		await step
	for i in Vector3i(0, 4, 2):
		seen.append(i)
	return seen
