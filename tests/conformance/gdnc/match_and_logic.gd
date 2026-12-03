# match patterns, typeof(), and, or, the bool comparisons and the int bit
# operators are computed natively, as the interpreter's validated
# evaluators compute them (variant_op.h); a shift by a count outside 0-63,
# undefined in C++, is the engine's own evaluator, whether the count is a
# constant or a variable C++ can see through (`var n := 64`).
enum Spell { HEAL, TELEPORT, PETRIFY = 21 }


func kind(value) -> String:
	match value:
		1, 2:
			return "small"
		Spell.PETRIFY:
			return "petrify"
		"text", &"name":
			return "string"
		[var first, ..]:
			return "array starting " + str(first)
		{"key": var key}:
			return "dictionary " + str(key)
		null:
			return "null"
		_:
			return "other"


func typed_kind(spell: Spell) -> String:
	match spell:
		Spell.HEAL, Spell.TELEPORT:
			return "moving"
		Spell.PETRIFY:
			return "stone"
	return "none"


func test() -> void:
	for value in [1, 2, 21, 3, "text", &"name", "other", [4, 5], {"key": 6}, null, 1.0, true]:
		print(kind(value))
	for spell in [Spell.HEAL, Spell.TELEPORT, Spell.PETRIFY, 5]:
		print(typed_kind(spell))
	var i := 3
	var f := NAN
	var b := true
	var v := Vector2()
	var s := "s"
	print(typeof(i), " ", typeof(f), " ", typeof(b), " ", typeof(v), " ", typeof(s), " ", typeof(null), " ", typeof(self))
	var other := false
	print(b == other, " ", b != other, " ", b == true, " ", not i, " ", not 0, " ", not f, " ", not 0.0, " ", +i, " ", +f)
	var x := -12345
	var y := 0x0F0F
	print(x & y, " ", x | y, " ", x ^ y, " ", ~x, " ", ~y)
	print(y << 3, " ", y >> 2, " ", x >> 3, " ", x << 63, " ", 1 << i)
	var shifted := y << 64
	print(shifted, " ", y >> 64)
	var counts: Array[int] = [64, 70, -1, -3, 63, 0]
	var n := 64
	var m := -1
	print(1 << n, " ", y >> n, " ", 1 << m, " ", x >> m, " ", x << 70)
	for count in counts:
		print(count, ": ", 1 << count, " ", x << count, " ", x >> count, " ", shift_by(y, count))
	var total := 0
	for k in 1000:
		match k % 4:
			0, 1:
				total += k & 7
			2:
				total ^= k << 2
			_:
				total |= k >> 1
	print("total ", total)


func shift_by(value: int, count: int) -> int:
	return (value << count) ^ (value >> count)
