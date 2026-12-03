# Untyped values written in place (gdnc::assign, clear, evaluate, get_keyed
# in bridge/src/gdnc_runtime.h): switching between plain values and
# reference-counted ones, a variable that is also an operand or the base,
# and failed operations that must leave their target unchanged.
var member = 1


func test():
	var v = 1
	v = v + 1
	print(v)
	v = "text"
	v = v + "!"
	print(v)
	v = [1, 2]
	var w = v
	v = 3
	w.append(3)
	print(v, " ", w)
	v = Vector2(1, 2)
	v = v * 2
	print(v)
	v = 4
	v = v + "s" # Runtime error: the function stops, as interpreted.
	print("not reached")


func test_keyed():
	var d = {1: 2, 2: "two"}
	var k = 1
	k = d[k]
	print(k)
	k = d[k]
	print(k)
	var x = 5
	x = d[x] # Runtime error.


func test_member():
	member = member + {} # Runtime error: member keeps its value.


func _init():
	test_keyed()
	test_member()
	print(member)
