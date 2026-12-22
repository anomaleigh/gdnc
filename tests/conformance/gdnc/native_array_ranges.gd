# Typed local Arrays held as plain values (gdnc::NativeArray) indexed by a
# range loop's variable, whose bounds compiled code checks once before the
# loop where the whole range fits (gdnc::range_fits()): ranges that fit,
# and each way one may not (past the end, below zero, going down, a step
# that overflows), and bodies that change the variable, the offset or the
# array, after which the check before the loop says nothing.


func test():
	print(fits(6))
	print(offsets(10, 14))
	print(from_the_end())
	print(guarded_by_the_body(3))
	print(going_down())
	print(overflowing_step())
	print(variable_changed())
	print(offset_changed())
	print(array_grown())
	print(nested())
	print(empty_ranges())
	past_the_end(4)
	past_the_end_with_offset(7)
	below_zero(2)
	array_shrunk()
	array_emptied()
	overflowed_index()
	doubled_index(5)
	doubled_index(10)
	print("done")


func fits(count: int) -> Array:
	var values: Array[int] = []
	values.resize(count)
	for i in range(count):
		values[i] = i * i
	for i in range(1, count, 2):
		values[i] = -values[i]
	var total := 0
	for i in range(0, count):
		total = total * 10 + values[i]
	return [total, values[0], values[-1]]


func offsets(low: int, high: int) -> Array:
	var marks: Array[bool] = []
	marks.resize(high - low + 1)
	for i in range(low, high, 3):
		marks[i - low] = true
	var found := []
	for i in range(0, high - low):
		if marks[i + 1]:
			found.append(i)
		if marks[1 + i]:
			found.append(-i)
	return found


# Index -1 is the last element: not an error, and not below the array.
func from_the_end() -> Array:
	var values: Array[float] = []
	values.resize(4)
	for i in range(0, 4):
		values[i - 2] = i + 0.5
	return [values[0], values[1], values[2], values[3]]


# The range does not fit, but the body reads only where it does.
func guarded_by_the_body(count: int) -> int:
	var values: Array[int] = []
	values.resize(count)
	values.fill(5)
	var total := 0
	for i in range(0, 100):
		if i < count:
			total += values[i]
	for i in range(0, 100):
		if i >= values.size():
			break
		total += values[i]
	return total


func going_down() -> Array:
	var values: Array[int] = []
	values.resize(5)
	for i in range(4, -1, -1):
		values[i] = 4 - i
	for i in range(-1, -6, -2):
		values[i] *= 10
	return [values[0], values[1], values[2], values[3], values[4]]


# Adding the step passes the largest int, so the variable goes on from a
# negative one, as the interpreter's does.
func overflowing_step() -> Array:
	var values: Array[int] = []
	values.resize(5)
	var seen := []
	var step := 9223372036854775807
	for i in range(3, 5, step):
		if seen.size() == 3:
			break
		seen.append(i)
		if i >= -5:
			values[i] += 1
	return [seen, values[0], values[1], values[2], values[3], values[4]]


func variable_changed() -> Array:
	var values: Array[int] = []
	values.resize(4)
	for i in range(0, 4):
		i -= 4
		values[i] = i
	return [values[0], values[1], values[2], values[3]]


func offset_changed() -> Array:
	var values: Array[int] = []
	values.resize(4)
	var offset := 0
	for i in range(0, 4):
		values[i + offset] = i + 1
		offset -= 2
	return [values[0], values[1], values[2], values[3]]


func array_grown() -> Array:
	var values: Array[int] = []
	values.append(1)
	for i in range(0, 6):
		values.append(values[i] * 2)
	return [values.size(), values[-1]]


func nested() -> int:
	var cells: Array[int] = []
	cells.resize(12)
	for y in range(0, 3):
		var row := y * 4
		for x in range(0, 4):
			cells[row + x] = cells[y] + x
	var total := 0
	for y in range(0, 3):
		for x in range(0, 4):
			total = total * 3 + cells[y * 4 + x] + cells[y]
	return total


func empty_ranges() -> int:
	var values: Array[int] = []
	var total := 0
	for i in range(0, 0):
		total += values[i]
	for i in range(5, 2):
		total += values[i]
	for i in range(-9223372036854775807 - 1, -9223372036854775807 - 1):
		total += values[i]
	return total


# Each in a function of its own: the error ends it in a debug build. A
# release build goes on, so each prints what it made.
func past_the_end(count: int) -> void:
	var values: Array[int] = []
	values.resize(count)
	var total := 0
	for i in range(0, count + 1):
		values[i] = i
		total += i
	print(total)


func past_the_end_with_offset(count: int) -> void:
	var values: Array[bool] = []
	values.resize(count)
	var total := 0
	for i in range(0, count):
		if values[i + 1]:
			total += 100
		total += i
	print(total)


# The loop's variable on both sides: the index goes up by two a pass.
func doubled_index(count: int) -> void:
	var values: Array[int] = []
	values.resize(10)
	for i in range(0, count):
		values[i + i] = i
	var total := 0
	for i in range(0, count):
		total += values[i + i]
	print("doubled ", total)


func below_zero(count: int) -> void:
	var values: Array[int] = []
	values.resize(count)
	var total := 0
	for i in range(0, count):
		values[i - 3] = 7
		total += i
	print(total)


func array_shrunk() -> void:
	var values: Array[int] = []
	values.resize(8)
	var total := 0
	for i in range(0, 8):
		if i == 2:
			values.resize(3)
		total += 1
		values[i] = total
	print(total)


func array_emptied() -> void:
	var values: Array[int] = []
	values.resize(8)
	var total := 0
	for i in range(0, 2):
		values.clear()
		total += 1
		values[i] = total
	print(total)


func overflowed_index() -> void:
	var values: Array[int] = []
	values.resize(5)
	var passes := 0
	var step := 9223372036854775807
	for i in range(3, 5, step):
		passes += 1
		if passes == 4:
			break
		values[i] = passes
	print(passes)
