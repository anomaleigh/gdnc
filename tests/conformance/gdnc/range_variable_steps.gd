# `for i in range(from, to, step)` with a step known only at run time (one
# compare per pass, ScriptEmitter's for<id>_flip): steps up and down, steps
# past the end, a zero step (no pass), a step changed in the body (the loop
# keeps its first), an untyped step, `continue`, nested loops, and a
# coroutine resumed inside the loop.
class Ticker:
	extends RefCounted
	signal tick


func walk(from: int, to: int, step: int) -> Array[int]:
	var seen: Array[int] = []
	for i in range(from, to, step):
		seen.append(i)
	return seen


func waits(step: int, ticker: Ticker) -> void:
	var total := 0
	for i in range(10, -10, step):
		total += i
		await ticker.tick
	print("waited ", total)


func test():
	print(walk(0, 10, 3), walk(10, 0, -3), walk(-5, 5, 5), walk(5, -5, -10))
	print(walk(3, 3, 1), walk(0, 5, 0), walk(5, 0, 0), walk(0, 5, -1), walk(5, 0, 1))
	print(walk(-9223372036854775807, -9223372036854775805, 1), walk(9223372036854775806, 9223372036854775800, -2))
	var step := 2
	var seen := []
	for i in range(0, 9, step):
		step = 100
		seen.append(i)
	print(seen)
	var untyped_step = -4
	seen.clear()
	for i in range(12, 0, untyped_step):
		if i == 8:
			continue
		seen.append(i)
	print(seen)
	var pairs := 0
	for a in range(1, 20, step / 25):
		for b in range(a, 0, -a):
			pairs += b
	print(pairs)
	var ticker := Ticker.new()
	waits(-7, ticker)
	for t in 3:
		ticker.tick.emit()
	print("end")
