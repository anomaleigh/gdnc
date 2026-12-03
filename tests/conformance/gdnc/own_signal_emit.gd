# `signal_name.emit(...)` on the script's own signals, which compiled code
# emits by name without building the Signal: no, one and several arguments,
# arguments computed by calls (which may emit too), emits inside branches
# and loops, a signal nobody listens to, a listener given too few
# arguments (the engine's error), and the signal read through `self`.
signal ping
signal moved(x: int, y: int)
signal quiet(value: int)

var log := []


func heard_ping() -> void:
	log.append("ping")


func heard_moved(x: int, y: int) -> void:
	log.append([x, y])


func next() -> int:
	ping.emit()
	return log.size()


func test():
	ping.connect(heard_ping)
	moved.connect(heard_moved)
	moved.connect(func(x: int) -> void: log.append(x)) # Wrong argument count: the engine reports it.
	ping.emit()
	moved.emit(1, 2)
	moved.emit(next(), next() * 10)
	for i in 3:
		if i % 2 == 0:
			moved.emit(i, -i)
		else:
			ping.emit()
	quiet.emit(5)
	print(log)
	self.ping.emit()
	print(log.size())
