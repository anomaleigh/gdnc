# for over an int, a float, a Vector2, Vector2i, Vector3 or Vector3i held
# untyped (read from an Array, so the loop takes Variant::iter_init/next/get):
# zero, negative, fractional and NaN bounds, zero and negative
# steps, the type of each count, the variable changed inside the loop (the
# loop keeps its copy), continue and break, and the same in a coroutine.
signal step


func bounds() -> Array:
	return [3, 0, -2, 2.5, -1.0, NAN, 0.5, Vector2(1.5, 4.25), Vector2(3, 3), Vector2(2, -1), Vector2i(-2, 2), Vector2i(5, 1),
			Vector3(1.0, 2.0, 0.25), Vector3(3.0, -1.0, -1.5), Vector3(1.0, 5.0, 0.0), Vector3(2.0, 2.0, 1.0), Vector3(0.0, NAN, 1.0),
			Vector3i(10, 0, -3), Vector3i(0, 7, 2), Vector3i(4, 4, 1), Vector3i(0, 5, 0), Vector3i(-3, -9, -4)]


func test():
	for bound in bounds():
		var counts: Array = []
		for count in bound:
			counts.append(count)
		print(var_to_str(bound), " -> ", counts, " ", counts.map(func(x): return typeof(x)))
	var held = 4
	var line: Array = []
	for i in held:
		held = 100 # The loop keeps its copy.
		if i == 1:
			continue
		line.append(i)
	var down = Vector3i(10, 0, -3)
	for i in down:
		if i < 3:
			break
		line.append(i)
	print(line)
	print(await waiting_loops(bounds()))


func waiting_loops(p_bounds: Array) -> Array:
	var seen: Array = []
	for count in p_bounds[7]:
		seen.append(count)
		step.emit.call_deferred()
		await step
	for count in p_bounds[0]:
		seen.append(count)
	return seen
