# Copies of Strings, StringNames, NodePaths and packed arrays, which compiled
# code reference-counts itself (add_shared_reference() in
# bridge/src/gdnc_runtime.h): a changed String or packed array copies its
# data first where the engine would, and values outlive the variables,
# containers and calls they came from.
var kept_text := ""
var kept_names: Array[StringName] = []


func keep(text: String, name: StringName) -> void:
	kept_text = text
	kept_names.append(name)


func make_text(i: int) -> String:
	var text := "item %d" % i
	return text


func test() -> void:
	var a := "text"
	var b := a
	b += "!"
	print(a, " ", b)

	var untyped_a = "shared"
	var untyped_b = untyped_a
	untyped_b = untyped_b.to_upper()
	print(untyped_a, " ", untyped_b)

	var p := PackedInt32Array([1, 2])
	var q := p
	q.append(3)
	var r := p.duplicate()
	r.append(4)
	print(p, " ", q, " ", r)

	var names: Array[StringName] = [&"idle", &"walk"]
	var paths: Array[NodePath] = [^"a/b", ^"c:d"]
	var copies := []
	for i in 50:
		copies.append(names[i % 2])
		copies.append(paths[i % 2])
		copies.append(make_text(i))
	copies.resize(6)
	names.clear()
	paths.clear()
	print(copies)

	var by_name := {}
	for i in 10:
		by_name[make_text(i)] = StringName(make_text(i))
	for i in 5:
		by_name.erase(make_text(i))
	print(by_name.keys(), " ", by_name.values())

	for i in 3:
		keep(make_text(i), StringName("name_%d" % i))
	print(kept_text, " ", kept_names)

	var empty := ""
	var empty_copy := empty
	var empty_name := &""
	var empty_path := NodePath()
	print(empty_copy.is_empty(), " ", empty_name.is_empty(), " ", empty_path.is_empty(), " ", [empty, empty_name, empty_path])
