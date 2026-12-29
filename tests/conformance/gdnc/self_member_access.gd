# `self.x` for the script's own variables: read and written in place, as a
# bare `x` is, only where that does what the lookup by name does
# (gdnc_self_members.cpp).
class Base:
	var inherited := 3
	var bytes := PackedByteArray([1, 2, 3])


class Counted extends Base:
	var count := 0
	var ratio := 1.5
	var place := Vector2(1, 2)
	var any = 7
	var floats := PackedFloat32Array([1, 2, 3, 4])
	var other := PackedFloat32Array([10, 20, 30, 40])
	var names := PackedStringArray(["a", "b"])
	var numbers: Array[int] = [1, 2, 3]
	var table := {"a": 1}
	var loose = PackedInt32Array([5, 6])
	var friend: Counted
	var from_self = self.count + 1
	var doubled := 1:
		set(value):
			print("set doubled ", value)
			doubled = value * 2
		get:
			print("get doubled")
			return doubled

	func _get(property):
		print("_get ", property)
		return null

	func _set(property, _value):
		print("_set ", property)
		return false

	func change() -> int:
		count += 10
		return count

	func swap(index: int) -> int:
		floats = PackedFloat32Array([0, 0, 0, 0])
		return index

	func swap_untyped(index):
		self.floats = PackedFloat32Array([9, 9, 9, 9])
		return index

	func values() -> void:
		self.count = 5
		self.count += 2
		print(self.count, " ", self.count + self.change(), " ", self.change() + self.count)
		self.ratio = self.count
		print(self.ratio, " ", typeof(self.ratio))
		var untyped = 3
		self.ratio = untyped
		print(self.ratio, " ", typeof(self.ratio))
		self.count = self.ratio * 2.5
		print(self.count)
		self.place.x += 4
		self.place *= 2.0
		print(self.place, " ", self.place.y)
		self.any = "text"
		self.any += "!"
		print(self.any)
		self.any = Vector3(1, 2, 3)
		self.any.y = 8
		print(self.any)
		self.inherited -= 1
		print(self.inherited, " ", inherited)

	func arrays() -> void:
		for i in 4:
			self.floats[i] = self.floats[i] * 2.0 + self.other[3 - i]
		print(self.floats)
		self.floats[0] += 1.0
		self.floats[self.count & 1] = -self.floats[1]
		self.floats.append(self.ratio)
		self.floats.resize(self.floats.size() + 1)
		print(self.floats, " ", floats.size())
		self.bytes[1] = 300
		print(self.bytes)
		self.names[0] = "z"
		self.names.push_back(self.names[0])
		print(self.names)
		self.loose[1] = 9
		print(self.loose)
		self.numbers[1] += 5
		self.numbers.append(4)
		print(self.numbers)
		self.table["b"] = self.table["a"] + 1
		self.table.c = 3
		print(self.table)

	# The array is read before the index and value, which replace it: the
	# element goes to the old one.
	func replaced() -> void:
		var kept := self.floats
		self.floats[self.swap(1)] = 5.0
		print(self.floats, " ", kept)
		kept = self.floats
		self.floats[0] = self.swap_untyped(3)
		print(self.floats, " ", kept)
		self.floats[0] = self.floats[1] + self.swap(2)
		print(self.floats)

	func shared() -> void:
		var before := self.floats
		self.floats[1] = 77.0
		print(before == self.floats, " ", before[1])
		self.floats = self.other
		self.floats[2] = 66.0
		print(self.other[2])

	func accessors() -> void:
		self.doubled = 4
		self.doubled += 1
		print(self.doubled)
		print(doubled)

	func objects() -> void:
		self.friend = Counted.new()
		self.friend.count = 12
		self.friend.floats[1] = 13.0
		print(self.friend.count, " ", self.friend.floats, " ", self.count)
		self.friend = null
		print(self.friend)

	func lambdas() -> void:
		var add := func(amount: int) -> int:
			self.count += amount
			self.floats[0] = amount
			return self.count
		print(add.call(3), " ", add.call(4), " ", self.floats[0])

	func recurse(depth: int) -> int:
		self.count = depth
		if depth > 0:
			return self.recurse(depth - 1) + self.count
		return self.count

	# Out of range: the same error as by name.
	func out_of_range() -> void:
		self.floats[99] = 1.0
		print("not reached")

	func out_of_range_read() -> void:
		print(self.floats[-99])


class Freed extends Node:
	var count := 1
	var floats := PackedFloat32Array([1, 2])
	var label = "node"

	# Frees it while a function of it runs, which GDScript refuses in `self.free()`.
	static func release(object: Object) -> void:
		object.free()

	func plain(n: int) -> int:
		for i in n:
			self.count += i
			self.floats[i & 1] = self.count
		return self.count

	func calls() -> void:
		self.name = "Renamed"
		self.count = self.plain(4) + self.count
		self.floats[1] = self.get_child_count()
		self.label += "!"
		print(self.name, " ", self.count, " ", self.floats, " ", self.label)

	func read_after_free() -> void:
		release(self)
		print(self.count)
		print("read")

	func write_after_free() -> void:
		release(self)
		self.count = 2
		print("written")

	func index_after_free() -> void:
		release(self)
		self.floats[0] = 2.0
		print("indexed")


class Waiting extends RefCounted:
	signal resumed
	var count := 1
	var floats := PackedFloat32Array([1, 2])

	func wait() -> int:
		self.count += 1
		var before: int = self.count + await resumed
		self.count += 10
		self.floats[1] = before
		return self.count


func test() -> void:
	var counted := Counted.new()
	print(counted.from_self)
	counted.values()
	counted.arrays()
	counted.replaced()
	counted.shared()
	counted.accessors()
	counted.objects()
	counted.lambdas()
	print(counted.recurse(4))
	counted.out_of_range()
	counted.out_of_range_read()
	var node := Freed.new()
	node.calls()
	print(node.plain(5))
	node.free()
	var waiting := Waiting.new()
	run_waiting(waiting)
	waiting.resumed.emit(100)
	print(waiting.count, " ", waiting.floats)
	# Debug builds refuse to free an object that a call is running on;
	# Godot's release interpreter frees it, and crashes.
	if OS.is_debug_build():
		Freed.new().read_after_free()
		Freed.new().write_after_free()
		Freed.new().index_after_free()


func run_waiting(waiting: Waiting) -> void:
	print(await waiting.wait())
