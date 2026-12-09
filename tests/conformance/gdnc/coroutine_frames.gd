# A compiled coroutine runs on a frame on its caller's stack, copied to the
# heap by its first await that suspends, as the interpreter copies its
# stack: every kind of variable keeps its value across that copy, an object
# held by one is referenced as many times as interpreted, before and after,
# and a call that never suspends, or fails to connect, leaves nothing behind.
# The signal's connection shows as the interpreter's, in its connections
# and in the engine's message when it cannot be made.
signal step

var log_lines: Array[String] = []
var result := ""
var finished := ""
var later: Array = []


class Tracked:
	extends RefCounted
	var name := "tracked"


func kept(times: int) -> String:
	var text := "start"
	var name: StringName = &"name"
	var list := [1, "two"]
	var point := Vector3(1, 2, 3)
	var where := Transform2D.IDENTITY.translated(Vector2(4, 5))
	var tracked := Tracked.new()
	var untyped = {"key": 1}
	var ready_value = await 7 # A value: the result at once, nothing suspends.
	log_lines.append("before %d %d" % [ready_value, tracked.get_reference_count()])
	for i in times:
		await step
		text += " %d" % i
		list.append(i)
		point.x += i
		untyped["key"] += i
		log_lines.append("step %d refs %d" % [i, tracked.get_reference_count()])
	return "%s %s %s %s %s %s %s" % [text, name, list, point, where.origin, tracked.name, untyped]


func never_suspends(value: int) -> int:
	var tracked := Tracked.new()
	if value < 0:
		await step
	return value * 2 + tracked.get_reference_count()


# A debug build stops the function with the error; a release build, as
# Godot's release interpreter, ends it with the state it made for the
# await, which never completes: a first call returns it, a resumed call
# completes with it (fails_later() is untyped: the release interpreter
# would leave the state in a typed int too, which compiled code cannot).
func fails() -> int:
	var tracked := Tracked.new()
	var missing := Signal(tracked, &"no_such_signal")
	await missing
	return 1


func fails_later():
	await step
	var tracked := Tracked.new()
	await Signal(tracked, &"no_such_signal")
	return 2


static func static_coroutine(source: Object) -> String:
	await source.step
	return "static resumed"


func test():
	var total := 0
	for i in 1000:
		total += await never_suspends(i)
	print("total ", total)
	var run := func():
		result = await kept(3)
	run.call()
	print(log_lines)
	var connection: Dictionary = step.get_connections()[0]
	print(connection.callable, " ", connection.flags)
	for i in 3:
		step.emit()
	print(log_lines)
	print(result)
	var run_static := func():
		finished = await static_coroutine(self)
	run_static.call()
	step.emit()
	print(finished)
	var run_later := func():
		later.append(await fails_later())
	run_later.call()
	step.emit()
	print(later.map(func(value): return type_string(typeof(value))))
	var first = fails.call()
	print(type_string(typeof(first)))
