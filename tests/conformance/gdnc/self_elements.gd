# `self.a[i] += self.b[i] * c` of untyped variables: compiled code changes the
# array in place, reading both elements into one temporary, where they hold
# packed arrays; with anything else in them, or shared, as GDScript does.
extends Node


# Gives a value for any name, and replaces its owner's array as it does.
class Asked:
	var owner: Object

	func _get(property):
		if property == &"owner":
			return null
		owner.a = PackedFloat32Array([70, 80, 90])
		return 5


class Parted:
	var owner: Object

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE and owner:
			print("parted")
			owner.a = PackedFloat32Array([-1, -2, -3])


class Holder:
	extends RefCounted
	var a = PackedFloat32Array([1, 2, 3])
	var b = PackedFloat32Array([10, 20, 30])
	var c = 0.5
	var ints: Array[int] = [4, 5, 6]
	var typed := PackedFloat32Array([7, 8, 9])

	func scaled(i) -> void:
		self.a[i] += self.b[i] * self.c

	func squared(i) -> void:
		self.a[i] -= self.b[i] * self.b[i] - self.b[0]

	func by_itself(i) -> void:
		self.a[i] *= self.a[i] + self.a[0]

	func negated(i) -> void:
		self.a[i] += -self.b[i] + self.c

	func from_typed(i) -> void:
		self.a[i] += self.ints[i] * self.typed[i]

	func into_typed(i) -> void:
		self.typed[i] += self.b[i] * self.c

	func compared(i) -> void:
		self.a[i] = "%s" % (self.b[i] == self.c)

	func joined(i) -> void:
		self.a[i] += self.b[i] + self.c

	func loop(n) -> void:
		for i in n:
			self.a[i] += self.b[i] * self.c
			self.b[i] += self.a[i] * self.a[i]

	func every(i) -> void:
		for step in [scaled, squared, by_itself, negated, from_typed, into_typed, compared, joined]:
			var before = a
			step.call(i)
			print(step.get_method(), " ", shown(a), shown(b), typed, " was ", shown(before))

	func shown(value) -> String:
		return "object" if value is Object else str(value)


func test():
	for i in [0, 1, 2, -1]:
		Holder.new().every(i)
	var looped := Holder.new()
	looped.loop(3)
	print(looped.a, looped.b)
	print("--- one array")
	var same := Holder.new()
	same.b = same.a
	same.every(1)
	same.loop(3)
	print(same.a, same.b)
	print("--- other values")
	for held in [[1, 2, 3], {0: 1, 1: 2}, [[1], [2]], ["x", "y"], PackedStringArray(["p", "q"]),
			PackedVector2Array([Vector2(1, 2), Vector2(3, 4)]), PackedInt64Array([1, 2]), "text", Vector3(1, 2, 3), 5, null]:
		for name in ["a", "b", "c"]:
			print("- ", name, " ", held)
			var holder := Holder.new()
			holder.set(name, held)
			holder.every(1)
	print("--- all text")
	var text := Holder.new()
	text.a = PackedStringArray(["a%s", "b%s"])
	text.b = PackedStringArray(["c", "d"])
	text.c = "e"
	text.compared(0)
	text.joined(1)
	print(text.a, text.b)
	print("--- not there")
	for i in [3, -4, "0", 1.0, null]:
		Holder.new().every(i)
	print("--- objects")
	for method in ["scaled", "squared", "joined", "compared"]:
		var holder := Holder.new()
		var asked := Asked.new()
		asked.owner = holder
		holder.b = asked
		var before = holder.a
		holder.call(method, "1")
		print(method, " ", holder.a, before)
		asked.owner = null
		holder = Holder.new()
		var parted := Parted.new()
		parted.owner = holder
		holder.b = [1, parted]
		parted = null
		before = holder.a
		holder.call(method, 1)
		print(method, " ", holder.a, before)
		holder.b = null
		print(method, " ", holder.a, before)
