# Strings, StringNames, NodePaths, Arrays and Dictionaries passed to a
# compiled function whose parameter is never written go as the caller's own
# variable (ScriptEmitter::lends_argument()). The caller's variables must
# come out as GDScript leaves them: a parameter returned is copied, not
# moved out; a parameter written gets a copy; an Array or Dictionary changed
# through its parameter is changed for the caller too.
func same(text: String) -> String:
	return text


func same_untyped(value):
	return value


func reassigned(text: String) -> String:
	text += "!"
	return text


func appended(list: Array, value) -> int:
	list.append(value)
	return list.size()


func stored(dict: Dictionary, key, value) -> Dictionary:
	dict[key] = value
	return dict


func joined(a: String, b: String) -> String:
	return a + "/" + b


func upper(text: String) -> String:
	return text.to_upper()


func forwarded(text: String) -> String:
	return same(text) + same(text)


func countdown(list: Array, n: int) -> int:
	if n == 0:
		return list.size()
	return countdown(list, n - 1)


func names(name: StringName, path: NodePath) -> String:
	return str(name) + ":" + str(path)


func test():
	var text := "hello"
	print(same(text), " ", text)
	print(same_untyped(text), " ", text)
	print(reassigned(text), " ", text)
	print(joined(text, text), " ", text)
	print(upper(text), " ", text)
	print(forwarded(text), " ", text)
	var list := [1, 2]
	print(appended(list, 3), " ", list)
	var other := list
	print(appended(other, 4), " ", list, " ", other)
	print(countdown(list, 5), " ", list)
	var dict := {"a": 1}
	var returned := stored(dict, "b", 2)
	returned["c"] = 3
	print(dict, " ", returned, " ", is_same(dict, returned))
	var typed: Array[int] = [5, 6]
	print(appended(typed, 7), " ", typed)
	var name := &"node"
	var path := ^"a/b"
	print(names(name, path), " ", name, " ", path)
	for i in 3:
		var built := "x%d" % i
		print(same(built), " ", built)
