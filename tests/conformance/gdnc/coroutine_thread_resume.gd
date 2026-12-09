# A coroutine resumed on the main thread, then by a signal a worker thread
# emits: it runs on the thread that emitted, connects its next await
# there, and completes there, emitting `completed` on that thread. The
# await does everything the frame needs to wait before it connects the
# signal, as OPCODE_AWAIT lists its state first: once connected, the frame
# may resume on another thread at once.
signal step

var log_lines: Array[String] = []


func on_main() -> String:
	return "main" if OS.get_thread_caller_id() == OS.get_main_thread_id() else "worker"


func waiter() -> String:
	var counted := 0
	log_lines.append("waiting on %s" % on_main())
	for i in 3:
		await step
		counted += 1
		log_lines.append("resumed %d on %s" % [counted, on_main()])
	return "done after %d" % counted


func observer() -> void:
	var result := await waiter()
	log_lines.append("completed with '%s' on %s" % [result, on_main()])


func emit_twice() -> void:
	step.emit()
	step.emit()


func test():
	observer()
	step.emit()
	var worker := Thread.new()
	worker.start(emit_twice)
	worker.wait_to_finish()
	log_lines.append("connections left: %d" % step.get_connections().size())
	for entry in log_lines:
		print(entry)
