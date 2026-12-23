# Threads that connect to one object's signals, or connect callables of one
# object, at once. The engine takes a lock of each object connected
# (Object::_postinitialize()), which GDNC's own objects must have too: a
# script, which a lambda without `self` or a static function belongs to, and
# a waiting coroutine's state.
extends Node

const THREADS := 8
const PASSES := 400


class Counter:
	signal counted(value: int)
	var seen: Array[int] = []

	func listen() -> void:
		var list := seen
		counted.connect(func(value): list.append(value * 2))
		counted.connect(take)

	static func take(_value: int) -> void:
		pass


signal go(value: int)

var gate := Semaphore.new()
var state: Object


func test():
	print(run_threads(connect_lambdas))
	state = call("waits")
	print(run_threads(connect_to_state))
	print(state.get_signal_connection_list("completed").size())
	go.emit(5)
	print(state.is_valid())


func run_threads(work: Callable) -> int:
	var threads: Array[Thread] = []
	for i in THREADS:
		var thread := Thread.new()
		thread.start(run_one.bind(work))
		threads.append(thread)
	for i in THREADS:
		gate.post()
	var total := 0
	for thread in threads:
		total += thread.wait_to_finish()
	return total


func run_one(work: Callable) -> int:
	gate.wait()
	return work.call()


func connect_lambdas() -> int:
	var total := 0
	for i in PASSES:
		var counter := Counter.new()
		counter.listen()
		counter.counted.emit(i)
		total += counter.seen[0]
	return total


func waits() -> int:
	return await go


func connect_to_state() -> int:
	var done := 0
	for i in PASSES:
		var target := RefCounted.new()
		var callable := Callable(target, "get_reference_count").unbind(1)
		if state.connect("completed", callable) == OK:
			done += 1
		state.disconnect("completed", callable)
	return done
