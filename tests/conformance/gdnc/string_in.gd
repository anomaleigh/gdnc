# `in` of two Strings, untyped (gdnc::evaluate_native_in(): String::find(),
# which finds no empty String): parts at the start, middle and end, longer
# than the String, overlapping repeats, case, characters beyond ASCII and
# beyond 16 bits, Strings made at run time, and StringNames on either side,
# both sides, and in a PackedStringArray (their text read natively:
# gdnc::name_characters()), empty, made at run time, beyond ASCII. Each
# place keeps the types of its first run.
func string_in_string(a, b):
	return a in b


func name_in_string(a, b):
	return a in b


func string_in_name(a, b):
	return a in b


func name_in_name(a, b):
	return a in b


func name_in_packed(a, b):
	return a in b


func run():
	var made := "ab" + "c"
	var long := "x".repeat(1000) + "needle" + "y".repeat(10)
	print([string_in_string("", "abc"), string_in_string("", ""), string_in_string("a", ""), string_in_string("abc", "abc"), string_in_string("bc", made)])
	print([string_in_string("abcd", "abc"), string_in_string("A", "abc"), string_in_string("aab", "aaab"), string_in_string("aba", "abab"), string_in_string("c", made)])
	print([string_in_string("é", "café"), string_in_string("e", "café"), string_in_string("🙂b", "a🙂b"), string_in_string("needle", long), string_in_string("needles", long)])
	print([name_in_string(&"bc", "abc"), name_in_string(&"", "abc"), string_in_name("bc", &"abc"), string_in_name("z", &"abc")])
	var made_name := StringName("na" + "me")
	print([name_in_name(&"am", &"name"), name_in_name(&"", &"name"), name_in_name(&"name", &""), name_in_name(&"", &""), name_in_name(made_name, &"names"), name_in_name(&"names", made_name)])
	print([name_in_name(&"é🙂", StringName("caf" + "é🙂")), name_in_name(&"E", &"café"), string_in_name("", &"abc"), string_in_name("abc", StringName()), name_in_string(StringName(), "")])
	var list := PackedStringArray(["", "name", "café🙂", "x".repeat(50)])
	print([name_in_packed(&"name", list), name_in_packed(made_name, list), name_in_packed(&"", list), name_in_packed(&"nam", list), name_in_packed(StringName("caf" + "é🙂"), list), name_in_packed(&"x", PackedStringArray())])


func test():
	# Twice: each place records its types on its first run.
	run()
	run()
	# A place first on Strings, then on other types.
	print(string_in_string("a", ["a"]), string_in_string(&"a", "a"), string_in_string("a", PackedStringArray(["a"])), string_in_string("b", "abc"))
	# A place first on StringNames, then on Strings and other types.
	print(name_in_name("a", "ab"), name_in_name(&"a", ["a"]), name_in_packed("name", PackedStringArray(["name"])), name_in_packed(&"a", [&"a"]))
