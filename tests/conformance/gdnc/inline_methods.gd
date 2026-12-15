# More inline methods (emit_value_method() in the emitter): float vectors'
# normalized(), distance_to(), lerp(), clamp(), cross()..., Rect2's and
# AABB's centres and comparisons, and Color's lerp(), blend().... Compiled code computes them with godot-cpp's
# copy of the engine's code, which is only allowed because the results are
# bit-identical: every result's bytes, for random inputs and for zeros,
# infinities, NaN and denormals, are hashed, and the interpreted and
# compiled hashes must be the same.

const NanBlind := preload("res://gdnc/nan_blind.notest.gd")

var bytes := PackedByteArray()
# The same, with every NaN alike (nan_blind.notest.gd): what some targets compare.
var nan_blind := PackedByteArray()


func add(value: Variant) -> void:
	bytes.append_array(var_to_bytes(value))
	nan_blind.append_array(NanBlind.bytes_of(value))


func special(rng: RandomNumberGenerator) -> float:
	# Built at run time, as in inline_math.gd.
	var big := 1e308
	var inf := big * 10.0
	var zero := 0.0
	var values: Array[float] = [zero, -zero, inf, -inf, NAN, 1e-40, -1e-42, 3.4e38, 1e-7, 1.0]
	return values[rng.randi_range(0, values.size() - 1)]


func number(rng: RandomNumberGenerator) -> float:
	if rng.randi_range(0, 9) == 0:
		return special(rng)
	return rng.randf_range(-1000.0, 1000.0) * pow(10.0, rng.randi_range(-6, 6))


func vector2(rng: RandomNumberGenerator) -> Vector2:
	return Vector2(number(rng), number(rng))


func vector3(rng: RandomNumberGenerator) -> Vector3:
	return Vector3(number(rng), number(rng), number(rng))


func vector4(rng: RandomNumberGenerator) -> Vector4:
	return Vector4(number(rng), number(rng), number(rng), number(rng))


func color(rng: RandomNumberGenerator) -> Color:
	return Color(number(rng), number(rng), number(rng), number(rng))


func test() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 23
	for i in 20000:
		var s := number(rng)
		var a2 := vector2(rng)
		var b2 := vector2(rng)
		var c2 := vector2(rng)
		add([a2.normalized(), a2.distance_to(b2), a2.distance_squared_to(b2), a2.direction_to(b2), a2.is_equal_approx(b2), a2.is_zero_approx()])
		add([a2.is_normalized(), a2.lerp(b2, s), a2.floor(), a2.ceil(), a2.round(), a2.is_finite(), a2.cross(b2), a2.limit_length(s)])
		add([a2.clamp(b2, c2), a2.project(b2), a2.move_toward(b2, s), a2.normalized().is_normalized()])
		var a3 := vector3(rng)
		var b3 := vector3(rng)
		add([a3.normalized(), a3.distance_to(b3), a3.distance_squared_to(b3), a3.direction_to(b3), a3.is_equal_approx(b3), a3.is_zero_approx()])
		add([a3.is_normalized(), a3.lerp(b3, s), a3.floor(), a3.ceil(), a3.round(), a3.is_finite(), a3.cross(b3), a3.limit_length(s)])
		add([a3.project(b3), a3.move_toward(b3, s), a3.inverse()])
		var a4 := vector4(rng)
		var b4 := vector4(rng)
		var c4 := vector4(rng)
		add([a4.normalized(), a4.distance_to(b4), a4.distance_squared_to(b4), a4.direction_to(b4), a4.is_equal_approx(b4), a4.is_zero_approx()])
		add([a4.is_normalized(), a4.lerp(b4, s), a4.floor(), a4.ceil(), a4.round(), a4.is_finite(), a4.clamp(b4, c4), a4.inverse()])
		var rect := Rect2(a2, b2)
		var box := AABB(a3, b3)
		var other := AABB(b3, a3)
		add([rect.get_center(), rect.is_equal_approx(Rect2(b2, a2)), rect.is_finite()])
		add([box.get_center(), box.is_equal_approx(other), box.is_finite()])
		var colour1 := color(rng)
		var colour2 := color(rng)
		var colour3 := color(rng)
		# Two clear colours: blend()'s zero-alpha case.
		var clear := Color(colour1.r, colour1.g, colour1.b, 0.0)
		add([colour1.lerp(colour2, s), colour1.darkened(s), colour1.lightened(s), colour1.blend(colour2), clear.blend(Color(colour2.r, colour2.g, colour2.b, 0.0))])
		add([colour1.inverted(), colour1.clamp(colour2, colour3), colour1.get_luminance(), colour1.is_equal_approx(colour2), colour1.is_equal_approx(colour1 * 1.0000001)])
	print(bytes.size(), " bytes, sha256 ", bytes.hex_encode().sha256_text())
	print("NaN-blind sha256 ", nan_blind.hex_encode().sha256_text())
