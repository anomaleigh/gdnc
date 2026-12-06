# A script's own methods and signals used as values: into a temporary, a
# local (untyped, typed, and one holding a reference-counted object whose
# release prints), a member, a member initialiser, and read through get().
class Tracked:
	func _notification(what):
		if what == NOTIFICATION_PREDELETE:
			print("tracked freed")


signal pinged(value: int)

var stored: Callable
var stored_signal = null
var made := make(on_ping)


func make(callable: Callable) -> Callable:
	return callable


func on_ping(value: int) -> void:
	print("ping ", value)


func test():
	var callback = Tracked.new()
	callback = on_ping
	callback.call(1)
	var typed: Callable = on_ping
	typed.call(2)
	var signal_value := pinged
	print(signal_value.get_name(), " ", typed.get_method(), " ", callback == typed)
	stored = on_ping
	stored_signal = pinged
	stored.call(3)
	made.call(4)
	signal_value.connect(on_ping)
	stored_signal.emit(5)
	pinged.emit(6)
	print(get("on_ping") == typed, " ", get("pinged") == signal_value)
	var total := 0
	for i in 100:
		var c := on_ping
		var s := pinged
		total += int(c.is_valid()) + int(s.is_null())
	print(total)
	print([on_ping, pinged].size())
