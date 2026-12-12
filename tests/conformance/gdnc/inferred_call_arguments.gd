# Untyped locals the compiler types (known after a loop) given to calls
# whose parameters have another type: utility functions, inline maths,
# GDScript's own utilities, static and builtin methods. They fail or
# convert as the untyped values do.

func test():
	print(absi_float())
	absi_vector()
	floori_vector()
	lerpf_bool()
	len_int()
	char_vector()
	ord_float()
	range_vector()
	print(static_method_int())
	static_method_vector()
	print(method_float_for_int())
	method_vector_for_float()
	print(clamp_mixed())
	max_vector_int()
	print(str_and_print())
	print("done")


func absi_float():
	var f = -2.5
	for k in 2:
		f = f - 1.0
	return absi(f)


func absi_vector():
	var v = Vector2(-1, 2)
	for k in 2:
		v = v + Vector2(1, 1)
	print(absi(v))


func floori_vector():
	var v = Vector2(1.5, 2)
	for k in 2:
		v = v * 2.0
	print(floori(v))


func lerpf_bool():
	var b = true
	for k in 2:
		b = not b
	print(lerpf(0.0, 10.0, b))


func len_int():
	var n = 3
	for k in 2:
		n = n + 1
	print(len(n))


func char_vector():
	var v = Vector2(65, 0)
	for k in 2:
		v = v + Vector2(1, 0)
	print(char(v))


func ord_float():
	var f = 1.5
	for k in 2:
		f = f + 1.0
	print(ord(f))


func range_vector():
	var v = Vector2i(3, 0)
	for k in 2:
		v = v + Vector2i(1, 0)
	for i in range(v):
		print(i)


func static_method_int():
	var n = 65
	for k in 2:
		n = n + 1
	return String.chr(n)


func static_method_vector():
	var v = Vector2(65, 0)
	for k in 2:
		v = v + Vector2(1, 0)
	print(String.chr(v))


func method_float_for_int():
	var f = 1.7
	for k in 2:
		f = f + 0.1
	return "abcdef".substr(f, 2)


func method_vector_for_float():
	var v = Vector2(1, 0)
	for k in 2:
		v = v + Vector2(1, 0)
	print(Vector2(1, 0).rotated(v))


func clamp_mixed():
	var n = 5
	var f = 2.5
	for k in 2:
		n = n + 1
		f = f + 1.0
	return clamp(n, f, 10)


func max_vector_int():
	var v = Vector2(1, 2)
	var n = 3
	for k in 2:
		v = v + Vector2(1, 1)
		n = n + 1
	print(max(v, n))


func str_and_print():
	var v = Vector2(1, 2)
	var b = true
	for k in 2:
		v = v + Vector2(1, 1)
		b = not b
	print(v, b)
	return str(v, b)
