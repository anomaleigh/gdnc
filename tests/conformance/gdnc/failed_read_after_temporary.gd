# A failed read by key, after a container made in the same statement. Godot
# clears its temporaries only at the statement's end, so the read may be
# given the slot that holds the container: on an untyped base it writes null
# there, in a release build too (OPCODE_GET_KEYED); on a typed Dictionary it
# leaves what the slot held (OPCODE_GET_KEYED_VALIDATED).
func same(value):
	return value


func show(value) -> String:
	return str(value)


func untyped_base(d, list, text, vector, nothing) -> void:
	print(show([1]), show(same(d)["missing"]))
	print(show([1]), show(d["missing"]))
	print(show({2: 3}), show(list[99]))
	print(show(PackedInt32Array([4])), show(list[-99]))
	print(show([5, 6]), show(text[99]))
	print(show([7]), show(vector["w"]))
	print(show([8]), show(vector[7]))
	print(show([9]), show(nothing["k"]))
	print(show([10]), show(nothing[0]))


func in_containers(d, list) -> void:
	print({"k": [1, 2], "f": d["missing"]})
	print([[3], list[99]])
	print(show([4] if list else 0), show(same([4]) == d["missing"]))


func with_int_key(d, list, key: int) -> void:
	print(show([1]), show(d[key]))
	print(show([2]), show(list[key]))


func dictionary_base(d: Dictionary, key) -> void:
	print(show([1]), show(d["missing"]))
	print(show([2]), show(d[key]))
	print([[3], d["missing"]])


func twice(n: int) -> int:
	return n * 2


func typed_values(i: Dictionary[String, int], f: Dictionary[String, float], s: Dictionary[String, String], a: Dictionary[String, Array], v: Dictionary[int, Vector2], key: String, n: int) -> void:
	print(show(twice(n)), " ", show(i["missing"]))
	print(show(twice(n)), " ", show(i[key]))
	print(show(n * 1.5), " ", show(f["missing"]))
	print(show("x" + key), " ", show(s["missing"]))
	print(show([1]), " ", show(a["missing"]))
	print(show(Vector2(n, n)), " ", show(v[99]))
	print(i["missing"] + 1)
	var t := i["missing"]
	print(t)
	t = n
	t = i["gone"]
	print(t)


func named(value) -> String:
	return "<%s %s>" % [type_string(typeof(value)), value]


# Typed temporaries nothing was put in yet hold their type's empty value.
func never_set(s: Array[String], n: Array[StringName], p: PackedStringArray, d: Array[Dictionary], paths: Dictionary[int, NodePath], c: Dictionary[int, Callable], i: int) -> void:
	print(named(s[i]), " ", named(n[i]), " ", named(paths[i]), " ", named(c[i].is_null()), " ", named(d[i]))
	print(p[i] + "tail")
	var t := p[i]
	print(named(t))


func into_variables(d, list) -> void:
	var a = [1]
	a = d["missing"]
	print(a)
	var b = [2]
	b = list[99]
	print(b)


func void_result(list) -> void:
	var x = list.clear(1) # Two errors apply: Godot reports the missing return value.
	print(x)


func test():
	untyped_base({"a": 1}, [1], "text", Vector2(1, 2), null)
	in_containers({"a": 1}, [1])
	with_int_key({"a": 1}, [1], 50)
	dictionary_base({"a": 1}, "gone")
	typed_values({"a": 1}, {"a": 1.0}, {"a": "a"}, {"a": []}, {1: Vector2.ONE}, "zz", 21)
	never_set(["a"], [&"b"], PackedStringArray(["c"]), [{}], {1: ^"a"}, {1: test}, 99)
	into_variables({"a": 1}, [1])
	void_result([])
