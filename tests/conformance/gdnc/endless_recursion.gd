# A function that calls itself without end: Godot stops at 2048 calls within
# each other, with an error in debug builds, and gives an empty value of the
# function's type. The game goes on. Only the first error is shown: Godot
# loses the outer calls from its own list there, and later backtraces lack them.
extends Node

var calls := 0


func test():
	print(typeof(untyped()))
	Engine.print_error_messages = false
	print(number(0))
	print(text() == "", list().size())
	nothing()
	print("back")
	print(first(1))
	print(typeof(by_name()))
	print(typeof(other(self)))
	print(typeof(listed(0)))
	print(factorial(20), " ", depth(1000))
	var counted := Counted.new()
	counted.down()
	print(counted.reached > 1000)
	Counted.fixed(0)
	print(typeof(Callable(Counted, "as_value").call(0))) # Named in a constant Callable only.
	print(typeof(Counted.STEPS_AS_VALUES[0].call(0)))
	Engine.print_error_messages = true
	print("done")


func untyped():
	return untyped()


func number(n: int) -> int:
	return number(n + 1)


func text() -> String:
	return text() + ""


func list() -> Array[int]:
	return list()


func nothing() -> void:
	nothing()


func first(n: int) -> int:
	return second(n)


func second(n: int) -> int:
	return first(n + 1)


const STEPS := [["one_step"], {0: "two_steps"}] # Chosen as it runs.


func listed(n: int):
	return call(STEPS[0][n], n)


func one_step(n: int):
	return call(STEPS[n + 1][n], n)


func two_steps(n: int):
	return call(STEPS[n][n], n)


func by_name():
	return call("by_name")


func other(node):
	return node.other(node)


func factorial(n: int) -> int:
	return 1 if n < 2 else n * factorial(n - 1)


func depth(n: int) -> int:
	return 0 if n == 0 else 1 + depth(n - 1)


class Counted:
	var reached := 0

	func down() -> void:
		reached += 1
		down()

	static func fixed(n: int) -> void:
		fixed(n + 1)

	static func as_value(n: int):
		return Callable(Counted, "as_value").call(n + 1)

	static func picked(n: int):
		return STEPS_AS_VALUES[n % 1].call(n + 1)

	const STEPS_AS_VALUES := [Callable(Counted, &"picked")]
