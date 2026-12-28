# What a utility function gives when it is held as a value and called through
# it: the same value, of the same type, as called by its name. `str` wrote its
# String into the result as if that were a String: `numbers.map(str)` gave
# broken values, and using them crashed.


func show(what: String, value) -> void:
	print(what, " ", type_string(typeof(value)), " ", var_to_str(value))


func test() -> void:
	var texts: Array = [1, 2.5, "a", null, Vector2(1, 2)].map(str)
	for text in texts:
		show("mapped", text)
	print(",".join(range(3).map(str)))
	print(",".join([7].map(str)))
	var typed: Array[String] = []
	typed.assign(range(12).map(str))
	print(typed)
	var held: Callable = str
	for i in 3:
		var text = held.call(i, " of ", 3)
		show("called", text)
	show("callv", held.callv(["x", 1]))
	show("bound", held.bind("!").call("y"))
	var text_of: String = held.call("typed ", 4)
	print(text_of + text_of)
	var kept := {}
	for i in 4:
		kept[str(i)] = held.call(i)
	print(kept)
	show("max", max.call(1, 5, 3))
	show("min", min.call(1.5, 5, 3))
	print.call("printed ", 1)
	show("print", print.call("printed"))
	show("prints", prints.call("a", "b"))
	show("abs", [-1, 2.5].map(abs))
	show("absf", [-1.5].map(absf))
	show("absi", [-2].map(absi))
	show("sign", [-3, 4.5].map(sign))
	show("floor", [1.5, Vector2(1.5, 2.5)].map(floor))
	show("floori", [1.5].map(floori))
	show("roundi", [1.5].map(roundi))
	show("sqrt", [4.0, 9].map(sqrt))
	show("is_nan", [NAN, 1.0].map(is_nan))
	show("typeof", [1, "a", null].map(typeof))
	show("type_string", [1, 2, 4].map(type_string))
	show("var_to_str", [1, "a", [2]].map(var_to_str))
	show("str_to_var", ["1", "[2]"].map(str_to_var))
	show("var_to_bytes", [true].map(var_to_bytes))
	show("bytes_to_var", [var_to_bytes("b")].map(bytes_to_var))
	show("error_string", [0, 1].map(error_string))
	show("hash", [1].map(hash))
	show("nearest_po2", [5].map(nearest_po2))
	show("is_instance_valid", [null, self].map(is_instance_valid))
	show("weakref", weakref.call(self).get_ref() == self)
	show("lerp", lerp.call(1.0, 3.0, 0.5))
	show("clamp", clamp.call(5, 1, 3))
	show("wrap", wrap.call(5, 1, 3))
	show("snapped", snapped.call(5.3, 0.5))
	show("is_same", is_same.call(1, 1))
	show("len", ["abc", [1, 2]].map(len))
	show("char", [65, 66].map(char))
	show("ord", ["a", "b"].map(ord))
	show("range", [2, 3].map(range))
	show("Color8", Color8.call(255, 0, 0))
	show("reduce", [3, 9, 4].reduce(max))
	show("filter", [1.0, NAN].filter(is_nan).size())
