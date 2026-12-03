# The player: values set in the inspector (main.tscn overrides them), a
# setter that animations and tweens drive, signals main.tscn connects in the
# editor, and an RPC.
class_name Player
extends Node2D

signal exploded(power: int)
signal health_changed(old_value: int, new_value: int)

enum Facing { LEFT, RIGHT, UP, DOWN }

@export var speed := 10.0
@export var nickname := "Nobody"
@export var stats: Stats
@export var facing := Facing.LEFT
@export var weights: Array[int] = []
@export var target: Node
@export_node_path("Node") var target_path: NodePath
@export_range(0, 100) var health := 50:
	set(value):
		var old := health
		health = TourMath.clamp_health(value, 100)
		if is_node_ready():
			print("player: health %d -> %d" % [old, health])
			health_changed.emit(old, health)

var beats: Array[int] = []


func _ready() -> void:
	add_to_group("players")
	print("player: ready as %s, speed %.1f, facing %s, weights %s" % [nickname, speed, Facing.keys()[facing], weights])
	print("player: stats %s" % stats.describe())


func on_beat(beat: int) -> void:
	beats.append(beat)
	print("player: beat %d" % beat)


func explode(power: int) -> void:
	exploded.emit(power)


@rpc("any_peer", "call_local")
func ping(value: int) -> void:
	print("player: ping %d from peer %d" % [value, multiplayer.get_remote_sender_id()])
