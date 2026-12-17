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


# tools/debugger_check.py stops on the plain line `sum += last` (no call:
# the snapshot is taken only there) on the loop's second pass; a count of 4
# fails the division, a runtime error whose stop shows the locals too.
# `seen` is held natively (gdnc::NativeArray), shown as an Array; untyped
# `total` is compiled as an int, shown as null until it is written.
func plain_sum(count: int) -> int:
	var sum := 0
	var last := 0; var seen: Array[int] = []
	for i in count:
		last = i * 2; seen.append(last)
		sum += last
	if count == 4:
		last = sum / (count - 4)
	var total = sum; return total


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


# `"%s" % shown` runs shown.gd's _to_string(), and `"size" in shown` its
# _get(): tools/debugger_check.py stops in each on the odd passes, each
# after a pass the debugger did not stop in (so the lines have run since
# the last stop, and the poll every 64 lines falls elsewhere on some), and
# reads this function's locals, which must show `sum`, set on the plain
# line before, and `has` null on the first pass, before its declaration.
func shown_sum(count: int) -> int:
	var sum := 0
	var shown: RefCounted = load("res://shown.gd").new()
	for i in 8:
		sum += count
		var text := "%s" % shown
		sum += i
		var has := "size" in shown
		sum += text.length() + int(has)
	return sum


# What the debugger lists follows the scopes: tools/debugger_check.py stops
# in the `match` on the loop's second pass, then in the second loop, where
# `ended` is another variable than the first block's and `other` another
# than the pattern's, then on the last line. No code uses `unused`.
func scoped_sum(count: int) -> int:
	var sum := 0
	@warning_ignore("unused_variable")
	var unused
	if count > 0:
		var ended := "%d" % count
		sum += ended.length()
	for i in count:
		match i:
			0:
				var first := Vector2(i, 1)
				sum += int(first.y)
			var other:
				sum += other
	var ended := sum * 2
	for j in 2:
		var other := float(j)
		sum += int(other)
	return sum + ended
