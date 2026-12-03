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
