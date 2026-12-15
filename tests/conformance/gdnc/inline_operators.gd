# More inline operators (inline_operator() in the emitter): integer vectors,
# float vectors scaled by ints, transforms and bases applied to vectors,
# AABBs and each other, and colours. Compiled code computes them with
# godot-cpp's copy of the engine's code, which is only allowed because the
# results are bit-identical: every result's bytes, for random inputs and
# for zeros, infinities, NaN and denormals, are hashed, and the interpreted
# and compiled hashes must be the same.

const NanBlind := preload("res://gdnc/nan_blind.notest.gd")

var bytes := PackedByteArray()
# The same, with every NaN alike (nan_blind.notest.gd): what some targets compare.
var nan_blind := PackedByteArray()


func add(value: Variant) -> void:
	bytes.append_array(var_to_bytes(value))
	nan_blind.append_array(NanBlind.bytes_of(value))


func special(rng: RandomNumberGenerator) -> float:
	# Built at run time, as in inline_math.gd: infinities and NaN cannot be
	# compiled constants.
	var big := 1e308
	var inf := big * 10.0
	var zero := 0.0
	var values: Array[float] = [zero, -zero, inf, -inf, NAN, 1e-40, -1e-42, 3.4e38, 1e-7, 1.0]
	return values[rng.randi_range(0, values.size() - 1)]


func number(rng: RandomNumberGenerator) -> float:
	if rng.randi_range(0, 9) == 0:
		return special(rng)
	return rng.randf_range(-1000.0, 1000.0) * pow(10.0, rng.randi_range(-6, 6))


func whole(rng: RandomNumberGenerator) -> int:
	# Within int32 for every sum and product below, so no result overflows.
	return [0, 1, -1, rng.randi_range(-30000, 30000)][rng.randi_range(0, 3)]


func vector3(rng: RandomNumberGenerator) -> Vector3:
	return Vector3(number(rng), number(rng), number(rng))


func test() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 11
	for i in 20000:
		var n := whole(rng)
		var a2i := Vector2i(whole(rng), whole(rng))
		var b2i := Vector2i(whole(rng), whole(rng))
		add(a2i + b2i)
		add(a2i - b2i)
		add(a2i * b2i)
		add(-a2i)
		add(a2i == b2i)
		add(a2i != b2i)
		add(a2i == a2i)
		var a3i := Vector3i(whole(rng), whole(rng), whole(rng))
		var b3i := Vector3i(whole(rng), whole(rng), whole(rng))
		add(a3i + b3i)
		add(a3i - b3i)
		add(a3i * b3i)
		add(-a3i)
		add(a3i != b3i)
		var a4i := Vector4i(whole(rng), whole(rng), whole(rng), whole(rng))
		var b4i := Vector4i(whole(rng), whole(rng), whole(rng), whole(rng))
		add(a4i + b4i)
		add(a4i - b4i)
		add(a4i * b4i)
		add(-a4i)
		add(a4i == b4i)
		var a2 := Vector2(number(rng), number(rng))
		var a3 := vector3(rng)
		var a4 := Vector4(number(rng), number(rng), number(rng), number(rng))
		add(a2 * n)
		add(n * a2)
		add(a2 / n)
		add(a3 * n)
		add(n * a3)
		add(a3 / n)
		add(a4 * n)
		add(a4 / n)
		var basis := Basis(vector3(rng), vector3(rng), vector3(rng))
		var other := Basis(vector3(rng), vector3(rng), vector3(rng))
		var transform := Transform3D(basis, vector3(rng))
		var moved := Transform3D(other, vector3(rng))
		var box := AABB(vector3(rng), vector3(rng))
		add(transform * a3)
		add(transform * box)
		add(transform * moved)
		add(basis * a3)
		add(basis * other)
		var color := Color(number(rng), number(rng), number(rng), number(rng))
		var tint := Color(number(rng), number(rng), number(rng), number(rng))
		var s := number(rng)
		add(color * tint)
		add(color * s)
	print(bytes.size(), " bytes, sha256 ", bytes.hex_encode().sha256_text())
	print("NaN-blind sha256 ", nan_blind.hex_encode().sha256_text())
