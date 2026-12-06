# A RefCounted script's object is referenced while one of its functions
# runs, as the interpreter's `self` is: get_reference_count() counts it, in
# _init(), a method and each run of a coroutine, and an object whose last
# other reference goes during a call lives until the call returns.
class Counted:
	var name := "counted"
	var log: Array = []

	func _init():
		log.append(get_reference_count())

	func count() -> int:
		return get_reference_count()

	func drop_from(holder: Array) -> String:
		holder.clear()
		var text := name + " still here " + str(get_reference_count())
		return text

	func waits(signal_source: Signal) -> void:
		log.append(get_reference_count())
		await signal_source
		log.append(get_reference_count())

	func _notification(what):
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)


signal ping


func test():
	var counted := Counted.new()
	print(counted.log, " ", counted.count(), " ", counted.get_reference_count())
	var holder: Array = [Counted.new()]
	print(holder[0].drop_from(holder))
	print("after the call")
	var waiting := Counted.new()
	var untyped = waiting
	untyped.waits(ping)
	print(waiting.log, " ", waiting.get_reference_count())
	ping.emit()
	print(waiting.log, " ", waiting.get_reference_count())
