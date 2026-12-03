# Operators on typed Strings, StringNames, Arrays, Dictionaries and packed
# arrays (OPERATOR_VALIDATED in the interpreter) evaluate in place: the
# engine's operator on the value inside each Variant, constants included.
const SQUARES: Array[Vector2i] = [Vector2i(4, 0), Vector2i(0, 4)]
const NAMES := {"a": 1, "b": 2}
var word := "beta"


func test() -> void:
	var a := "alpha"
	var b := "beta"
	print(a == b, " ", a != b, " ", a < b, " ", b >= a, " ", word == b, " ", a == "alpha")
	var n: StringName = &"alpha"
	print(n == a, " ", n == &"alpha", " ", n != b, " ", a == n)
	print("ph" in a, " ", "x" in a, " ", "a" in NAMES, " ", "z" in NAMES, " ", a in ["alpha", 2])
	var hits := 0
	for square: Vector2i in [Vector2i(4, 0), Vector2i(1, 1), Vector2i(0, 4)]:
		if square in SQUARES:
			hits += 1
	print("hits ", hits, " ", 3 in [1, 2, 3], " ", &"b" in PackedStringArray(["a", "b"]))
	var left: Array = [1, [2, 3]]
	var right: Array = [1, [2, 3]]
	print(left == right, " ", left != right, " ", left == [1], " ", {"k": 1} == {"k": 1})
	var d: Dictionary = {"x": 1}
	var e: Dictionary = {"x": 1.0}
	print(d == e, " ", d != e, " ", "x" in d, " ", 1 in d.values())
	var packed := PackedInt32Array([1, 2])
	print(packed == PackedInt32Array([1, 2]), " ", 2 in packed)
