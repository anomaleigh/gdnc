# A _notification() that causes itself without end, through the engine. A
# release build of 1.0.0-rc7 could lose the check that stops it where Godot
# does, and crash. Which function lost it depended on the whole project: the
# approved C++ of tests/emit/spike1 shows that mistake, this what a game sees.
extends Node

var depth := 0


func test():
	Engine.print_error_messages = false
	notification(5000)
	Engine.print_error_messages = true
	print("back, deep: ", depth > 1000)


func _notification(what: int) -> void:
	if what == 5000:
		depth += 1
		notification(5000)
