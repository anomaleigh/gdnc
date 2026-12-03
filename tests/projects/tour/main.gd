# Runs the tour in a fixed order and prints what happens, then quits. Every
# step is deterministic: the animation and tween are stepped by hand, threads
# are waited for, and nothing prints an object id or a time.
extends Node

@onready var player: Player = $Player
@onready var animation: AnimationPlayer = $AnimationPlayer
@onready var spawner: Node = %Spawner
@onready var marker: Node = $Marker

var explosions: Array[int] = []
var thread_results: Array[int] = []
var results_lock := Mutex.new()


func _ready() -> void:
	print("main: ready; settings: %s" % Settings.describe())
	print("main: %s" % marker.mark())
	# Node exports resolve once the whole scene is in, not in the player's _ready().
	print("main: player target %s, by path %s" % [player.target.name, player.get_node(player.target_path).name])
	await scenes_and_groups()
	editor_signals()
	animation_and_tween()
	threads()
	rpcs()
	resources_and_files()
	await awaits()
	print("main: total score %d, explosions %s, beats %s" % [Events.total, explosions, player.beats])
	print("tour: done")
	get_tree().quit()


func scenes_and_groups() -> void:
	spawner.spawn_all()
	get_tree().call_group("enemies", "alert", 2)
	var defeated: Array[String] = []
	for enemy: Node in spawner.spawned:
		enemy.defeated.connect(func(kind: String) -> void: defeated.append(kind))
		enemy.defeat()
	await get_tree().process_frame
	print("main: defeated %s, left in group %d" % [defeated, get_tree().get_nodes_in_group("enemies").size()])


# main.tscn connects these in the editor: one with a bound argument, one
# shot.
func editor_signals() -> void:
	player.explode(3)
	player.explode(4)
	print("main: connected to exploded: %d" % player.exploded.get_connections().size())


func _on_player_exploded(power: int, bonus: int) -> void:
	explosions.append(power + bonus)
	print("main: explosion %d (+%d)" % [power, bonus])


func _on_player_health_changed(old_value: int, new_value: int) -> void:
	print("main: health changed once, %d -> %d" % [old_value, new_value])


func animation_and_tween() -> void:
	# main.tscn sets the player to manual processing, so it moves only here.
	animation.play("pulse")
	for step in 5:
		animation.advance(0.25)
	print("main: animation at %.2f, health %d" % [animation.current_animation_position, player.health])
	var tween := create_tween()
	tween.pause()
	tween.tween_property(player, "health", 11, 1.0).from(3)
	tween.tween_method(func(value: float) -> void: print("main: tween method %.2f" % value), 0.0, 1.0, 0.5)
	tween.tween_callback(player.on_beat.bind(9))
	for step in 7:
		tween.custom_step(0.25)
	print("main: tween done, health %d, running %s" % [player.health, tween.is_running()])


func threads() -> void:
	var thread := Thread.new()
	thread.start(sum_to.bind(1000))
	var sum: int = thread.wait_to_finish()
	var group := WorkerThreadPool.add_group_task(square_into_results, 8)
	WorkerThreadPool.wait_for_group_task_completion(group)
	thread_results.sort()
	print("main: thread sum %d, squares %s" % [sum, thread_results])


func sum_to(limit: int) -> int:
	var total := 0
	for i in range(1, limit + 1):
		total += i
	return total


func square_into_results(index: int) -> void:
	results_lock.lock()
	thread_results.append(index * index)
	results_lock.unlock()


func rpcs() -> void:
	player.rpc("ping", 1)
	player.rpc_id(1, "ping", 2)
	player.ping.rpc(3)


func resources_and_files() -> void:
	var copy: Stats = player.stats.duplicate()
	copy.max_health = 99
	copy.tags.append("saved")
	var path := "user://tour_stats.tres"
	print("main: save %s" % error_string(ResourceSaver.save(copy, path)))
	var loaded: Stats = ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE)
	print("main: loaded %s, is Stats %s" % [loaded.describe(), loaded is Stats])
	# duplicate() is shallow: the tags array is shared.
	print("main: original after a shallow duplicate: %s" % player.stats.describe())
	var file := FileAccess.open("user://tour.json", FileAccess.WRITE)
	file.store_string(JSON.stringify({"nickname": player.nickname, "beats": player.beats}))
	file.close()
	var data: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("user://tour.json"))
	print("main: json %s" % [data])
	print("main: average %.2f" % TourMath.average([1.0, 2.0, 4.5]))


func awaits() -> void:
	var value: int = await delayed_double(21)
	print("main: awaited %d" % value)
	await get_tree().create_timer(0.01).timeout
	print("main: timer done")


func delayed_double(value: int) -> int:
	await get_tree().process_frame
	return value * 2
