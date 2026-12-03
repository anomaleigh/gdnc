# Spawns enemies from scenes, as a level would.
extends Node

const ENEMY := preload("res://enemy.tscn")

@export var boss_scene: PackedScene
@export var count := 2

var spawned: Array[Node] = []


func spawn_all() -> void:
	for i in count:
		var enemy := ENEMY.instantiate()
		enemy.name = "Enemy%d" % i
		enemy.points = 10 * (i + 1)
		add_child(enemy)
		spawned.append(enemy)
	var boss := boss_scene.instantiate()
	add_child(boss)
	spawned.append(boss)
	print("spawner: %d enemies, %d in group" % [spawned.size(), get_tree().get_nodes_in_group("enemies").size()])
