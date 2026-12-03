# Builtin values constructed with no arguments (`PackedStringArray()`,
# `String()`, `Array()`...) are made by the engine inside the variable that
# receives them (gdnc::construct_empty()): each is the type's empty value,
# a new one every time.


func test() -> void:
	var values := [String(), StringName(), NodePath(), Callable(), Signal(), Array(), Dictionary(), RID(),
			PackedByteArray(), PackedInt32Array(), PackedInt64Array(), PackedFloat32Array(), PackedFloat64Array(),
			PackedStringArray(), PackedVector2Array(), PackedVector3Array(), PackedColorArray(), PackedVector4Array()]
	for value in values:
		print(type_string(typeof(value)), " ", value)
	var lines := PackedStringArray()
	for i in 3:
		var row := PackedStringArray()
		row.append(str(i))
		lines.append_array(row)
		var list := Array()
		list.append(i)
		var map := Dictionary()
		map[i] = list
		print(row, " ", list, " ", map, " ", lines)
	var untyped = PackedInt32Array()
	untyped.append(4)
	print(untyped, " ", typeof(untyped))
