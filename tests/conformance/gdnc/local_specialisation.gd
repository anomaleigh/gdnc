# Array element types can suggest a class but must never bypass a guard.
class Unit:
	var hp := 3
	var doubled: int:
		get:
			return hp * 2


class Elite extends Unit:
	pass


func members(other):
	var units: Array[Unit] = [Unit.new(), Elite.new()]
	for i in 2:
		var unit = units[i]
		unit.hp = 4 + i
		print(unit.hp, " ", unit.doubled)
		unit = other
		print(unit.hp)


# Range iterators reuse the slots of untyped locals. The same code
# with an alias, or another element type, must keep dynamic iteration.
func integers(limit):
	var values = []
	for i in range(1, 5):
		values.append(i)
	var low = 0
	var marks = PackedByteArray()
	marks.resize(12)
	while low < limit:
		var high = low + 3
		for step in values:
			var j = low
			while j <= high:
				marks[j - low] = step
				j += step
		for i in range(low, high + 1):
			print(marks[i - low])
		low += 4


func mixed_elements():
	var mixed = []
	mixed.append(2)
	var alias = mixed
	alias.append(0.5)
	for item in mixed:
		print(item * 3, " ", typeof(item))
	var changed = PackedByteArray()
	changed = {}
	for k in range(3):
		changed[k] = k + 9
	print(changed)


func mark(i: int) -> int:
	print("mark ", i)
	return i


func literals():
	for i in 3:
		var values: Array[int] = [mark(i), 1, i + 2]
		values[-1] = values[0] + values[1]
		print(values[2], " ", values.size())
		values = [5, 6]
		print(values[-1])
	var flags: Array[bool] = [true, false]
	var fractions: Array[float] = [1.25, 0.5]
	print(flags[0], " ", fractions[1])
	var shared: Array[int] = [1, 2]
	var copy := shared
	copy[0] = 8
	print(shared[0])


func test():
	compare("héllo")
	compare("other")
	compare(&"héllo")
	compare(null)
	members({"hp": "other"})
	integers(12)
	mixed_elements()
	literals()


func compare(value):
	print(value == "héllo", " ", value != "héllo")
