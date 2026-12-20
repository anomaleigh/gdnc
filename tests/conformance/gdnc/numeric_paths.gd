func test():
	print(numeric_result(0), " ", numeric_result(-5), " ", mixed_result(0), " ", mixed_result(1))
	for n in [0, 1, 7, 8, 9, 16, 37]:
		print(rounds(n), " ", feedback(n))
	for value in [0, -1, 42, 9223372036854775807, -9223372036854775807 - 1]:
		print(format_number(value), " ", digits(value))
	print(scale(2.25, -1.5))
	print(matches_in(false, false), " ", matches_in(true, false), " ", matches_in(false, true))
	var mixed = []
	mixed.append(1)
	mixed.append("text")
	for item in mixed:
		print(item)
	var curve := Curve.new()
	curve.max_value = 2.0
	print(curve.max_value)
	for values in [[], [1], {}, {"a": 1}, PackedInt32Array(), PackedVector3Array([Vector3.ZERO])]:
		print(values.size(), " ", values.is_empty())
	for text in ["", "café"]:
		print(text.length(), " ", text.is_empty())


static func scale(x: float, gain: float) -> float:
	return x * gain + 0.25


func format_number(value: int) -> String:
	return str(value, "/", value)


func matches_in(shared: bool, replace: bool) -> int:
	var data = PackedByteArray()
	for i in 17:
		data.append(i % 3)
	var alias
	if shared:
		alias = data
	if replace:
		data = [3, 3, 1, 0, 0, 5, 6, 7, 0, 0, 1, 2, 2, 0, 0, 0, 2]
	var hits = 0
	var n := 17
	for i in range(n):
		if data[i] >= 2:
			hits += 1
	if shared:
		print(alias.size())
	return hits


func rounds(n: int) -> int:
	var total := 0
	for i in range(n):
		var x := i
		while x > 0:
			if x % 2 == 0:
				x = x / 2
			else:
				x -= 1
			total += 2
	return total


func feedback(n: int) -> int:
	var total := 0
	for i in range(n):
		var x := i + total % 3
		while x > 0:
			if x % 2 == 0:
				x = x / 2
			else:
				x -= 1
			total += 2
	return total


func choose(a, b):
	return a if a else b


func numeric_result(x: int):
	return choose(x, 3) + 1


func mixed_result(x: int):
	return choose(x, -0.5) + 1


func digits(value: int) -> int:
	return str(value).length()
