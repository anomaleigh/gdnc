# A resumed coroutine that returns emits `completed` while its variables
# still hold their values, as the interpreter's emits it before its stack
# is destroyed: a caller awaiting it resumes while an object only a
# variable of the coroutine holds is alive, and the object goes after.
signal go

var watched: WeakRef
var log_lines: Array[String] = []


class Noisy:
	extends RefCounted
	var log_lines: Array[String]

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			log_lines.append("held freed")


func hold() -> int:
	var held := Noisy.new()
	held.log_lines = log_lines
	watched = weakref(held)
	await go
	return 1


func waiter() -> void:
	var result := await hold()
	log_lines.append("caller resumed with %d, held alive: %s" % [result, watched.get_ref() != null])


func test():
	waiter()
	go.emit()
	log_lines.append("after emit, held alive: %s" % [watched.get_ref() != null])
	for entry in log_lines:
		print(entry)
