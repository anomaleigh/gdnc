# == and != of Strings and StringNames computed natively (gdnc::same_name,
# same_string): typed and untyped, constants and values built at run time
# (the same text held in different Strings), different lengths, a shared
# prefix, empty values and characters outside ASCII; and a String against a
# StringName (mixed_text_comparisons.gd has the rest of those).
func test():
	var idle := &"idle"
	var built := StringName("id" + "le")
	var other := &"idler"
	var none := StringName()
	print(idle == built, " ", idle != built, " ", idle == other, " ", idle != other, " ", none == StringName(""), " ", idle == &"idle")
	var text := "héllo"
	var same := "hé" + "llo"
	var longer := "héllo!"
	var shorter := "hél"
	var empty := ""
	print(text == same, " ", text != same, " ", text == longer, " ", text == shorter, " ", text != shorter, " ", empty == "", " ", empty == String(), " ", text == "héllo")
	var a = idle
	var b = built
	var s = text
	var t = same
	print(a == b, " ", a != b, " ", s == t, " ", s != t, " ", a == other, " ", s == longer)
	print(a == "idle", " ", s == StringName("héllo"), " ", a != "idle")
	var count := 0
	for name: StringName in [&"walk", &"idle", &"run"]:
		if name == idle:
			count += 1
		elif name != &"walk":
			count += 10
	print(count)
