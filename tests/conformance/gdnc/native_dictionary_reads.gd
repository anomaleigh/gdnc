# Dictionary reads with int and StringName keys, which compiled code makes in
# the engine's memory (gdnc::dictionary_element()): [] and .name, get() with
# and without a default, has(), and for loops; keys found and missing, int
# beside float keys, a StringName looking up a String key (equal in the
# engine's comparison), typed Dictionaries (validated keys stay with the
# engine), a large table, mixed keys iterated, a read-only Dictionary, and
# the error of a missing key.
func test():
	var d := {}
	for i in range(-5, 50):
		d[i * 3] = i
	d[&"walk"] = "walking"
	d["text"] = "a String key"
	d[2.0] = "float two"
	d[&""] = "empty name"
	print(d[0], " ", d[-15], " ", d[147], " ", d.get(1), " ", d.get(1, "none"), " ", d.get(6, "none"), " ", d.has(3), " ", d.has(4))
	print(d[&"walk"], " ", d.walk, " ", d.get(&"run", "no run"), " ", d.has(&"walk"), " ", d.has(&"run"))
	print(d[&"text"], " ", d.has(&"text"), " ", d.get(&"text"), " ", d.text, " ", d.has(2), " ", d[2.0], " ", d.has(2.0), " ", d[&""])
	var big := {}
	for i in 5000:
		big[i * 37] = i
	var total := 0
	for i in 6000:
		total += big.get(i * 37, -1) + (1 if big.has(i * 37 + 1) else 0)
	print(total)
	var typed_int: Dictionary[int, String] = {1: "one", 2: "two"}
	var typed_name: Dictionary[StringName, int] = {&"a": 1, &"b": 2}
	var typed_text: Dictionary[String, int] = {"x": 10}
	print(typed_int[1], " ", typed_int.get(3, "-"), " ", typed_int.has(2), " ", typed_name[&"b"], " ", typed_name.get(&"c", 0), " ", typed_text[&"x"], " ", typed_text.has(&"x"))
	var keys := []
	var sum := 0
	for key in d:
		keys.append(key)
	for key in big:
		sum += key
	print(keys.size(), " ", keys[0], " ", keys[-1], " ", sum)
	var frozen := {1: "a", &"k": "b"}
	frozen.make_read_only()
	print(frozen[1], " ", frozen.k, " ", frozen.get(5, "z"), " ", frozen.has(&"k"))
	var nested := {&"inner": {7: "seven"}}
	print(nested.inner[7], " ", nested[&"inner"].get(8, "eight?"))
	var empty := {}
	print(empty.get(1, "nothing"), " ", empty.has(&"x"))
	for key in empty:
		print("never")
	print(d[1000])
