# The base of main.gd: tools/debugger_check.py stops in add_up(), a base
# class function running for a main.gd object, so the debugger shows that
# object's members (main.gd's and these, the group entry among them) and
# inspects its constants per class. It sets breakpoints on the lines below
# by number, so keep them where they are.
extends Node

const STEP := 1
@export_group("Counts")
@export var limit := 30
var calls := 0


func add_up(count: int) -> int:
	calls += STEP
	var sum := 0
	for i in count:
		sum += square(i)
	return sum


static func square(value: int) -> int:
	return value * value


# tools/debugger_check.py sets a breakpoint on the plain line `sum += last`
# (no call: compiled code takes the locals snapshot only when it stops
# there) and reads it on the loop's second pass. With a count of 4 the
# division below fails, a runtime error on another plain line whose stop
# shows the locals too.
func plain_sum(count: int) -> int:
	var sum := 0
	var last := 0
	for i in count:
		last = i * 2
		sum += last
	if count == 4:
		last = sum / (count - 4)
	return sum


# Writing over `held` frees the object and runs held.gd's code:
# tools/debugger_check.py stops there on the loop's second pass (when the
# lines have run before) and reads this function's locals, which must show
# `sum`, set on the plain line before.
func release_sum(count: int) -> int:
	var sum := 0
	for i in 3:
		var held: RefCounted = load("res://held.gd").new()
		sum += count
		held = null
		sum += 1
	return sum
