# `for` over values that take the engine's iteration (iter_init, iter_next,
# iter_get), whose container and counter compiled code keeps over
# gdnc::LocalVariant: a Dictionary, a String, packed arrays, an untyped
# variable holding each kind, a float, a Vector2i range, an object with
# _iter_init(), nested loops with break and continue, a container changed
# in the loop, and the container's last reference dropped inside it.
class Countdown:
	var start := 0
	var current := 0

	func _init(from: int):
		start = from

	func _iter_init(_arg):
		current = start
		return current > 0

	func _iter_next(_arg):
		current -= 1
		return current > 0

	func _iter_get(_arg):
		return current


func test():
	var out := []
	var scores := { "a": 1, "b": 2 }
	for key in scores:
		out.append(key)
	for c in "hey":
		out.append(c)
	for n in PackedInt32Array([4, 5]):
		out.append(n)
	for v in PackedVector2Array([Vector2(1, 2)]):
		out.append(v)
	var anything = { 3: 4 }
	for k in anything:
		out.append(k)
	anything = "xy"
	for c in anything:
		out.append(c)
	anything = 2.5
	for f in anything:
		out.append(f)
	anything = Vector2i(1, 3)
	for i in anything:
		out.append(i)
	for x in Countdown.new(3):
		out.append(x)
	print(out)

	var pairs := []
	for i in "abc":
		if i == "b":
			continue
		for j in { "p": 0, "q": 0, "r": 0 }:
			if j == "r":
				break
			pairs.append(i + j)
	print(pairs)

	var grow := { 1: 0 }
	var seen := 0
	for key in grow:
		seen += 1
	grow[2] = 0
	print(seen, " ", grow)

	var holder = [Countdown.new(2)]
	var counted := []
	for x in holder[0]:
		holder.clear()
		counted.append(x)
	print(counted, " ", holder)
