# Lambdas made and called (gdnc_callable.cpp): captured values copied and
# released with the lambda, more captures than the call keeps on the stack,
# a lambda using `self` on a Node called while its owner lives and refused
# once it is freed, and validity of lambdas without `self` and of static
# functions, which belong to their script.
class Tracked:
	var label := ""

	func _init(p_label: String) -> void:
		label = p_label

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", label)


class Owner extends Node:
	var bonus := 3

	func make() -> Callable:
		return func(x: int) -> int: return x + bonus


static func twice(x: int) -> int:
	return x * 2


func test():
	var tracked := Tracked.new("captured")
	var reads := func(): return tracked.label
	tracked = null
	print(reads.call())
	reads = func(): return 0
	print("replaced")
	var a := 1
	var b := 2
	var c := 3
	var d := 4
	var e := 5
	var f := 6
	var g := 7
	var h := 8
	var i := 9
	var wide := func(x: int) -> int: return a + b + c + d + e + f + g + h + i + x
	print(wide.call(10), " ", wide.get_argument_count())
	var node_owner := Owner.new()
	var add_bonus := node_owner.make()
	print(add_bonus.call(4), " ", add_bonus.is_valid())
	node_owner.free()
	print(add_bonus.is_valid())
	var t = twice
	print(t.is_valid(), " ", (func(): pass).is_valid(), " ", t.call(4))
	print("end")
