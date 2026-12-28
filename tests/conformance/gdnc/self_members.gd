# A variable of the script written through `self.`: GDScript looks it up by
# name on the object, so its setter runs, its value is converted, and an
# object freed, or given another script, is an error. What the statement
# reads through `self.` first, it reads before the value's code runs.
extends Node

class Told:
	var name: String

	func _init(what: String) -> void:
		name = what

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)


class Base:
	extends RefCounted
	var inherited := 1
	var kept: Told


class Child:
	extends Base
	var own := 2.0

	func write() -> void:
		self.inherited += 4
		self.own = self.inherited
		self.own *= 3
		self.kept = Told.new("first")
		self.kept = Told.new("second")
		self.kept.name = "renamed"
		self.kept = null
		print(inherited, " ", own, " ", kept)


class Holder:
	extends Node
	var number := 1
	var list: Array[int] = [1, 2]
	var floats := PackedFloat32Array([1, 2, 3])

	func leave() -> void:
		self.number = 5
		var me: Object = self
		me.free()
		self.number = 6
		print("not reached if it went")

	func loop_until_gone(times: int) -> void:
		for i in times:
			self.number += 1
			self.list[0] = i
			print("still ", self.number)
			if i == 1:
				script_gone()
				return

	func script_gone() -> void:
		number = 9
		print("going")


enum State { IDLE, RUN }

var buffer := PackedFloat32Array([1, 2, 3, 4])
var bytes := PackedByteArray([250, 3])
var words := PackedStringArray(["a", "b"])
var points := PackedVector2Array([Vector2(1, 2), Vector2(3, 4)])
var place := Vector2(1, 2)
var turn := Transform2D()
var tint := Color(0.1, 0.2, 0.3)
var text := "abc"
var short := &"name"
var total := 0
var speed := 1.5
var flag := false
var state := State.IDLE
var any = 1
var list = [1, 2, 3]
var numbers: Array[int] = [1, 2, 3]
var map := {"a": 1}
var typed_map: Dictionary[String, int] = {"a": 1}
var node: Node
var told
static var shared := 1

var guarded := 1:
	set(value):
		print("set ", value)
		guarded = value * 2
	get:
		print("get")
		return guarded + 1


func test():
	loops(4)
	halves(2)
	print(buffer, bytes, words, points)
	fields()
	scalars()
	untyped()
	containers()
	accessors()
	order()
	release_order()
	branches(3)
	nested()
	lambdas()
	Child.new().write()
	wrong_types()
	past_the_end()
	print("after ", total, " ", buffer)
	with_calls(3)
	statics()
	print(defaults())
	coroutine()
	go_on.emit()
	go_on.emit()
	gone()
	other_script()


signal go_on


func loops(n: int) -> void:
	for i in n:
		self.buffer[i] = self.buffer[i] * 0.5
		self.buffer[i] += i
		self.total += i
		self.speed = self.speed * 0.5 + self.buffer[i]
	print(self.buffer, self.total, " ", self.speed)


func halves(n: int) -> void:
	var i := 0
	while i < n:
		self.bytes[i] += 10
		self.words[i] += "!"
		self.points[i].x += 1.0
		self.points[i] *= 2.0
		i += 1


func fields() -> void:
	self.place.x = self.place.y + 1.0
	self.place.x += 1
	self.place *= 2.0
	self.turn.origin.x = 4
	self.turn.origin += self.place
	self.tint.r += 0.5
	self.text[1] = "x"
	self.text += "d"
	self.short = "other"
	print(place, turn, tint, text, short, typeof(short))


func scalars() -> void:
	self.total = 7.9
	self.speed = 3
	self.speed /= 2
	self.total *= 1.5
	self.flag = 2
	self.state = State.RUN
	self.state = 1
	print(total, " ", speed, " ", flag, " ", state, " ", typeof(total), typeof(speed), typeof(flag))
	total = 0


func untyped() -> void:
	self.any += 1
	self.any = str(self.any) + "s"
	self.any = [self.any]
	self.any[0] += "t"
	self.any.append(self.any.size())
	print(any)
	self.any = null
	self.total = 3
	print(any, total)


func containers() -> void:
	self.list[0] = "s"
	self.list[1] += 5
	self.numbers[2] = 9
	self.numbers[0] += self.numbers[2]
	self.numbers = [4, 5]
	self.map.b = 2
	self.map["a"] += 3
	self.typed_map["c"] = 4
	self.typed_map.a -= 1
	print(list, numbers, map, typed_map)
	var other := self.numbers
	self.numbers += [6]
	print(other, numbers)


func accessors() -> void:
	self.guarded = 4
	self.guarded += 1
	print(guarded)


func double() -> int:
	total = 50
	buffer[0] = 7
	return total * 2


func replace() -> float:
	buffer = PackedFloat32Array([9, 8, 7, 6])
	return 0.25


# The left side is read before the call on the right changes it.
func order() -> void:
	self.total = 5
	self.total += double()
	print(total)
	self.total = 5
	self.total = self.total + double()
	print(total)
	var before := self.buffer
	self.buffer[1] = replace()
	print(buffer, before)
	self.place.x = moved()
	print(place)


func moved() -> float:
	place = Vector2(-1, -2)
	return 3.0


func release_order() -> void:
	self.told = Told.new("one")
	self.told = [Told.new("two"), Told.new("three")]
	self.told[0] = Told.new("four")
	print("held")
	self.told = 1
	print("dropped")


func branches(n: int) -> void:
	for i in n:
		if i == 1:
			self.total = i
			continue
		self.total += 10 if self.flag and i > 0 else self.total
		self.buffer[i if self.flag else 0] = self.total if i > 1 else -1
	print(total, buffer)


func nested() -> void:
	self.node = Node2D.new()
	self.node.position.x = 4
	self.node.position += Vector2.ONE
	self["total"] = 11
	print(self.node.position, self["total"])
	self.node.free()
	self.node = null


func lambdas() -> void:
	var add := func(by: int) -> void:
		self.total += by
		for i in 2:
			self.buffer[i] = by
	add.call(3)
	print(total, buffer)


func wrong_types() -> void:
	set_wrong([1])
	set_wrong("7")
	set_wrong(null)
	print(total)


func set_wrong(value) -> void:
	self.total = value
	print("went on with ", typeof(value))


func past_the_end() -> void:
	self.total = 1
	self.buffer[9] = 1.0
	self.total = 2


func with_calls(n: int) -> void:
	for i in n:
		self.total += 1
		add_one()
		self.buffer[i] += 1.0
		self.place.y += i
	print(total, buffer, place)


func add_one() -> void:
	self.total += 1


func statics() -> void:
	self.shared = 6
	self.shared += 1
	print(shared)


func defaults(value = self.total, more := self.speed) -> Array:
	self.speed = 0
	return [value, more, speed]


func coroutine() -> void:
	self.total = 20
	self.total += await later()
	self.total += 1
	print("resumed ", total)
	await go_on
	self.buffer[0] = 77
	print(buffer)


func later() -> int:
	await go_on
	total = 100
	return 3


func gone() -> void:
	var holder := Holder.new()
	holder.loop_until_gone(3)
	holder.leave()
	print("left ", is_instance_valid(holder))


# The running function's object gets another script: `self.` finds that one's.
class Swapped:
	extends RefCounted
	var number := 1

	func swap(to) -> void:
		self.number = 2
		print(self.get("number"))
		set_script(to)
		self.number = 3
		print("not reached with no script")

	func swap_then_help(to) -> void:
		set_script(to)
		help()
		print("helped")

	func swap_named_then_help(to) -> void:
		self.script = to
		self.help()
		print("helped")

	func set_then_help(to) -> void:
		set("script", to)
		help()
		print("helped")

	func help() -> void:
		self.number = 4
		self.number += 1
		print("helping ", self.number)


class Other:
	extends RefCounted
	var before := 0
	var number := 100


class Helper:
	extends RefCounted
	var number := 30

	func help() -> void:
		print("the new script's ", number)


func other_script() -> void:
	var one := Swapped.new()
	one.swap(null)
	print(one.get("number"))
	var two := Swapped.new()
	two.swap(Other)
	print(two.get("number"), " ", two.get("before"))
	var three := Swapped.new()
	three.swap_then_help(null)
	print(three.get("number"))
	var four := Swapped.new()
	four.swap_then_help(Other)
	print(four.get("number"), " ", four.get("before"))
	var five := Swapped.new()
	five.swap_named_then_help(Helper)
	print(five.get("number"))
	var six := Swapped.new()
	six.set_then_help(Helper)
	print(six.get("number"))
