# Untyped locals the compiler types, written by index (the interpreter
# keys them, SET_KEYED_VALIDATED, as their type is unknown: "Invalid
# assignment of index"), passed to engine methods of another type, and
# put in typed Array literals.


func test():
	packed_set_out_of_bounds(PackedInt32Array([1, 2]))
	packed_set_negative(PackedFloat64Array([1.0]))
	vector_set_out_of_bounds()
	string_set_out_of_bounds()
	print(packed_set_fine(PackedInt32Array([1, 2])))
	method_bind_wrong_type()
	print(method_bind_int_for_float())
	typed_literal_wrong_type()
	print(typed_literal_int_for_float())
	print("done")


func packed_set_out_of_bounds(p: PackedInt32Array) -> void:
	var v = 7
	p[5] = v
	print("after: ", p)


func packed_set_negative(p: PackedFloat64Array) -> void:
	var v = 2.5
	p[-3] = v
	print("after: ", p)


func vector_set_out_of_bounds() -> void:
	var w := Vector2(1, 2)
	var x = 1.5
	w[2] = x
	print("after: ", w)


func string_set_out_of_bounds() -> void:
	var s := "ab"
	var n = 3
	s[n] = "x"
	print("after: ", s)


func packed_set_fine(p: PackedInt32Array) -> PackedInt32Array:
	var v = 7
	p[1] = v
	p[-2] = v + 1
	return p


func method_bind_wrong_type() -> void:
	var n := Node.new()
	var v = Vector2(1, 2)
	n.set_process_priority(v)
	print("after: ", n.process_priority)
	n.free()


func method_bind_int_for_float():
	var n := Node2D.new()
	var x = 2
	var flag = true
	n.set_rotation(x)
	n.set_visible(flag)
	var r = n.rotation
	n.free()
	return r


func typed_literal_wrong_type() -> void:
	var f = 1.5
	var a: Array[int] = [f]
	print("after: ", a)


func typed_literal_int_for_float():
	var i = 3
	var a: Array[float] = [i, 2]
	return [a, typeof(a[0])]
