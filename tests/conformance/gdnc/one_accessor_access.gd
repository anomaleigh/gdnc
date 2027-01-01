# Variables with only a setter, or only a getter, used through a value of the
# script's type: GDScriptInstance::get() runs a getter and set() a setter,
# and otherwise each uses the variable itself.
class Unit:
	signal changed(value)
	var log: Array = []
	var state: int = 0:
		set(value):
			log.append("set %d" % value)
			state = value
			changed.emit(value)
	var label: String = "none":
		set(value):
			label = value.to_upper()
	var place := Vector2(1, 2):
		set(value):
			place = value * 2.0
	var loose = "untyped":
		set(value):
			loose = value
	var next: Unit = null:
		set(value):
			next = value
	var seen: int = 5:
		get:
			log.append("get")
			return seen + 100
	var both: int = 1:
		set(value):
			both = value * 10
		get:
			return both + 1
	var named: int = 3: set = set_named
	var tags: Array[int] = [1]:
		set(value):
			tags = value

	func set_named(value: int) -> void:
		named = value + 1

	func own_seen() -> int:
		return seen


class Elite extends Unit:
	var rank := 1


# Its _get() and _set() are asked only for names no variable has.
class Hooked extends Unit:
	func _get(property: StringName) -> Variant:
		print("_get ", property)
		return null

	func _set(property: StringName, _value: Variant) -> bool:
		print("_set ", property)
		return false


class Replacement:
	var state: int = 77
	var seen: int = 78


var held: Unit = null


func replace_held(_value: int) -> void:
	held = Unit.new()
	held.state = 1000


func use(unit: Unit) -> void:
	unit.state = 4
	unit.state += 3
	unit.label = "abc"
	unit.place = Vector2(3, 4)
	unit.place.x = 10.0
	unit.loose = [1, 2]
	unit.loose.append(3)
	unit.named = 6
	unit.tags.append(2)
	unit.tags = [5, 6]
	print(unit.state, " ", unit.label, " ", unit.place, " ", unit.place.y, " ", unit.loose, " ", unit.named, " ", unit.tags)
	unit.seen = 8
	unit.seen += 1
	print(unit.seen, " ", unit.own_seen())
	unit.both = 2
	unit.both += 1
	print(unit.both)
	var number: Variant = 9.7
	unit.state = number
	unit.seen = number
	print(unit.state, " ", unit.seen)
	print(unit.log)


func test() -> void:
	use(Unit.new())
	use(Elite.new())
	use(Hooked.new())

	# A chain of reads, and the end of it null.
	var first: Unit = Unit.new()
	first.next = Unit.new()
	first.next.state = 12
	first.next.label = "deep"
	print(first.next.state + first.next.label.length(), " ", first.next.next)

	# A setter that writes another variable while the line reads it.
	var watched: Unit = Unit.new()
	watched.changed.connect(func(value: int) -> void: watched.label = str(value))
	watched.state = 31
	print(watched.label, " ", watched.state)
	watched.changed.disconnect(watched.changed.get_connections()[0].callable)

	# A setter whose signal replaces, and frees, the object being used.
	held = Unit.new()
	held.changed.connect(replace_held)
	held.state = 2
	print(held.state)
	held.changed.connect(replace_held)
	var before: int = held.state
	held.state += 1
	print(before, " ", held.state, " ", held.label)

	# In a loop, with sets between the reads.
	var units: Array[Unit] = [Unit.new(), Elite.new(), Unit.new()]
	var sum := 0
	for i in 30:
		for unit: Unit in units:
			unit.state = i
			sum += unit.state
			unit.seen = sum
	print(sum, " ", units[1].seen)

	# Another script since it was stored.
	var swapped: Unit = Unit.new()
	swapped.set_script(Replacement)
	print(swapped.state, " ", swapped.seen)
