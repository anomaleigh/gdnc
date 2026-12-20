func series(n: int) -> String:
	var parts := PackedStringArray()
	for i in range(n):
		parts.append(str(i * 3 - 4))
	return "🐈·".join(parts)


func reverse(n: int) -> String:
	var parts := PackedStringArray()
	for i in range(n, -3, -1):
		parts.append(str(i))
	return "".join(parts)


func retained(n: int) -> String:
	var parts := PackedStringArray()
	for i in range(n):
		parts.append(str(i))
	var result := ",".join(parts)
	print(parts)
	return result


func seeded(n: int) -> String:
	var parts := PackedStringArray(["first"])
	for i in range(n):
		parts.append(str(i))
	return ":".join(parts)


func dynamic_separator(n: int, separator: String) -> String:
	var parts := PackedStringArray()
	for i in range(n):
		parts.append(str(i))
	return separator.join(parts)


func limits(n: int):
	print(str(n), " ", str("x", n, "!", n), " ", "%d" % n)


func test():
	for n in [-1, 0, 1, 20]:
		print(series(n), " ", reverse(n))
	var long_text := series(5000)
	print(long_text.length(), " ", long_text.md5_text())
	print(retained(4), " ", seeded(2), " ", dynamic_separator(3, "/"))
	limits(-9223372036854775807 - 1)
	limits(9223372036854775807)
	limits(0)
