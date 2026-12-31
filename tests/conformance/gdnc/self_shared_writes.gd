# Writes to elements through `self.` one after another, untyped, which change
# the array in place where the temporaries hold only plain values: after an
# `if` not taken, whose condition stays in its temporary, after containers
# that change between packed and not, hold the last reference to an object
# whose end changes them, are reached through accessors, and fail in between.
extends RefCounted

var numbers = PackedFloat32Array([1, 2, 3, 4])
var others = PackedInt32Array([5, 6, 7, 8])
var things = []
var table = {}
var place = Vector3(1, 2, 3)
var log = []
var watched = PackedInt32Array([1, 2, 3]):
	get:
		log.append("get")
		return watched
	set(value):
		log.append("set")
		watched = value


# Its end changes the containers of the object it was made for.
class Ender:
	var owner_ref
	var label

	func _init(owner, p_label):
		owner_ref = weakref(owner)
		label = p_label

	func _notification(what):
		if what == NOTIFICATION_PREDELETE:
			var owner = owner_ref.get_ref()
			if owner != null:
				owner.log.append(label)
				owner.numbers = PackedFloat32Array([label, label, label, label])


func in_a_row(n):
	for i in range(n):
		self.numbers[i + 0] = i
		self.others[i + 0] = self.numbers[i + 0]
		self.numbers[i + 1] += self.others[i + 0] * 0.5
		self.others[i + 1] = -self.others[i + 0]
		self.numbers[i + 0] = self.numbers[i + 1] + self.others[i + 1]


func after_conditions(limit):
	for i in range(4):
		var x = self.numbers[i] * 2
		if x > limit:
			x = limit
		elif x < -limit:
			x = -limit
		self.numbers[i] = x
		if self.others[i] == limit or x == limit:
			self.others[i] = -self.others[i]
		self.others[i] += 1
		if "text" + str(i) == "text2":
			self.numbers[0] = i
		self.numbers[i] -= self.others[i]
		if []:
			print("never")
		self.others[i] = self.numbers[i]
		if self.things and self.things[0] is Ender:
			self.things[0] = null # Ends it.
		self.numbers[3 - i] = self.others[i]


# A loop that counts in an untyped packed array, after an `if` not taken.
func counting(limit: int, cutoff) -> int:
	var values = PackedInt32Array([1, 9, 3, 8, 5, 7])
	var total := 0
	for r in range(4):
		var level = r
		if level > cutoff:
			total += 100
		for i in range(6):
			if values[i] > limit:
				total += 1
		values[r] = r * 5
	return total


func changing_kind():
	for i in range(6):
		self.numbers[0] = i
		self.things[0] = self.numbers[0]
		self.numbers[1] = self.things[0]
		if i == 1:
			self.numbers = [1, "two", self.things]
		elif i == 3:
			self.numbers = PackedStringArray(["a", "b"])
			self.numbers[1] = "c"
			self.numbers = PackedFloat32Array([9, 9])
		self.numbers[1] = i * 2
		self.table["k"] = self.numbers[1]
		self.table[i] = self.numbers
		print(self.numbers, " ", self.things.size(), " ", self.table["k"])


func with_ends():
	for i in range(3):
		self.things[0] = Ender.new(self, 10 + i)
		self.numbers[0] = 1
		self.things[0] = Ender.new(self, 20 + i) # Ends the one before.
		self.numbers[1] = 2
		self.things[0] = self.numbers[1]
		self.numbers[2] = self.things[0]
		self.table["e"] = [Ender.new(self, 30 + i)]
		self.table["e"][0] = self.numbers[0]
		self.numbers[3] = self.table["e"][0]
		print(self.numbers, " ", self.log)


func nested():
	var held = [[PackedInt32Array([1, 2])], {"v": Vector2(1, 2)}]
	self.things = held
	for i in range(2):
		self.things[0][0][1] = i + 5
		self.numbers[0] = self.things[0][0][1]
		self.things[1]["v"].x = i + 7
		self.numbers[1] = self.things[1]["v"].x
		self.place.x += self.numbers[1]
		self.things[1].v.y = self.place.x
		self.numbers[2] = self.place.x if i == 0 else self.things[1].v.y
	print(held, " ", self.numbers, " ", self.place)


func accessors():
	for i in range(2):
		self.watched[i] = i + 10
		self.numbers[i] = self.watched[i]
		self.watched[i + 1] += self.numbers[i]
	print(self.watched, " ", self.numbers, " ", self.log)


func copies():
	var before = self.numbers
	self.numbers[0] = 100
	self.others[0] = 100
	var after = self.numbers
	self.numbers[1] = 200
	print(before, " ", after, " ", self.numbers, " ", self.others)


func out_of_range():
	self.numbers[0] = 3
	self.others[0] = self.numbers[0]
	self.numbers[40] = self.others[0]
	print("not reached in debug")


func wrong_key(key):
	self.others[1] = 4
	self.others[key] = self.others[1]
	print("not reached in debug")


func test():
	in_a_row(3)
	print(numbers, " ", others)
	after_conditions(5)
	print(numbers, " ", others)
	things = [Ender.new(self, 50)]
	after_conditions(3.5)
	print(numbers, " ", others, " ", log)
	print(counting(4, 10), " ", counting(4, 1), " ", counting(4, "a"))
	things = [0]
	changing_kind()
	numbers = PackedFloat32Array([1, 2, 3, 4])
	with_ends()
	log.clear()
	nested()
	accessors()
	log.clear()
	numbers = PackedFloat32Array([1, 2, 3, 4])
	copies()
	out_of_range()
	wrong_key("one")
	print(numbers, " ", others)
