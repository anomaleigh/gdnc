# Utility functions of ints and floats computed inline (gdnc::utility)
# given untyped values: converted as the engine's call converts them
# (to_int(), to_float()), after the debug build's argument checks. Ints,
# floats and bools for int and float parameters, the int limits, untyped
# temporaries, and a value of no number type (an error in debug builds;
# release builds convert it as before).
func test():
	var values = [7, -3, 2.75, -0.5, true, false, 9223372036854775807, -9223372036854775807 - 1]
	for v in values:
		print(absi(v), " ", signi(v), " ", maxi(v, 1), " ", mini(1, v), " ", clampi(v, -2, 2), " ", floori(v), " ", roundi(v))
		print(absf(v), " ", maxf(v, 0.5), " ", clampf(v, -1, 1), " ", lerpf(v, 10, 0.5), " ", sqrt(absf(v)), " ", wrapi(v, -4, 4), " ", snappedf(v, 0.5))
	var hp = 100
	var total = 0
	for frame in 50:
		var hit = (frame % 9) - 3
		hp = clampi(hp - hit, 0, 100)
		total = mini(total + absi(hit), 120) + posmod(frame, 7) - floori(sqrt(frame))
	print(hp, " ", total)
	print(not_a_number())
	print("end")


func not_a_number():
	var text = "12"
	return absi(text) # Runtime error in debug builds.
