# A literal format of ints, Strings and StringNames (gdnc::format_text()):
# widths, zeros and signs, `%%`, empty texts, and values of other types,
# which the engine formats or refuses.

class Named:
	func _to_string() -> String:
		return "named"

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed")


var member := 5


func numbers(n: int) -> void:
	print("[%d] [%5d] [%05d] [%1d] [%0d] [%99d]" % [n, n, n, n, n, n])
	print("%02d" % n, "%12d" % n, "|%-6s|" % n, "%6s" % n, "%s" % n)
	print("%02d:%02d" % [n / 60 % 60, n % 60])


func texts(text: String, name: StringName) -> void:
	print("[%s] [%8s] [%-8s] [%2s]" % [text, text, text, text])
	print("[%s] [%8s] [%-8s]" % [name, name, name])
	print("%s" % text, "Hello %s!" % text, "%10s" % name, "%s" % name)
	print(("%s%s" % [text, text]).length(), ("%s" % text).is_empty())


func other(value) -> void:
	print("%s: %d" % [value, 3])
	print("%s %s" % [member, value])
	print("%d%%, %d%%" % [value, 100])


func into_itself() -> void:
	var text := "a"
	for i in 4:
		text = "%s%d" % [text, i]
		text = "<%s>" % text
	print(text)


func errors() -> void:
	# From variables: a wrong constant one is refused when parsed.
	var one := 1
	var x := "x"
	print("%d %d" % [one])
	print("%d" % [one, 2])
	print("%d %s" % [x, 1])
	print("%d" % x)
	print("%-3d|%+d|%x|%.1f|%c" % [one, 2, 255, 1.25, 65])
	print("%-04s|" % x, "%05s|" % x)


func objects() -> void:
	print("%s and %s" % [Named.new(), 1])
	print("then")
	print("%s, %d" % [[1, "b"], 2.9], "%s %s" % [null, true])


func test() -> void:
	for n: int in [0, 7, -7, 65, 123456, 9223372036854775807, -9223372036854775807 - 1]:
		numbers(n)
	texts("abc", &"name")
	texts("", &"")
	texts("héllo wörld \U01F600", &"ünï")
	for value in ["text", &"name", 12, 1.5, true, null, Vector2(1, 2), [1], {1: 2}]:
		if value is int or value is float:
			other(value)
		else:
			print("%s: %d" % [value, 3], "%s %s" % [member, value])
	into_itself()
	errors()
	objects()
	var five := 5
	var mark := "%d"
	print("%%%d%%" % five, "%% %s" % [mark], "%s%%%%%s" % [mark, five])
