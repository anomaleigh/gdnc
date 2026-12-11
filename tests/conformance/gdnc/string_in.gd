# `in` of two Strings, untyped (gdnc::evaluate_native_in(): String::find(),
# which finds no empty String): parts at the start, middle and end, longer
# than the String, overlapping repeats, case, characters beyond ASCII and
# beyond 16 bits, Strings made at run time, and StringNames on either side
# (the engine's). Each place keeps the types of its first run.
func string_in_string(a, b):
	return a in b


func name_in_string(a, b):
	return a in b


func string_in_name(a, b):
	return a in b


func run():
	var made := "ab" + "c"
	var long := "x".repeat(1000) + "needle" + "y".repeat(10)
	print([string_in_string("", "abc"), string_in_string("", ""), string_in_string("a", ""), string_in_string("abc", "abc"), string_in_string("bc", made)])
	print([string_in_string("abcd", "abc"), string_in_string("A", "abc"), string_in_string("aab", "aaab"), string_in_string("aba", "abab"), string_in_string("c", made)])
	print([string_in_string("é", "café"), string_in_string("e", "café"), string_in_string("🙂b", "a🙂b"), string_in_string("needle", long), string_in_string("needles", long)])
	print([name_in_string(&"bc", "abc"), name_in_string(&"", "abc"), string_in_name("bc", &"abc"), string_in_name("z", &"abc")])


func test():
	# Twice: each place records its types on its first run.
	run()
	run()
	# A place first on Strings, then on other types.
	print(string_in_string("a", ["a"]), string_in_string(&"a", "a"), string_in_string("a", PackedStringArray(["a"])), string_in_string("b", "abc"))
