# Multiple first suspensions must keep separate identities. An indirect
# signal still follows the dynamic path even if it happens to be ours.
signal tick(value: int)


func direct(label: String) -> void:
	var first: int = await tick
	var second: int = await tick
	print(label, " ", first, " ", second)


func indirect() -> void:
	var source: Signal = tick
	print("indirect ", await source)


func test():
	direct.call("a")
	direct.call("b")
	indirect.call()
	for connection in tick.get_connections():
		print(connection.callable.get_bound_arguments_count(), " ", connection.flags)
	tick.emit(7)
	print(tick.get_connections().size())
	tick.emit(11)
	print(tick.get_connections().size())
