# Indexing a typed value held natively (emit_value_index()): get and set on
# each type with an indexed getter, int truncation and float precision of
# the elements, a member as the base, values the validated setter does not
# take (an int into a Vector2, untyped), and out-of-bounds reads and writes,
# which leave the target and base as they were in release builds.
var member := Vector3(1, 2, 3)


func test():
	var v2 := Vector2(1.5, -2.25)
	var v2i := Vector2i(3, 4)
	var v3 := Vector3(0.1, 0.2, 0.3)
	var v3i := Vector3i(5, 6, 7)
	var v4 := Vector4(1, 2, 3, 4)
	var v4i := Vector4i(8, 9, 10, 11)
	var c := Color(0.1, 0.2, 0.3, 0.4)
	var t := Transform2D(Vector2(1, 2), Vector2(3, 4), Vector2(5, 6))
	var b := Basis(Vector3(1, 2, 3), Vector3(4, 5, 6), Vector3(7, 8, 9))
	var p := Projection(Vector4(1, 2, 3, 4), Vector4(5, 6, 7, 8), Vector4(9, 10, 11, 12), Vector4(13, 14, 15, 16))
	for k in 2:
		var f: float = v2[k]
		var n: int = v2i[k]
		var any = v2[k]
		print(f, " ", n, " ", any, " ", typeof(any))
	print(v3[2], " ", v3i[0], " ", v4[3], " ", v4i[1], " ", c[0], " ", t[2], " ", b[1], " ", p[3])
	var k := 1
	v2[k] = 0.1
	v2i[k] = 5000000000 # Truncated to 32 bits, as the engine stores it.
	v3[k] = 7.25
	v3i[k] = -1
	v4[k] = 0.3
	v4i[k] = 12
	c[k] = 0.7
	t[k] = Vector2(-1, -2)
	b[k] = Vector3(-4, -5, -6)
	p[k] = Vector4(-5, -6, -7, -8)
	member[k] = 9.5
	print(v2, v2i, v3, v3i, v4, v4i, c)
	print(t, b, p, member)
	var whole: int = 2
	v2[0] = whole # Not the element type: the keyed setter converts it.
	var loose = 4.5
	v2[k] = loose
	print(v2)
	read_out_of_bounds(v3)
	write_out_of_bounds(b)
	print("end")


func read_out_of_bounds(v: Vector3):
	var r: float = 1.0
	var k := -1
	r = v[k] # Runtime error.
	print(r)


func write_out_of_bounds(b: Basis):
	var k := 3
	b[k] = Vector3.ONE # Runtime error.
	print(b)
