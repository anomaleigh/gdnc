# An enemy scene (enemy.tscn); boss.tscn inherits it.
extends Node

signal defeated(kind: String)

@export var kind := "grunt"
@export var points := 10

var alert_level := 0


func _enter_tree() -> void:
	add_to_group("enemies")


func alert(level: int) -> void:
	alert_level = level
	print("enemy %s: alert %d" % [kind, level])


func defeat() -> void:
	defeated.emit(kind)
	Events.scored.emit(points, kind)
	queue_free()
