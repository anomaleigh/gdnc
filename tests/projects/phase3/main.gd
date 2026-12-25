# The main scene: uses everything above and prints what it sees, so the
# interpreted and compiled runs can be compared line by line.
extends Node

@export var starting_gold := 0

var inventory: Inventory
var events := []


func _ready() -> void:
	print("main ready, gold ", starting_gold)
	GameState.score_changed.connect(_on_score_changed)
	var bonus := 5 # Captured by the lambda below.
	GameState.score_changed.connect(func(score: int): events.append("lambda %d+%d" % [score, bonus]))

	inventory = Inventory.starter()
	inventory.changed.connect(_on_changed)
	print(inventory.add(Item.new("shield", 7)), " ", inventory.add(Item.new("bow", 12)), " ", inventory.add(Item.new("axe", 3)))
	print("count ", inventory.count, " capacity ", inventory.capacity, " total ", inventory.total())
	inventory.capacity = 50
	print("capacity clamped to ", inventory.capacity)
	print(Item.describe_all(inventory.items))
	print("items made ", Item.made, ", inventories ", Inventory.created)

	var potion := Item.new("potion", 2)
	potion.tag_consumable = true
	print(potion.tag_consumable, " ", potion.tag_magic, " ", potion.get("tag_consumable"))
	print(potion is Item, " ", inventory is Inventory, " ", (potion as Resource) is Item)
	var maybe = potion
	var as_inventory = maybe as Inventory
	print(as_inventory == null)

	var script = load("res://item.gd")
	var dynamic_item = script.new("gem", 50)
	print(dynamic_item, " ", dynamic_item.title)
	print(Item.made)

	GameState.score = 40
	GameState.score += 80
	GameState.note("score %d" % GameState.score)
	GameState.note("events %d" % events.size())
	print(GameState.log_lines, " max ", GameState.MAX_SCORE)
	print(events)

	var actors: Array[Actor] = [Actor.new(), Enemy.new("orc")]
	for actor in actors:
		print(actor.greet(), " ", actor is Enemy)

	# The scripts' class names, as the engine sees them.
	var classes := PackedStringArray()
	for class_script: Script in [Item, Inventory, load("res://game_state.gd")]:
		classes.append("%s:%s" % [class_script.get_global_name(), class_script.get_instance_base_type()])
	print(classes)
	# The project's global class list. An export keeps only the entries of
	# files it contains; the GDNC export plugin skips the .gd files rather
	# than filtering them out, so their entries stay.
	var global_classes := PackedStringArray()
	for entry: Dictionary in ProjectSettings.get_global_class_list():
		global_classes.append("%s=%s" % [entry["class"], entry["path"]])
	global_classes.sort()
	print(global_classes)
	# The call stack, which release exports keep too (project.godot turns
	# always_track_call_stacks on for them).
	print(call_stack())

	# Interpreted code, as a mod's, using a compiled class (docs/modding.md).
	var mod := GDScript.new()
	mod.source_code = "extends RefCounted\nstatic func run(items: Array) -> String:\n\tvar item_class = load(\"res://item.gd\")\n\titem_class.made += 1\n\treturn \"%s %s %d\" % [item_class.describe_all(items), is_instance_of(items[0], item_class), item_class.made]\n"
	print(mod.reload(), " ", mod.run(inventory.items))
	# A node found by its class name.
	add_child(Marker.new())
	print(find_children("*", "Marker", false, false).size())

	# Resources their own scripts preload.
	var named := OwnResource.new()
	named.power = 2
	print(named.power, " ", named.seen.size(), " ", OwnResource.constants(), " ", OwnResource.BASE.power)
	print(load("res://own_resource/stats_user.gd").use())
	var first: Resource = load("res://own_resource/first.tres")
	print(first.constants(), " ", first.get_script().BASE == first)

	# _ready is a coroutine from here: it resumes on the next frame.
	await get_tree().process_frame
	print("after a frame, score ", GameState.score)
	print(call_stack())
	get_tree().quit()


func _on_changed(item: Item, count: int) -> void:
	events.append("added %s, now %d" % [item.title, count])


func _on_score_changed(score: int) -> void:
	events.append("score %d" % score)


func call_stack() -> PackedStringArray:
	var frames := PackedStringArray()
	for frame: Dictionary in get_stack():
		frames.append("%s:%d" % [frame["function"], frame["line"]])
	return frames
