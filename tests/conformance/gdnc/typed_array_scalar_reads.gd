# Elements of typed Arrays read into an int, float or bool
# (gdnc::array_get()): members, locals and parameters, negative indices, an
# untyped index, a read-only array, an element changed between reads, a
# coroutine, and reads out of bounds (the target as it was, in release).
const FIXED: Array[int] = [4, 5]

var ints: Array[int] = [3, 1, 4, 1, 5]


class Ticker:
	extends RefCounted
	signal tick


func bump(values: Array[int]) -> int:
	values[0] += 10
	return 1


func sum(values: Array[int]) -> int:
	var total := 0
	for i in range(values.size()):
		total += values[i] * values[i] - values[-1 - i]
	return total


func waits(floats: Array[float], ticker: Ticker) -> void:
	var first: float = floats[0]
	await ticker.tick
	print(first + floats[-1])


func test():
	var floats: Array[float] = [0.5, 2.25, -1.0]
	var flags: Array[bool] = [true, false, true]
	print(sum(ints), " ", ints[0] + bump(ints), " ", ints[0])
	var j = 2
	var picked: int = ints[j]
	var fixed: int = FIXED[-1]
	print(picked, " ", fixed, " ", floats[1] * 2.0, " ", floats[-1] < 0.0)
	var count := 0
	for i in flags.size():
		if flags[i]:
			count += 1
		if not flags[i]:
			count += 10
	print(count)
	var plain: Array = [7, 2.5]
	var seven: int = plain[0]
	print(seven, " ", plain[1])
	var ticker := Ticker.new()
	waits(floats, ticker)
	floats[-1] = 8.0
	ticker.tick.emit()
	print(read_past_end(ints))
	print(read_past_start(floats))
	print(read_bool_past_end(flags))
	print("end")


func read_past_end(values: Array[int]) -> int:
	var kept := 7
	kept = values[5] # Runtime error.
	return kept


func read_past_start(values: Array[float]) -> float:
	var kept := 1.5
	kept = values[-4] # Runtime error.
	return kept


func read_bool_past_end(values: Array[bool]) -> bool:
	var kept := true
	kept = values[3] # Runtime error.
	return kept
