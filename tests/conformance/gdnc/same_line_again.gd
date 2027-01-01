# The same lines run again and again with something else each time: objects of
# other classes, with another script or none since the last run, and freed.
# Whatever compiled code remembers at a line must still hold for the next run.
class Plain extends Node2D:
	signal hit(value)
	var points := 1
	var loose = "plain"

	func act(value: int) -> int:
		return value + points

	func heard(value) -> void:
		print("plain heard ", value)


class Child extends Plain:
	func act(value: int) -> int:
		return value * 100


class Hooked extends Node2D:
	func _get(property: StringName) -> Variant:
		if property == &"rotation" or property == &"points" or property == &"loose":
			return 7.0
		return null

	func _set(property: StringName, value: Variant) -> bool:
		if property == &"rotation" or property == &"points":
			print("_set ", property, " ", value)
			return true
		return false


class Unlike extends Node2D:
	signal hit
	var loose := 2.5
	var points := "text"

	func act(value: Variant) -> String:
		return "unlike %s" % value


func typed_property(node: Node2D) -> float:
	node.rotation = 1.0
	return node.rotation


func typed_call(node: Node2D) -> String:
	node.set_position(Vector2(3, 4))
	return "%s %s" % [node.get_position(), node.get_child_count()]


func typed_member(plain: Plain) -> Variant:
	plain.points += 1
	return [plain.points, plain.loose, plain.act(5)]


func loose_member(value) -> Variant:
	return value.loose


func loose_set(value) -> Variant:
	value.points = 6
	return value.points


func loose_call(value) -> Variant:
	return value.act(2)


func loose_size(value) -> Variant:
	return value.size()


func loose_field(value) -> Variant:
	return value.x


func loose_first(value) -> Variant:
	return value[0]


func loose_add(value) -> Variant:
	return value + value


func loose_loop(value) -> int:
	var count := 0
	for item in value:
		count += 1
	return count


func kinds(value) -> String:
	return "%s %s %s %s %s" % [value is Node, value is Node2D, value is Plain, value is Child, value is Array]


func cast(value: Object) -> String:
	return "%s %s" % [(value as Plain) != null, (value as Node2D) != null]


func made_of(script: GDScript) -> String:
	var made: Node2D = script.new()
	var shown := "%s %s" % [made is Plain, made.get("loose")]
	made.free()
	return shown


func signal_count(node: Object) -> int:
	return node.get_signal_connection_list("hit").size() if node.has_signal("hit") else -1


func use(node: Node2D) -> void:
	print("  ", typed_property(node), " ", typed_call(node), " ", kinds(node), " ", cast(node), " ", signal_count(node))


func test() -> void:
	for turn in 2:
		print("turn ", turn)
		# Other classes and scripts, one after the other.
		var nodes: Array[Node2D] = [Node2D.new(), Plain.new(), Sprite2D.new(), Hooked.new(), Child.new(), Unlike.new()]
		for node in nodes:
			use(node)
		for node in [nodes[1], nodes[4], nodes[1]]:
			print(typed_member(node))
		for node in [nodes[1], nodes[3], nodes[5], nodes[4]]:
			print(loose_member(node), " ", loose_set(node) if not node is Unlike else node.points)
		for node in [nodes[1], nodes[5], nodes[4], nodes[1]]:
			print(loose_call(node))
		# One object, its script replaced between the runs.
		var one: Node2D = nodes[0]
		for script: GDScript in [Plain, Hooked, null, Child, Unlike, null, Plain]:
			one.set_script(script)
			use(one)
			if script != null:
				print("  ", loose_member(one), " ", loose_call(one) if one.has_method("act") else "none")
		# Its signal, connected, then with the script gone and back.
		var plain: Plain = nodes[1]
		plain.hit.connect(plain.heard)
		plain.hit.emit(turn)
		print(signal_count(plain))
		plain.hit.disconnect(plain.heard)
		plain.hit.emit(turn)
		print(signal_count(plain))
		# Untyped values of every kind at one line.
		for value in [[1, 2], PackedInt32Array([1]), {0: 1, 1: 2, 2: 3}, PackedStringArray(["a", "b"]), [3]]:
			print(loose_size(value), " ", loose_first(value), " ", loose_loop(value), " ", kinds(value))
		for value in [Vector2(1, 2), Vector3i(3, 4, 5), Quaternion(), Vector2i(6, 7), Vector2(8, 9)]:
			print(loose_field(value))
		for value in [1, 1.5, "a", Vector2(1, 2), [1], PackedByteArray([1]), 2]:
			print(loose_add(value))
		for script: GDScript in [Plain, Child, Unlike, Hooked, Plain]:
			print(made_of(script))
		# A line that ran with an object, then with it freed, then with another.
		var gone: Array = nodes.duplicate()
		for node in nodes:
			node.free()
		print(is_instance_valid(gone[1]), " ", gone[1] == null)
		var again := Plain.new()
		use(again)
		print(typed_member(again), " ", loose_member(again), " ", loose_call(again))
		again.free()
