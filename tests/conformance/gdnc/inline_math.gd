# Inline vector maths (Phase 6c): compiled code computes these operators and
# methods with godot-cpp's inline versions instead of the engine's. That is
# only allowed because the results are bit-identical, which this checks:
# every result's bytes, for random inputs and for zeros, infinities, NaN
# and denormals, are hashed, and the interpreted and compiled hashes must
# be the same.

const NanBlind := preload("res://gdnc/nan_blind.notest.gd")

var bytes := PackedByteArray()
# The same, with every NaN alike (nan_blind.notest.gd): what Windows compares.
var nan_blind := PackedByteArray()


func add(value: Variant) -> void:
	bytes.append_array(var_to_bytes(value))
	nan_blind.append_array(NanBlind.bytes_of(value))


func special(rng: RandomNumberGenerator) -> float:
	# Built at run time: infinities cannot be compiled constants. NaN is
	# NAN, not inf - inf: a NaN made from constants takes the build
	# machine's form when compiled, but the CPU's when interpreted (x86 sets
	# the sign bit), which only binary serialisation can see
	# (requirements.md §2.3).
	var big := 1e308
	var inf := big * 10.0
	var zero := 0.0
	var values: Array[float] = [zero, -zero, inf, -inf, NAN, 1e-40, -1e-42, 3.4e38, 1e-7, 1.0]
	return values[rng.randi_range(0, values.size() - 1)]


func number(rng: RandomNumberGenerator) -> float:
	if rng.randi_range(0, 9) == 0:
		return special(rng)
	return rng.randf_range(-1000.0, 1000.0) * pow(10.0, rng.randi_range(-6, 6))


func test() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 6
	for i in 20000:
		var s := number(rng)
		var a2 := Vector2(number(rng), number(rng))
		var b2 := Vector2(number(rng), number(rng))
		add(a2 + b2)
		add(a2 - b2)
		add(a2 * b2)
		add(a2 / b2)
		add(a2 * s)
		add(s * a2)
		add(a2 / s)
		add(-a2)
		add(a2 == b2)
		add(a2 != b2)
		add(a2.length())
		add(a2.length_squared())
		add(a2.dot(b2))
		var a3 := Vector3(number(rng), number(rng), number(rng))
		var b3 := Vector3(number(rng), number(rng), number(rng))
		add(a3 + b3)
		add(a3 - b3)
		add(a3 * b3)
		add(a3 / b3)
		add(a3 * s)
		add(s * a3)
		add(a3 / s)
		add(-a3)
		add(a3 == b3)
		add(a3.length())
		add(a3.length_squared())
		add(a3.dot(b3))
		var a4 := Vector4(number(rng), number(rng), number(rng), number(rng))
		var b4 := Vector4(number(rng), number(rng), number(rng), number(rng))
		add(a4 + b4)
		add(a4 - b4)
		add(a4 * b4)
		add(a4 / b4)
		add(a4 * s)
		add(a4 / s)
		add(-a4)
		add(a4.length())
		add(a4.dot(b4))
	print(bytes.size(), " bytes, sha256 ", bytes.hex_encode().sha256_text())
	print("NaN-blind sha256 ", nan_blind.hex_encode().sha256_text())
