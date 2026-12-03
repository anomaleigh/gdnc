# await (Phase 4d): awaiting signals with zero, one and several arguments,
# awaiting a coroutine (one that suspends and one that returns at once),
# awaits inside loops and branches with state kept across suspensions,
# coroutines started without awaiting them (result unused), a lambda that
# awaits, and using a coroutine's result without await (a runtime error).
signal step
signal value_sent(value: int)
signal pair_sent(a: int, b: String)

var log_lines: Array[String] = []


func counter(times: int) -> int:
	var total := 0
	for i in times:
		await step
		total += i + 1
		log_lines.append("counter step %d total %d" % [i, total])
	log_lines.append("counter done %d" % total)
	return total


func instant(x: int) -> int:
	if x < 0:
		await step
	return x * 10


func receive() -> void:
	var v = await value_sent
	var p = await pair_sent
	log_lines.append("received %s %s" % [v, p])


func chain() -> void:
	var first := await counter(2)
	var second := await instant(4)
	log_lines.append("chain %d" % (first + second))


func test():
	counter.call(3) # Started, not awaited: runs until its first await.
	print(log_lines)
	for i in 3:
		step.emit()
	print(log_lines)
	log_lines.clear()

	receive.call()
	value_sent.emit(7)
	pair_sent.emit(1, "x")
	chain.call()
	step.emit()
	step.emit()
	print(log_lines)

	var waiter := func():
		var got = await value_sent
		print("lambda got ", got)
	waiter.call()
	value_sent.emit(99)
	var state = counter.call(1) # Runtime error: a coroutine must be awaited.
	print("not reached ", state)
