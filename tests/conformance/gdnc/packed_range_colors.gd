# Loops over packed colours and 4-component vectors, which release builds
# may compute several fields at a time: arithmetic, plain fields, fields
# that are calls (h, v, r8), and values made from numbers; the bits, with
# NaN and signed zeros; a shared array, and an index out of range.
func colors(size: int, by: float) -> void:
	var v := PackedColorArray()
	var w := PackedColorArray()
	for i in size:
		v.append(Color(i * 0.1, -0.0, 1.0 / (i + 1), 0.7))
		w.append(Color(0.3, i - 2.0, NAN if i == 4 else 0.1))
	for i in size:
		v[i] = v[i] * by + w[i]
	print(var_to_bytes(v).hex_encode())
	for i in range(size):
		v[i] -= w[i]
	print(var_to_bytes(v).hex_encode())
	for i in size:
		w[i] = w[i] * v[i]
	print(var_to_bytes(w).hex_encode())
	for i in size:
		var c := v[i]
		v[i] = Color(c.g, c.r * 0.5 + c.b * 0.5, i)
	print(var_to_bytes(v).hex_encode())
	for i in size:
		v[i] = Color(v[i].h, v[i].v, v[i].r8, 1)
	print(var_to_bytes(v).hex_encode())
	var light := 0.0
	for i in size:
		light += v[i].r * 0.3 + v[i].g * 0.6 + v[i].b * 0.1
	for c in v:
		light += c.a
	print(light)
	var same := 0
	for i in size:
		if v[i] == w[i]:
			same += 1
	print(same)


func vectors(size: int) -> void:
	var v := PackedVector4Array()
	var flat := PackedVector2Array()
	for i in size:
		v.append(Vector4(i, -i, 0.5, NAN if i == 2 else 1.0))
		flat.append(Vector2.ZERO)
	for i in size:
		v[i] = v[i] * 0.5 + Vector4(1, i, -0.0, 2)
	print(v)
	for i in size:
		flat[i] = Vector2(v[i].x, v[i].w * i)
	print(flat)


func test():
	for size in [0, 1, 5, 16]:
		colors(size, 0.9)
		vectors(size)
	var v := PackedColorArray([Color.RED, Color.BLUE])
	var copy := v
	for i in 2:
		v[i] = v[i] + Color(0, 0.5, 0)
	print(v, copy)
	for i in range(-2, 0):
		v[i] = v[i] - Color(0.25, 0, 0)
	print(v)
