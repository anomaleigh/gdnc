# `base[index] = value` on untyped vectors, Quaternions, Colors,
# Transform2Ds, Bases and Projections (gdnc::set_keyed(): the indexed
# setter, written natively where it succeeds): ints and floats cast to the
# component type (truncated toward zero into integer vectors), every
# index, copies left as they were, and the failures the engine reports
# (an index out of range, a value of another type).
func write(base, index, value):
	base[index] = value
	return base


func copy_kept(base, index, value):
	var copy = base
	base[index] = value
	return [base, copy]


func out_of_range(base, index, value):
	base[index] = value
	print("not reached ", base)


func wrong_value(base, index, value):
	base[index] = value
	print("not reached ", base)


func test():
	for i in 2:
		print(write(Vector2(1, 2), i, 7), write(Vector2(1, 2), i, -0.0), write(Vector2i(1, 2), i, 2.9), write(Vector2i(1, 2), i, -2.9), write(Vector2i(1, 2), i, 4294967301))
	for i in 3:
		print(write(Vector3(1, 2, 3), i, 0.1), write(Vector3i(1, 2, 3), i, -7), write(Transform2D(), i, Vector2(i, -i)), write(Basis(), i, Vector3(1, i, 3)))
	for i in 4:
		print(write(Vector4(1, 2, 3, 4), i, 1e40), write(Vector4i(1, 2, 3, 4), i, 2147483647.9), write(Quaternion(), i, 0.5), write(Color(), i, 2), write(Projection(), i, Vector4(i, 1, 2, 3)))
	print(copy_kept(Transform2D(), 2, Vector2(5, 6)), copy_kept(Basis(), 0, Vector3(9, 9, 9)), copy_kept(Vector3(), 1, 4))
	out_of_range(Vector3(1, 2, 3), 3, 1.0)
	out_of_range(Vector2i(1, 2), -1, 1)
	out_of_range(Basis(), 3, Vector3())
	wrong_value(Vector2(1, 2), 0, "x")
	wrong_value(Color(), 1, Vector2())
	print("done")
