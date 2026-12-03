# Values used as conditions (`if`, `while`, `and`, `or`, the ternary,
# `assert`) and with `not` are read in place for nil, bool, int, float and
# objects (gdnc::booleanize(), gdnc::evaluate_not()), and by the engine for
# everything else: each kind, typed and untyped, including NaN and a freed
# object, gives the interpreter's answer.


func test() -> void:
	var freed := Node.new()
	freed.free()
	var held := RefCounted.new()
	var values: Array = [null, true, false, 0, 7, -1, 0.0, -0.0, 0.5, NAN, INF, held, freed, Object.new(), "", "a", &"", &"a", [], [0], {}, {0: 0},
			Vector2(), Vector2(0, 1), Vector2i(), Color(), Callable(), PackedInt32Array(), PackedInt32Array([1]), NodePath(), NodePath("a")]
	for value in values:
		var answers := []
		if value:
			answers.append("if")
		if not value:
			answers.append("not")
		answers.append("t" if value else "f")
		answers.append(value and true)
		answers.append(value or false)
		var steps := 0
		while value and steps < 2:
			steps += 1
		answers.append(steps)
		print(type_string(typeof(value)), " ", answers)
		if is_instance_valid(value) and not value is RefCounted:
			value.free()

	var i := 3
	var zero := 0
	var f := NAN
	var none := 0.0
	print(i if i else -1, " ", zero if zero else -1, " ", "nan" if f else "-", " ", "zero" if none else "-", " ", not i, " ", not zero, " ", not f)
	var count := 4
	while count:
		count -= 1
	print("count ", count)
	var shrink := 1.0
	while shrink:
		shrink = 0.0
	print("shrink ", shrink)
	if i & 1:
		print("odd")
	assert(i)
	assert(held)
