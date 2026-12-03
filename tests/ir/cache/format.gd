# Exercises IR text-format edge cases: a string constant containing a newline
# and brackets, an inner class (its own section, its own types), and an
# object-valued constant.
extends RefCounted


class Inner:
	var v := 1.5

	func get_v() -> float:
		return v


const KIND := Inner


func text() -> String:
	return "line1\nline2 [x] ok"


func make() -> Inner:
	return KIND.new()


func get_v() -> int:
	return 2


func line_breaks() -> String:
	return "a\r\nb c"
