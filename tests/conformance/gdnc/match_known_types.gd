# match on typed values: Godot's code generator puts typeof(pattern) in an
# untyped temporary, which compiled code compares natively right after it
# is written (known_temporaries). Patterns of the value's type and of other
# types (float, String, null, arrays, dictionaries), binds, wildcards,
# guards, nested matches, a match in a default argument's function, and in
# a loop, where the temporary is written again each pass.
enum State { IDLE, WALK, RUN = 21 }


func classify(value: int) -> String:
	match value:
		State.IDLE, State.WALK:
			return "slow"
		State.RUN:
			return "run"
		1.0:
			return "float one"
		"2":
			return "string"
		var other when other > 100:
			return "big %d" % other
		_:
			return "other"


func by_text(value: String, suffix := "!") -> String:
	match value:
		"a", "b":
			return "ab" + suffix
		&"c":
			return "name c" + suffix
		3:
			return "int"
		_:
			return "rest" + suffix


func nested(value: float, flag: bool) -> String:
	match flag:
		true:
			match value:
				1:
					return "int one"
				1.5:
					return "one and a half"
				[1.5]:
					return "array"
				{ "x": 1.5 }:
					return "dictionary"
				null:
					return "null"
		false:
			return "off"
	return "none"


func test():
	for value in [0, 1, 2, 21, 101, 7]:
		print(classify(value))
	print(by_text("a"), " ", by_text("c", "?"), " ", by_text("z"))
	print(nested(1.0, true), " ", nested(1.5, true), " ", nested(2.0, true), " ", nested(1.5, false))
	var counts := [0, 0, 0]
	for i in 30:
		match i % 3:
			0:
				counts[0] += 1
			1, 4.0:
				counts[1] += 1
			_:
				counts[2] += 1
	print(counts)
