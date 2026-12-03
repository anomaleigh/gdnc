# Helper for signals.gd: a global class that declares and emits a signal.
class_name SignalHelper

signal pinged(count: int)

var count := 0


func ping():
	count += 1
	pinged.emit(count)
