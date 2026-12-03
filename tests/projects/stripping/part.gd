# Instanced from binary scenes (part.scn, part_compressed.scn), whose signal
# connections are the only places that name the handlers below.
extends Node

signal poked


func _ready() -> void:
	poked.emit()


func _on_poked_plain() -> void:
	print("binary scene connected")


func _on_poked_compressed() -> void:
	print("compressed binary scene connected")
