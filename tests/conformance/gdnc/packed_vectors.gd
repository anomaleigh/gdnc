func test():
	for n in [0, 1, 7, 8, 17]:
		transform(n)


func transform(n: int):
	var a := PackedVector2Array()
	var b := PackedVector3Array()
	a.resize(n)
	b.resize(n)
	var step := Vector2(2, -3)
	var delta := Vector3(-1, 2, 3)
	for i in n:
		a[i] = a[i] + step
		b[i] = b[i] + delta
	var snapshot := b
	for i in n:
		b[i] = b[i] * 2.0
	var u := Vector2.ZERO
	var v := Vector3.ZERO
	for point in a:
		u += point
	for point in b:
		v += point
	var z := 0.0
	for point in snapshot:
		z += point.z
	print(u, " ", v, " ", z)
