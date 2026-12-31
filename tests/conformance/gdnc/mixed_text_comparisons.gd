# == and != of a String with a StringName, either first, computed natively
# (gdnc::same_name_text, compare_string_literal, compare_name_literal): typed
# and untyped, literals and values made at run time, empty text, a shared
# prefix and characters outside ASCII; places whose operands change type; a
# target that is an operand; and operands no comparison takes.
class Named:
	var id: StringName = &"door"
	var label: String = "door"


func typed(names: Array[StringName], texts: Array[String]) -> void:
	for name in names:
		var row := ""
		for text in texts:
			row += "1" if name == text else "0"
			row += "1" if text == name else "0"
			row += "1" if name != text else "0"
			row += "1" if text != name else "0"
		print(row, " ", name == "door", name != "door", name == "", " ", "door" == name, "" != name)
	for text in texts:
		print(text == &"door", text != &"door", text == &"", text == &"héllo 中😀", " ", &"door" == text, &"" != text)


func untyped(values: Array) -> void:
	for a in values:
		var row := ""
		for b in values:
			row += "1" if a == b else "0"
			row += "1" if a != b else "0"
		print(row, " ", a == "door", a != "door", a == "", a == "héllo 中😀", " ", a == &"door", a != &"door", a == &"", a == &"héllo 中😀", " ", "door" == a, &"door" != a)


# One place, whose first operand type is not its later ones'.
func same_place(values: Array) -> void:
	for value in values:
		print(value == "door", value == &"door", value != "door", value != &"door")


func into_operand(values: Array) -> void:
	for value in values:
		var a = value
		a = a == "door"
		var b = value
		b = b != &"door"
		var c = value
		c = &"door" == c
		print(a, b, c)


func invalid_text(value) -> void:
	print("text")
	print(value == "door")
	print("text went on")


func invalid_name(value) -> void:
	print("name")
	print(value != &"door")
	print("name went on")


func test():
	var built := "do"
	built += "or"
	var wide := "héllo "
	wide += "中😀"
	typed([&"door", StringName(built), &"doors", &"", StringName(), StringName(wide), &"Door"], ["door", built, "doors", "", String(), wide, "doo"])
	untyped(["door", built, &"door", StringName(built), "", &"", wide, StringName(wide), "doors", &"doo", null])
	same_place([&"door", "door", null, built, &"doo", "", &""])
	same_place([null, "door", &"door"])
	same_place(["door", &"door", null])
	into_operand(["door", &"door", "", &"", null])
	var named := Named.new()
	var loose = named
	print(named.id == "door", named.label == &"door", named.id == named.label, loose.id == "door", loose.label == &"door", loose.id != loose.label)
	print({"door": 1}.keys()[0] == &"door", [&"door"][0] == "door")
	for value in [&"door", 3]: # The place has run: a failed comparison is not its first.
		invalid_text(value)
		invalid_name(value)
	invalid_text(Vector2.ONE)
	invalid_name(Vector2.ONE)
