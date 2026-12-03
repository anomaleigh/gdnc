# Uses one of each GDScript feature listed in tools/spike2_check.py
# (FEATURE_OPS), so that the recorder's IR covers more than Spike 1 needs.
# The code only needs to compile; it is never run.
extends "res://features_base.gd"

signal finished(value: int)

# A static variable with an initialiser makes the compiler generate a
# static initializer function.
static var instances := 0

# A property with a setter and a getter.
var health: int = 10:
	set(value):
		health = clampi(value, 0, 100)
	get:
		return health


# super(): calls features_base.gd's describe().
func describe() -> String:
	return super() + " (features)"


func run() -> void:
	# Typed collections.
	var numbers: Array[int] = [1, 2, 3]
	var scores: Dictionary[String, int] = { "a": 1 }
	var total := scores["a"]

	# for over a range, and over a typed array.
	for i in range(3):
		total += i
	for n in numbers:
		total += n

	# while with continue and break.
	var k := 0
	while true:
		k += 1
		if k < 2:
			continue
		if k > 4:
			break

	# A lambda.
	var doubler := func(x: int) -> int: return x * 2
	total = doubler.call(total)

	# is, and, or, as.
	var node: Node = self
	if node is Node2D and total > 0 or k == 0:
		var as_2d := node as Node2D
		as_2d.position = Vector2.ZERO

	# Ternary, and match.
	var size := "big" if total > 10 else "small"
	match size:
		"big":
			total += 1
		_:
			total -= 1

	# await on a signal, and on a coroutine of an untyped object.
	await finished
	var other = self
	await other.run()

	instances += 1
	finished.emit(total)
