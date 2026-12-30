# Operations compiled code makes natively that no other test holds together:
# a Dictionary's String key read and written as `.name` (and a StringName key
# with a String), in untyped and typed Dictionaries, with keys whose hashes are
# equal but not their text; a plain value written to a property by name; `is`
# and `as` with engine classes and scripts, of objects with no script, another
# script, or a script their class cannot run; and load() of a file loaded
# before, missing, and given as a StringName.
class Walker extends Node2D:
	var speed := 1.5


class Runner extends Walker:
	var boost := 2


class Sizer extends Control:
	pass


func dictionaries() -> void:
	var texts := {"a": 1, "b": 2.5}
	texts.a += 1
	texts.b = "text"
	texts.c = Vector2(1, 2)
	print(texts, " ", texts.a, " ", typeof(texts.keys()[0]), " ", typeof(texts.keys()[2]))
	var names := {&"a": 1}
	names["a"] += 5
	names["b"] = true
	print(names, " ", names.a, " ", names.has("a"), " ", names.get("b"), " ", typeof(names.keys()[0]))
	var both := {"x": 1}
	both[&"x"] = 2
	print(both, " ", both.size(), " ", both.x, " ", &"x" in both, " ", both.get(&"y", "none"))
	var parsed = JSON.parse_string('{"x": 1, "y": {"z": [1, 2]}}')
	parsed.x += parsed.y.z[1]
	parsed.y.z = 7
	print(parsed)
	# djb2 gives "bA" and "ab" the same hash: 33 * 'b' + 'A' == 33 * 'a' + 'b'.
	var hashes := {"bA": 1, "x": 3}
	print("bA".hash() == "ab".hash(), " ", hashes.has(&"ab"), " ", hashes.has(&"bA"), " ", hashes.get(&"ab", "none"))
	hashes.ab = 2
	print(hashes, " ", hashes.bA, " ", hashes.ab)
	hashes.bA = 9
	print(hashes, " ", hashes.size())


func typed_dictionaries() -> void:
	var texts: Dictionary[String, int] = {"a": 1}
	texts.a += 1
	texts.b = 5
	texts[&"a"] += 1
	print(texts, " ", texts.a, " ", texts.has(&"b"), " ", texts.get(&"c", -1), " ", typeof(texts.keys()[1]))
	var names: Dictionary[StringName, float] = {&"a": 1.0}
	names["a"] += 1
	names["b"] = 3
	print(names, " ", names["a"], " ", names.has("b"), " ", names.get("c", -1.0), " ", typeof(names.keys()[1]))
	var frozen := {"a": 1}
	frozen.make_read_only()
	print(frozen.a)


func missing_name(values) -> void:
	print(values.missing)
	print("not reached in debug")


func properties() -> void:
	var node = Walker.new()
	var flag := true
	var count := 3
	node.rotation = 0.5
	node.rotation = count
	node.visible = not flag
	node.position = Vector2(count, 2)
	node.modulate = Color.RED
	node.z_index = count + 1
	node.name = "walker"
	node.speed = count
	print(node.rotation, " ", node.visible, " ", node.position, " ", node.modulate, " ", node.z_index, " ", node.name, " ", node.speed)
	node.free()
	var point = Vector2(1, 2)
	point.x = count
	point.y = 0.25
	print(point)


func kinds(value: Variant) -> void:
	print([value is Object, value is Node, value is CanvasItem, value is Control, value is Resource, value is Script, value is GDScript], [value is Walker, value is Runner, value is Sizer])
	var control := value as Control
	var item := value as CanvasItem
	var walker := value as Walker
	print(control != null, " ", item != null, " ", walker != null)


func type_tests() -> void:
	var nodes := [Node.new(), Node2D.new(), Walker.new(), Runner.new(), Sizer.new(), Control.new()]
	for pass_ in 2: # The second time, each place has met every class.
		for node in nodes:
			kinds(node)
	for node: Node in nodes:
		print(node is Walker, " ", node is Node2D, " ", node is Sizer, " ", node is BaseButton)
		node.free()
	kinds(RefCounted.new())
	kinds(Gradient.new())
	kinds(get_script())
	kinds(null)
	var nothing: Node = null
	print(nothing is Node, " ", nothing is Walker, " ", nothing as Node2D)


# A script whose class the object is not runs no instance on it.
func unfit_script() -> void:
	var node := Node.new()
	node.set_script(Walker)
	print(node is Walker, " ", node as Walker)
	node.free()


func freed_type_test() -> void:
	var node := Node.new()
	node.free()
	print(node is Control)


func loads() -> void:
	var path := "res://gdnc/by_name_and_type_tests.gd"
	for i in 3:
		print(load(path) == get_script())
	print(load(&"res://gdnc/by_name_and_type_tests.gd") == get_script())
	# The reference load() returns is counted once: held, then let go.
	ResourceSaver.save(Gradient.new(), "user://by_name_and_type_tests.tres")
	var held = load("user://by_name_and_type_tests.tres")
	var again = load("user://by_name_and_type_tests.tres")
	print(held is Gradient, " ", again == held, " ", held.get_reference_count())
	var watch: WeakRef = weakref(held)
	held = null
	print(watch.get_ref() != null)
	again = null
	print(watch.get_ref() == null)


func load_missing() -> void:
	print(load("res://gdnc/no_such_file.tres") == null)


func test():
	dictionaries()
	typed_dictionaries()
	missing_name({"other": 1})
	properties()
	type_tests()
	unfit_script()
	freed_type_test()
	loads()
	load_missing()
