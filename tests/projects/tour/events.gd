# Autoload: a signal bus, as many games have.
extends Node

signal scored(points: int, by: String)

var total := 0


func _ready() -> void:
	scored.connect(_on_scored)


func _on_scored(points: int, by: String) -> void:
	total += points
	print("events: %s scored %d (total %d)" % [by, points, total])
