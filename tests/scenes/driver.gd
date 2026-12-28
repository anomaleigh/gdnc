# Opens one file of a project (GDNC_ITEM), uses it as a player might, and
# prints what it holds: tools/scenes_check.py compares the runs.
extends Node

const KEYS: Array[Key] = [KEY_ENTER, KEY_SPACE, KEY_RIGHT, KEY_LEFT, KEY_UP, KEY_DOWN, KEY_W, KEY_A, KEY_S, KEY_D, KEY_E, KEY_TAB, KEY_ESCAPE]


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	run.call_deferred()


func run() -> void:
	reparent(get_tree().root)
	get_tree().current_scene = null
	seed(1)
	var item := OS.get_environment("GDNC_ITEM")
	var loaded = load(item)
	print("loaded ", describe(loaded, 0))
	if loaded is PackedScene:
		await scene(loaded.instantiate())
	elif loaded is Script:
		await script(loaded)
	elif loaded is Resource:
		values(loaded)
	print("done")
	var until := Time.get_ticks_msec() + int(OS.get_environment("GDNC_LINGER")) * 1000
	while Time.get_ticks_msec() < until:
		OS.delay_msec(10)
		await get_tree().process_frame
	get_tree().quit()


func frames(count: int) -> void:
	for i in count:
		await get_tree().process_frame


func scene(node: Node) -> void:
	if node == null:
		return
	get_tree().root.add_child(node)
	if is_instance_valid(node) and node.get_parent() == get_tree().root:
		get_tree().current_scene = node
	await frames(5)
	print("--- shown")
	dump(node)
	if is_instance_valid(node):
		var pressed := 0
		for button: Variant in node.find_children("*", "BaseButton", true, false):
			if pressed == 40 or not is_instance_valid(node):
				break
			if not is_instance_valid(button) or not button.is_inside_tree() or not button.is_visible_in_tree() or button.disabled:
				continue
			pressed += 1
			print("press ", get_tree().root.get_path_to(button))
			if button.toggle_mode:
				button.button_pressed = not button.button_pressed
			else:
				button.pressed.emit()
			await frames(2)
	for key in KEYS:
		for down: bool in [true, false]:
			var event := InputEventKey.new()
			event.keycode = key
			event.physical_keycode = key
			event.pressed = down
			Input.parse_input_event(event)
			await frames(2)
	for at: Vector2 in [Vector2(100, 100), Vector2(400, 300), Vector2(600, 200)]:
		for down: bool in [true, false]:
			var click := InputEventMouseButton.new()
			click.button_index = MOUSE_BUTTON_LEFT
			click.position = at
			click.global_position = at
			click.pressed = down
			Input.parse_input_event(click)
			await frames(2)
	await frames(20)
	print("--- used")
	dump(node)
	if is_instance_valid(node):
		node.queue_free()
	await frames(3)
	print("--- freed")


func script(loaded: Script) -> void:
	for constant in loaded.get_script_constant_map():
		print("const ", constant, " = ", describe(loaded.get_script_constant_map()[constant], 1))
	if not loaded.can_instantiate():
		print("no instance")
		return
	for method in loaded.get_script_method_list():
		if method.name == &"_init" and method.args.size() > method.default_args.size():
			print("needs arguments")
			return
	var made: Variant = loaded.new()
	if made == null:
		print("none made")
		return
	values(made)
	if made is Node:
		get_tree().root.add_child(made)
		await frames(3)
		if is_instance_valid(made):
			values(made)
	var called := {}
	for method in loaded.get_script_method_list():
		if not is_instance_valid(made):
			print("freed")
			return
		if method.name.begins_with("_") or method.name.begins_with("@") or called.has(method.name) or method.args.size() > method.default_args.size():
			continue
		called[method.name] = true
		print("call ", method.name)
		print("  = ", describe(made.call(method.name), 1))
	await frames(5)
	if is_instance_valid(made):
		values(made)
		if made is Node:
			made.queue_free()
		elif not made is RefCounted:
			made.free()
	await frames(3)


var dumped := 0


func dump(node: Variant) -> void:
	if not is_instance_valid(node):
		print("freed")
		return
	dumped = 0
	dump_node(node, 0)


func dump_node(node: Node, depth: int) -> void:
	dumped += 1
	if dumped > 600:
		return
	var place := ""
	if node is Control:
		place = str(" ", node.position, " ", node.size, " ", node.visible)
	elif node is Node2D or node is Node3D:
		place = str(" ", node.transform, " ", node.visible)
	var text := str(" ", node.text.left(80)) if node is Label or node is Button else ""
	print("  ".repeat(depth), node.name, ": ", describe(node, 9), place, text)
	if node.get_script() != null:
		values(node)
	for child in node.get_children():
		dump_node(child, depth + 1)


func values(object: Object) -> void:
	for property in object.get_property_list():
		if property.usage & PROPERTY_USAGE_SCRIPT_VARIABLE:
			print("    .", property.name, " = ", describe(object.get(property.name), 1))
	if object is Resource:
		for property in object.get_property_list():
			if property.usage & PROPERTY_USAGE_STORAGE and not property.usage & PROPERTY_USAGE_SCRIPT_VARIABLE and property.name != "script":
				print("    ", property.name, " = ", describe(object.get(property.name), 2))


func describe(value: Variant, depth: int) -> String:
	match typeof(value):
		TYPE_NIL:
			return "null"
		TYPE_OBJECT:
			if not is_instance_valid(value):
				return "<freed or null>"
			if value is Script:
				return str("<Script ", value.resource_path, ">")
			var attached: Variant = value.get_script()
			var text := str("<", value.get_class(), " ", attached.resource_path if attached is Script else "", ">")
			if value is Resource:
				text += value.resource_path
				if depth < 2 and attached is Script:
					for property in value.get_property_list():
						if property.usage & PROPERTY_USAGE_SCRIPT_VARIABLE:
							text += str(" ", property.name, "=", describe(value.get(property.name), depth + 1))
			return text
		TYPE_ARRAY:
			if depth > 3:
				return str("[", value.size(), "]")
			var parts := []
			for element in value.slice(0, 20):
				parts.append(describe(element, depth + 1))
			return str("[", value.size(), ": ", ", ".join(parts), "]")
		TYPE_DICTIONARY:
			if depth > 3:
				return str("{", value.size(), "}")
			var parts := []
			for key in value.keys().slice(0, 20):
				parts.append(describe(key, depth + 1) + ": " + describe(value[key], depth + 1))
			return str("{", value.size(), ": ", ", ".join(parts), "}")
		TYPE_CALLABLE, TYPE_SIGNAL, TYPE_RID:
			return type_string(typeof(value))
		_:
			return str(value).left(300)
