# An object adder.gd's shown_sum() formats with `%` and asks with `in`,
# eight times each: tools/debugger_check.py sets breakpoints on the lines
# below by number, reached every other time, so keep them where they are.
extends RefCounted

static var formats := 0
static var asks := 0


func _to_string() -> String:
	formats += 1
	if formats % 2 == 1:
		var second := true
	return "shown"


func _get(property: StringName) -> Variant:
	asks += 1
	if asks % 2 == 1:
		var second := property
	return null
