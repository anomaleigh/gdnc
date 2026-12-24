# Inner classes: members, _init arguments, methods, statics with
# _static_init (outer first, then inner classes in declaration order),
# nesting reached through `Outer.Inner.Deeper`, inner types for locals,
# parameters, typed arrays, `is`/`as`, an inner Node, and inner classes of a
# class_name script ("InnerHelper::Point": its name in inst_to_dict() and
# in errors, which name its script).
static var outer_ready := false


static func _static_init():
	print("outer _static_init")
	outer_ready = true


class Counter:
	static var made := 0
	var count := 0

	static func _static_init():
		print("Counter _static_init, outer ready: ", outer_ready_value())

	static func outer_ready_value() -> bool:
		return true

	func _init(start := 0):
		count = start
		made += 1

	func bump(by: int = 1) -> int:
		count += by
		return count

	class Deeper:
		var label := "deeper"

		func describe() -> String:
			return "I am " + label


class Second:
	static func _static_init():
		print("Second _static_init")


class Leaf extends Node:
	var tag := "leaf"

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("Leaf freed: ", tag)


func total(counters: Array[Counter]) -> int:
	var sum := 0
	for counter in counters:
		sum += counter.count
	return sum


func take(counter: Counter) -> int:
	return counter.bump(10)


func as_point(value) -> Variant:
	var point: InnerHelper.Point = value # Runtime error: names the expected script.
	return point == value


func as_counter(value) -> Variant:
	var counter: Counter = value # Runtime error: names the value's script.
	return counter == value


func call_missing(value) -> void:
	value.missing() # Runtime error: names the value's class and script.


func test():
	var c := Counter.new(5)
	print(c.bump(), " ", c.bump(2), " ", Counter.made, " ", c is Counter, " ", c is Object)
	var d := Counter.Deeper.new()
	print(d.describe())
	var typed: Array[Counter] = [c, Counter.new(1)]
	print(total(typed), " ", take(c), " ", Counter.made)
	var other = Counter.Deeper.new()
	print(other is Counter.Deeper, " ", other is Counter, " ", other as Counter == null)
	var leaf := Leaf.new()
	leaf.tag = "first"
	leaf.free()
	var point := InnerHelper.Point.new(3, 4)
	print(point.length_squared(), " ", InnerHelper.origin().length_squared(), " ", point is InnerHelper.Point)
	print(inst_to_dict(point))
	print(as_point(RefCounted.new()), " ", as_counter(point))
	call_missing(point)
	print(outer_ready)
	var wrong = Counter.Deeper.new()
	take(wrong) # Runtime error: wrong inner class.
