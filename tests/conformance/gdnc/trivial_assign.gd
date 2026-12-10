# Values a Variant holds in place (Vector2 to Vector4i, Rect2, Rect2i,
# Plane, Quaternion, Color, RID) written into untyped variables, array
# elements and dictionary values from typed values (gdnc::assign()): over
# nil, an int, a String, an Array and a reference-counted object (whose
# last reference goes, so it is freed), and over each other; and those held
# behind a pointer (Transform2D, AABB, Basis, Transform3D, Projection),
# copied into a variable already holding one, which a copy shares no
# storage with.
class Tracked extends RefCounted:
	var label := ""

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", label)


func test():
	var a := Vector2(1.5, -2.0)
	var b := Vector2i(3, 4)
	var c := Rect2(1.0, 2.0, 3.0, 4.0)
	var d := Rect2i(1, 2, 3, 4)
	var e := Vector3(1.0, 2.0, 3.0)
	var f := Vector3i(1, 2, 3)
	var g := Vector4(1.0, 2.0, 3.0, 4.0)
	var h := Vector4i(1, 2, 3, 4)
	var p := Plane(Vector3(0.0, 1.0, 0.0), 2.0)
	var q := Quaternion(0.0, 0.0, 0.0, 1.0)
	var k := Color(0.25, 0.5, 0.75)
	var rid := RID()
	var previous = [null, 7, "text", [1, 2], Tracked.new()]
	previous[4].label = "tracked"
	var values = []
	for start in previous.size():
		var slot = previous[start]
		previous[start] = null
		slot = a
		values.append(slot)
		slot = b
		values.append(slot)
		slot = c
		values.append(slot)
		slot = d
		values.append(slot)
		slot = e
		values.append(slot)
		slot = f
		values.append(slot)
		slot = g
		values.append(slot)
		slot = h
		values.append(slot)
		slot = p
		values.append(slot)
		slot = q
		values.append(slot)
		slot = k
		values.append(slot)
		slot = rid
		values.append(slot)
		print(start, " ", typeof(slot), " ", values.size())
	print(values.slice(0, 12))
	var types = []
	for value in values:
		types.append(typeof(value))
	print(types.slice(0, 12), " ", values.slice(12) == values.slice(0, 12) + values.slice(0, 12) + values.slice(0, 12) + values.slice(0, 12))
	var table = {"x": "old"}
	table["x"] = e * 2.0
	var cells = ["old", 1]
	cells[0] = b + Vector2i.ONE
	cells[1] = k.inverted()
	var untyped = Tracked.new()
	untyped.label = "replaced"
	untyped = a.normalized()
	print(table, " ", cells, " ", untyped)
	var shapes = [Transform2D(), AABB(), Basis(), Transform3D(), Projection()]
	var kept = shapes.duplicate()
	var first = shapes[0]
	for round in 2:
		var t2 := Transform2D(0.5 * (round + 1), Vector2(1.0, 2.0))
		var box := AABB(Vector3(1.0, 2.0, 3.0), Vector3.ONE * (round + 1))
		var basis := Basis(Vector3.UP, 0.25 * (round + 1))
		var t3 := Transform3D(basis, Vector3(round, 0.0, 0.0))
		var projection := Projection(t3)
		shapes[0] = t2
		shapes[1] = box
		shapes[2] = basis
		shapes[3] = t3
		shapes[4] = projection
		first = t2
		print(shapes)
	print(kept, " ", first, " ", typeof(first))
