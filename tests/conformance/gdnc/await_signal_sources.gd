# await on different sources (gdnc::await_begin(), as OPCODE_AWAIT): a
# signal of a RefCounted script object (counted correctly afterwards: the
# runtime reaches it through the Signal and makes it no wrapper), the state
# of a compiled coroutine and of an interpreted one (a script made at run
# time), a signal of a freed object and an empty Signal (the connect fails:
# an error, and the function stops with its type's empty value, on the
# first await or after resuming), a freed object (the same), and a value
# that is neither (the result at once).

class Source:
	extends RefCounted
	signal ready_now(value)


class Worker:
	extends RefCounted
	signal step

	func run() -> String:
		await step
		await step
		return "worker done"


func wait_for(source: Source) -> void:
	var value = await source.ready_now
	print("got ", value * 2)


func wait_for_worker(worker: Worker) -> void:
	print(await worker.run())


func wait_for_interpreted(object) -> void:
	print(await object.run())


func wait_for_signal(awaited: Signal) -> int:
	await awaited
	print("never printed")
	return 1


func resume_then_fail(source: Source, awaited: Signal) -> String:
	await source.ready_now
	await awaited
	return "never returned"


func report_resumed(source: Source, awaited: Signal) -> void:
	print("resumed, then failed: [", await resume_then_fail(source, awaited), "]")


func wait_for_value(value) -> void:
	var result = await value
	print("at once: ", result)


func test():
	var source := Source.new()
	var copies := []
	wait_for.call(source) # Started, not awaited: waits for the signal.
	source.ready_now.emit(21)
	for i in 3:
		copies.append(source)
	print(copies.size(), " ", source.get_reference_count())
	copies.clear()
	print(source.get_reference_count())

	var worker := Worker.new()
	wait_for_worker.call(worker)
	worker.step.emit()
	print("between steps")
	worker.step.emit()
	print(worker.get_reference_count())

	var script := GDScript.new()
	script.source_code = "extends RefCounted\nsignal go\nfunc run():\n\tawait go\n\treturn \"interpreted done\"\n"
	script.reload()
	var interpreted = script.new()
	wait_for_interpreted.call(interpreted)
	print("interpreted waiting")
	interpreted.go.emit()

	var gone := Node.new()
	var signal_of_gone: Signal = gone.tree_entered
	gone.free()
	print("first await failed: ", await wait_for_signal(signal_of_gone))
	print("empty signal: ", await wait_for_signal(Signal()))
	var again := Source.new()
	report_resumed.call(again, signal_of_gone)
	again.ready_now.emit(1)
	wait_for_value.call(gone)
	wait_for_value.call(5)
	wait_for_value.call(null)
	wait_for_value.call(RefCounted.new() != null)
	print("end")
