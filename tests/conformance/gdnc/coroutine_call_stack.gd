# A resumed coroutine that finishes stays on the call stack, at its last
# line, while the functions awaiting it run, as the interpreter leaves a
# function only after it emits `completed`: get_stack() and the backtrace
# under an error show what resumed them.
signal go


func stack(label: String) -> void:
	print(label)
	for frame in get_stack():
		print("  ", frame.function, ":", frame.line)


func value_end() -> int:
	await go
	var a := 1
	a += 1
	return a


func plain_end(skip: bool) -> void:
	await go
	var a := 1
	if not skip:
		a += 1


func await_end() -> void:
	await go


func failing() -> int:
	await go
	var nothing = null
	return nothing.missing


func middle() -> int:
	var result: int = await value_end()
	stack("middle")
	return result + 1


func outer() -> void:
	print(await middle())
	stack("outer")


func after_plain(skip: bool) -> void:
	await plain_end(skip)
	stack("after plain")


func after_await() -> void:
	await await_end()
	stack("after await")


func after_failing() -> void:
	print(await failing())
	stack("after failing")


func twice() -> void:
	await go
	await go
	stack("twice")


func error_after() -> void:
	var result = await value_end()
	result.missing = 1


# A coroutine that drops the last reference to its own object: the run holds
# it until the functions awaiting it have run.
class Counted:
	extends RefCounted
	var log_lines: Array

	func wait(resumer: Signal, holder: Array):
		await resumer
		holder.clear()
		log_lines.append("resumed")

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			log_lines.append("freed")


func counted(log_lines: Array) -> void:
	var holder := [Counted.new()]
	holder[0].log_lines = log_lines
	await holder[0].wait(go, holder)
	log_lines.append("awaited")


func test():
	outer()
	go.emit()
	after_plain(true)
	go.emit()
	after_plain(false)
	go.emit()
	after_await()
	go.emit()
	after_failing()
	go.emit()
	twice()
	go.emit()
	go.emit()
	var log_lines := []
	counted(log_lines)
	go.emit()
	print(log_lines)
	stack("back")
	error_after()
	go.emit()
