# absi(), maxf(), clampi(), floori(), posmod(), lerpf() and the other
# utility functions of a few operations are computed inline for arguments of
# exactly their types (gdnc::utility in bridge/src/gdnc_runtime.h), as the
# engine computes them, edge cases included: the most negative int,
# negative zero, NaN, halves, posmod() by zero. So are the component-wise
# min(), max(), abs() and sign() of 2D and 3D vectors.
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
