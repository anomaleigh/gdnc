# absi(), maxf(), clampi(), floori(), posmod(), lerpf() and the other
# utility functions of a few operations are computed inline for arguments of
# exactly their types (gdnc::utility in bridge/src/gdnc_runtime.h), as the
# engine computes them, edge cases included: the most negative int,
# negative zero, NaN, halves, posmod() by zero. So are the component-wise
# min(), max(), abs() and sign() of 2D and 3D vectors, and sqrt(),
# deg_to_rad(), rad_to_deg(), is_zero_approx(), is_equal_approx(),
# smoothstep(), wrapf() and snappedf(), also given int arguments (converted
# to float, as the call with Variants converts them).
func test() -> void:
	var lowest := -9223372036854775807 - 1
	var ints: Array[int] = [0, 5, -5, lowest, 9223372036854775807]
	for x in ints:
		print(absi(x), " ", signi(x), " ", maxi(x, 1), " ", mini(x, 1), " ", clampi(x, -3, 3))
	var floats: Array[float] = [0.0, -0.0, 2.5, -2.5, INF, -INF, NAN]
	for x in floats:
		var magnitude := absf(x)
		print(magnitude, " ", 1.0 / magnitude if magnitude == 0.0 else magnitude, " ", signf(x), " ", maxf(x, 1.0), " ", minf(1.0, x), " ", clampf(x, -1.0, 1.0), " ", clampf(1.5, x, 2.0))
	var untyped = -4
	print(absi(untyped), " ", maxi(untyped, -10), " ", clampf(untyped, 0, 1))
	var total := 0
	for i in 100:
		total += absi(i - 50) + clampi(i, 10, 20) - mini(i, 7)
	print("total ", total)

	var reals: Array[float] = [0.0, -0.0, 0.5, -0.5, 1.5, -1.5, 2.5, -2.4999, 1e18, -7.0]
	for x in reals:
		print(floori(x), " ", ceili(x), " ", roundi(x), " ", fposmod(x, 3.0), " ", fposmod(x, -3.0), " ", lerpf(x, 10.0, 0.3), " ", inverse_lerp(x, 10.0, 4.0), " ", remap(x, 0.0, 4.0, -1.0, 1.0), " ", move_toward(x, 2.0, 0.75))
	print(fposmod(5.5, 0.0), " ", fposmod(-0.0, 2.0), " ", lerpf(1.0, INF, 0.0), " ", move_toward(NAN, 1.0, 0.5), " ", inverse_lerp(1.0, 1.0, 1.0))
	for pair: Array[int] in [[7, 3], [-7, 3], [7, -3], [-7, -3], [0, 5], [lowest, 7]] as Array[Array]:
		print(posmod(pair[0], pair[1]), " ", wrapi(pair[0], -2, 5), " ", wrapi(pair[0], pair[1], pair[1]))
	print(posmod(5, 0))

	var low32 := -2147483648
	var v2i: Array[Vector2i] = [Vector2i(3, -4), Vector2i(0, 0), Vector2i(low32, 7)]
	for v in v2i:
		print(v.abs(), " ", v.sign(), " ", v.min(Vector2i(1, 1)), " ", v.max(Vector2i(1, 1)), " ", v.mini(2), " ", v.maxi(-1), " ", v.mini(5000000000))
	var v3i := Vector3i(-1, 2, 0)
	print(v3i.abs(), " ", v3i.sign(), " ", v3i.min(Vector3i.ONE), " ", v3i.maxi(1))
	var v2s: Array[Vector2] = [Vector2(-0.0, 2.5), Vector2(NAN, -INF), Vector2(1.0 / 3.0, -2.0)]
	for v in v2s:
		print(v.abs(), " ", v.sign(), " ", v.min(Vector2(0.5, 0.5)), " ", v.max(Vector2.ZERO), " ", v.minf(0.1), " ", v.maxf(1e40))
	var v3 := Vector3(-1.5, 0.0, 3.25)
	print(v3.abs(), " ", v3.sign(), " ", v3.max(Vector3(0, 1, 2)), " ", v3.minf(1.0))

	var samples: Array[float] = [0.0, -0.0, 0.25, -1.0, 2.0, 1e-6, 359.5, INF, -INF, NAN, 1.0 / 3.0]
	for x in samples:
		var exact := [sqrt(x), deg_to_rad(x), rad_to_deg(x), is_zero_approx(x), is_equal_approx(x, 2.0), is_equal_approx(x, x + 1e-6)]
		var shaped := [smoothstep(0.0, 1.0, x), smoothstep(1.0, 0.0, x), smoothstep(2.0, 2.0, x), smoothstep(2.0, 2.0000001, x), wrapf(x, -1.0, 1.0), wrapf(x, 0.0, 360.0), wrapf(x, 3.0, 3.0), snappedf(x, 0.25), snappedf(x, 0.0), snappedf(x, -0.3)]
		print(var_to_str(exact), " ", var_to_str(shaped))
	var whole := 7
	print(sqrt(whole), " ", sqrt(16), " ", deg_to_rad(180), " ", smoothstep(0, 10, whole), " ", wrapf(whole, 0, 5), " ", snappedf(whole, 2), " ", is_equal_approx(whole, 7.0000001), " ", is_zero_approx(0))
	var big := 9007199254740993
	print(var_to_str(sqrt(big)), " ", var_to_str(snappedf(big, 1.0)))

	# Two zeros of different signs: the second is given. The negative one is
	# computed: as a constant it is kept as the 0.0 before it.
	floats.append(floats[0] * floats[3])
	for x in floats:
		print(var_to_bytes([minf(x, 0.0), minf(0.0, x), maxf(x, 0.0), maxf(0.0, x), clampf(x, 0.0, 1.0), clampf(x, -1.0, 0.0)]).hex_encode())

	# floorf(), ceilf() and roundf(), bits compared: signed zeros, halves, the
	# float below a half (which Godot's 64-bit Windows builds round to 1), NaN
	# and floats too large for a fraction.
	var rounded: Array[float] = [0.5, -0.5, -0.2, 0.49999999999999994, -0.49999999999999994, 1.5, 2.5, -2.5, 4503599627370496.5, 1e300, 5e-324, -5e-324]
	for x in floats + rounded:
		print(var_to_bytes([floorf(x), ceilf(x), roundf(x)]).hex_encode())
	for x: float in rounded.slice(0, 8):
		print(roundi(x))
	print(floorf(whole), " ", ceilf(untyped), " ", var_to_str(roundf(big)), " ", floorf(-2.5), " ", 7.0 + roundf(floats[2]))
	negative_zero(floats)


func negative_zero(floats: Array[float]) -> void:
	var limit := -0.0
	for x in floats:
		print(var_to_bytes([minf(x, limit), minf(limit, x), maxf(x, limit), maxf(limit, x)]).hex_encode())
	var values := PackedFloat64Array(floats + floats)
	var least := values.duplicate()
	var most := values.duplicate()
	for i in values.size():
		least[i] = minf(values[i], limit)
	for i in values.size():
		most[i] = maxf(limit, values[i])
	print(var_to_bytes(least).hex_encode(), " ", var_to_bytes(most).hex_encode())
