# An untyped loop variable over a container held untyped, which compiled
# code writes each element into directly (gdnc::iter_get_into(), as
# OPCODE_ITERATE writes its iterator): the variable changed in the body
# (a String's character, a PackedStringArray's String, a number, a
# Dictionary's key, an Array's element), a String the body made held only
# by the variable when the next element comes, an element the variable
# holds the last reference to when the container drops it, lambdas
# capturing the variable at each element, and every kind of container.
class Box:
	extends RefCounted
	var label := ""

	func _init(text: String):
		label = text


func each(container) -> Array:
	var seen := []
	for x in container:
		seen.append(x)
	return seen


func test():
	var text = "aé🙂"
	var out := []
	for c in text:
		c = c + "!"
		out.append(c)
	var names = PackedStringArray(["one", "", "three"])
	for s in names:
		out.append(s.length())
		s = s.repeat(2) # The next element replaces the only reference to this String.
		out.append(s)
	var numbers = PackedInt32Array([4, 5])
	for n in numbers:
		n *= 10
		out.append(n)
	var keys = { "k": 1, 2: "v" }
	for k in keys:
		out.append(k)
		k = null
	print(out)
	var boxes = [Box.new("first"), Box.new("second")]
	var labels := []
	for b in boxes:
		boxes.clear() # The loop's copy keeps the elements; the variable holds each.
		labels.append(b.label)
		b = Box.new("replaced")
		labels.append(b.label)
	print(labels, " ", boxes.size())
	var lambdas := []
	for w in PackedStringArray(["x", "y"]):
		lambdas.append(func(): return w)
	for v in "pq":
		lambdas.append(func(): return v)
	print(lambdas.map(func(f): return f.call()))
	print(each([1, "two", null]), each({ "a": 1 }), each("hi"), each(3), each(2.5), each(Vector2i(1, 3)))
	print(each(PackedByteArray([7])), each(PackedFloat32Array([0.5])), each(PackedFloat64Array([1.5])), each(PackedInt64Array([9])))
	print(each(PackedVector2Array([Vector2(1, 2)])), each(PackedVector3Array([Vector3(1, 2, 3)])), each(PackedColorArray([Color.RED])), each(PackedVector4Array([Vector4(1, 2, 3, 4)])))
	print(each(PackedStringArray()), each(""), each([]), each({}))
