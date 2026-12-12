# Untyped locals the compiler types (known only after a loop) passed as
# arguments of another type: a utility function, a builtin method, a
# typed array or packed array element. Each fails as the untyped value
# does: in debug with the interpreter's error, in release converted as
# the engine converts a Variant.

func test():
	utility_sqrt_vector()
	builtin_method_wrong_arg()
	builtin_method_bool_arg()
	native_array_typed_index_inferred_value()
	packed_typed_index_inferred_float_value()
	print("done")


func utility_sqrt_vector():
	var v = Vector2(4, 9)
	for k in 2:
		v = v + Vector2(1, 1)
	print(sqrt(v))


func builtin_method_wrong_arg():
	var w = Vector2(1, 0)
	var v = Vector2(3, 4)
	for k in 2:
		v = v + Vector2(1, 1)
	print(w.rotated(v))


func builtin_method_bool_arg():
	var w = Vector2(1, 0)
	var b = true
	for k in 2:
		b = not b
	print(w.rotated(b))


func native_array_typed_index_inferred_value():
	var a: Array[float] = []
	a.resize(2)
	var v = 1.5
	for k in 2:
		v = v + 1.0
	a[2] = v
	print("after")


func packed_typed_index_inferred_float_value():
	var p := PackedInt32Array([1, 2])
	var f = 2.5
	for k in 2:
		f = f + 1.0
	p[5] = f
	print(p)
