# Dictionary reads with String keys, which compiled code makes in the
# engine's memory (gdnc::dictionary_element(), hashing as String::hash()):
# [], get() with and without a default, has(), `in` and for loops; keys
# found and missing, the empty String, text beyond Latin-1, long keys,
# String keys beside StringName keys of the same text (equal in the
# engine's comparison), typed Dictionaries, untyped values holding them, a
# large table, and the error of a missing key.
func test():
	var d := {}
	for i in 200:
		d["key_%d" % i] = i
	d[""] = "empty"
	d["ü"] = "u umlaut"
	d["€ ✓ 🙂"] = "wide"
	d["x".repeat(500)] = "long"
	d[&"name"] = "a StringName key"
	d["text"] = "a String key"
	print(d["key_0"], " ", d["key_199"], " ", d.get("key_200"), " ", d.get("key_5", -1), " ", d.get("nope", -1), " ", d.has("key_7"), " ", d.has("key_x"))
	print(d[""], " ", d["ü"], " ", d["€ ✓ 🙂"], " ", d["x".repeat(500)], " ", d.has("x".repeat(499)), " ", "ü" in d, " ", "u" in d)
	print(d["name"], " ", d.has("name"), " ", d.get("name", "-"), " ", d[&"text"], " ", d.has(&"text"))
	var built := "key_" + str(42)
	print(d[built], " ", d.get(built.to_upper(), "upper missing"))
	var total := 0
	for i in 300:
		total += d.get("key_%d" % i, 1000)
	print(total)

	var untyped = d
	var key = "key_3"
	print(untyped[key], " ", untyped.get(key), " ", untyped.has(key), " ", untyped.get("zzz", "default"))

	var typed: Dictionary[String, int] = {"a": 1, "b": 2}
	var typed_name: Dictionary[StringName, int] = {&"a": 1}
	var typed_int: Dictionary[int, int] = {1: 1}
	print(typed["a"], " ", typed.get("c", 0), " ", typed.has("b"), " ", typed_name.get("a", -1), " ", typed_name.has("a"), " ", typed_int.has("1"))

	var keys := []
	for k in {"one": 1, &"two": 2, "three": 3}:
		keys.append(k)
	print(keys)
	var frozen := {"k": "v"}
	frozen.make_read_only()
	print(frozen["k"], " ", frozen.get("j", "none"))
	print(d["missing"])
