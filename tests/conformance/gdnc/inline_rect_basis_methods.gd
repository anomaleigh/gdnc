# Rect2.has_point() and grow(), Basis.scaled() and Vector2.orthogonal(),
# computed inline with godot-cpp's copy of the engine's code: every
# result's bytes, for random inputs and for zeros, infinities, NaN and
# denormals, are hashed, and the interpreted and compiled hashes must be
# the same (as inline_methods.gd). has_point() on a negative size takes
# the engine's call, which reports it in debug builds.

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


func test() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 41
	for i in 20000:
		var s := number(rng)
		var a2 := vector2(rng)
		var b2 := vector2(rng)
		var c2 := vector2(rng)
		# A size of zero or more (NaN too): no engine error.
		var rect := Rect2(a2, b2.abs())
		var inside := rect.position + rect.size * 0.5
		add([rect.has_point(c2), rect.has_point(inside), rect.has_point(rect.position), rect.has_point(rect.end)])
		add([rect.grow(s), Rect2(a2, b2).grow(s), a2.orthogonal(), (-b2).orthogonal()])
		var basis := Basis(vector3(rng), vector3(rng), vector3(rng))
		add([basis.scaled(vector3(rng)), Basis.IDENTITY.scaled(vector3(rng))])
	print(bytes.size(), " bytes, sha256 ", bytes.hex_encode().sha256_text())
	print("NaN-blind sha256 ", nan_blind.hex_encode().sha256_text())
	var flipped := Rect2(10, 10, -4, 3)
	print(flipped.has_point(Vector2(8, 11))) # Engine error in debug builds.
	var zero_size := Rect2(1, 1, 0, 0)
	print(zero_size.has_point(Vector2(1, 1)), " ", Rect2(0, 0, 2, 2).has_point(Vector2(1, 1)))
