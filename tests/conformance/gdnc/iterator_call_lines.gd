# The line a caller's frame shows while an object's _iter_init(), _iter_get()
# and _iter_next() run: the `for` line for the first two, and the line last
# run in the loop's body for _iter_next(), as in the interpreter, typed or
# untyped, with branches in the body.
class Counter:
	var size := 0

	func _iter_init(state):
		state[0] = 0
		print("init from line ", get_stack()[1].line)
		return size > 0

	func _iter_next(state):
		state[0] += 1
		print("next from line ", get_stack()[1].line)
		return state[0] < size

	func _iter_get(value):
		print("get from line ", get_stack()[1].line)
		return value


func test():
	var counter := Counter.new()
	counter.size = 3
	var total := 0
	for value in counter:
		total += value
		if value == 1:
			total += 10
	print(total)
	var untyped = counter
	for value in untyped:
		total -= 1
	print(total)
	for value in [1, 2]:
		total += value
	print(total)
