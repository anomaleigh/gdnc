# The game: compiled. Mods reach it through ModAPI.
class_name Game
extends Node

var gold := 10


func add_gold(amount: int) -> void:
	gold += amount
	print("gold ", gold)


func _ready() -> void:
	ModAPI.game = self
	ModAPI.load_mods()
	print("final gold ", gold)
	get_tree().quit()
