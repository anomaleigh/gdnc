# Dictionary literals with entries, which compiled code makes in their target
# and fills with Dictionary::set(): mixed key and value types, a duplicate
# key (the last value wins, in the first key's place), nested literals, a
# literal that reads its own target, and literals as format() arguments.
func test():
	var name := "Godot"
	var count := 3
	var d := {name: count, 1: 1.5, Vector2i(1, 2): [count], &"tag": {count: name}, "Godot": "again"}
	print(d, " ", d.keys())
	var x: Variant = 1
	x = {x: x}
	x = {"inner": x}
	print(x)
	for i in 2:
		print("{a} {b}".format({a = name, b = i}), " ", "{a}".format({a = count + i}))
