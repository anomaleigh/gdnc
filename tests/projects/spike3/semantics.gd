# Semantics fixture: each line checks one way generated C++ could differ from
# the interpreter. tools/spike3_check.py compares the compiled export's output
# with expected_output.txt, which is the interpreter's output.
extends Node

var big: int = 9223372036854775807
var missing  # null: calls on it are runtime errors
var text = "text"  # untyped, so the conversion in _convert_bad() is checked at runtime
var one = 1  # untyped int, returned from a function typed float


func _ready() -> void:
	print("wrap ", big + 1)  # int wraps: -9223372036854775808
	print("mul ", big * 2)  # -2
	print("str q\"b\\n*/ é")  # quotes, backslash, comment end, non-ASCII
	_call_missing()
	print("after call error")
	_convert_bad()
	print("after conversion error")
	_more()
	if big > 0:
		print("positive")
	else:
		print("negative")
	get_tree().quit()


func _call_missing() -> void:
	missing.add(1)  # Runtime error here; the rest of this function is skipped.
	print("not reached")


func _convert_bad() -> void:
	var n: int = text  # Runtime error here.
	print("not reached ", n)


# Typed conversions and calls on self, each of which must follow the interpreter.
func _more() -> void:
	print("ratio ", ratio())  # return converts int to float: 1.0
	var any_value = ratio()
	print("ratio untyped ", any_value)
	print("Hi " + broken_name())  # error inside; returns "" (typed empty), not null
	greet(&"bob")  # String parameter receives a StringName: converted
	var sn := &"abc"
	var s: String = sn
	print("assign ", typeof(s))  # 4 (String), not 21 (StringName)
	set("big", "text")  # converted by int's constructor, as set() does: 0
	print("set ", big)
	name = "Renamed"  # a native property set on self
	print("name ", name)


func ratio() -> float:
	return one


func broken_name() -> String:
	missing.add(1)  # Runtime error here.
	return "x"


func greet(who: String) -> void:
	print("greet ", typeof(who))
