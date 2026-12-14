# An engine property holding a StringName (`name`), read into each kind of
# target: an untyped and a typed local, a member, an array element, a
# temporary compared and passed; on another node and on `self`. The value
# read is the node's own, and the node keeps it.
extends Node

var held = &""
var held_typed: StringName


func test():
	var child := Node.new()
	child.name = &"Score"
	var untyped = child.name
	var typed: StringName = child.name
	held = child.name
	held_typed = child.name
	var list := [child.name]
	print(untyped, " ", typed, " ", held, " ", held_typed, " ", list[0])
	print(type_string(typeof(untyped)), " ", child.name == &"Score", " ", str(child.name))
	# Read again in a loop into the same temporary.
	var count := 0
	for i in 3:
		if child.name == &"Score":
			count += 1
	child.name = &"Other"
	print(count, " ", untyped, " ", child.name)
	name = &"Runner"
	var own = name
	print(own, " ", name == &"Runner")
	child.free()
