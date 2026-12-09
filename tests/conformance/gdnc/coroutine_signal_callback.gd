# A coroutine's state called through `_signal_callback` by hand, as
# GDScriptFunctionState::_signal_callback() takes it: the last argument
# must be a function state, the others are the await's result, and it
# returns what the function returns, or the next state if it waits again.
# A state whose function went on past its await reports that its function
# is gone (`Parameter "function" is null.`), as does the connection that
# await made when its signal comes later; one cleared with its instance,
# or called while its function runs, that its script is gone.
signal first
signal second
signal third

var log_lines: Array[String] = []
var running_state: Object


class Holder:
	extends Node
	signal go

	func wait(log_lines: Array[String]) -> void:
		await go
		log_lines.append("holder resumed")


signal fourth


# Awaits the signal it was resumed past by hand, whose connection is still there.
func twice() -> void:
	await fourth
	log_lines.append("twice resumed by hand")
	await fourth
	log_lines.append("twice resumed by the signal")


# Calls its own state while it runs.
func runner() -> void:
	await third
	by_hand(running_state, ["while running", running_state])
	log_lines.append("runner done")


func waiter() -> String:
	var got = await first
	log_lines.append("first gave %s" % [got])
	got = await second
	log_lines.append("second gave %s" % [got])
	return "done"


func observer() -> void:
	log_lines.append("completed with %s" % await waiter())


# Each in its own call: an error ends only that function.
func by_hand(state: Object, arguments: Array) -> void:
	var result = state.callv("_signal_callback", arguments)
	# A state, when the function waits again (its ID differs between runs).
	log_lines.append("by hand %s: %s" % [arguments.size(), "a state" if result is Object else str(result)])


func test():
	observer()
	# The state waiting at the first await, as its connection binds it.
	var state: Object = first.get_connections()[0].callable.get_bound_arguments()[0]
	# The connection itself: Callable(state, "_signal_callback").bind(state).
	var connection: Callable = first.get_connections()[0].callable
	log_lines.append("connection: %s %s %s %s" % [connection.get_method(), connection.get_argument_count(), connection.bind(1).get_method(), connection.bind(1).get_argument_count()])
	by_hand(state, [])
	by_hand(state, [1, 2])
	by_hand(state, ["by hand", state])
	by_hand(state, ["again", state])
	first.emit("late")
	second.emit("in time")
	by_hand(state, ["after", state])
	# Cleared with its instance: its script is gone, as it is for a state
	# called while its function runs.
	var holder := Holder.new()
	holder.wait(log_lines)
	var cleared: Object = holder.go.get_connections()[0].callable.get_bound_arguments()[0]
	holder.free()
	by_hand(cleared, ["after free", cleared])
	twice()
	var again: Object = fourth.get_connections()[0].callable.get_bound_arguments()[0]
	by_hand(again, ["first time", again])
	log_lines.append("fourth connections: %s" % fourth.get_connections().size())
	fourth.emit()
	runner()
	running_state = third.get_connections()[0].callable.get_bound_arguments()[0]
	third.emit()
	for entry in log_lines:
		print(entry)
