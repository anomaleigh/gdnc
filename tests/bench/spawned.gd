# The script of spawned.tscn, the scene bench.gd's game_spawn instantiates
# and frees and game_duplicate duplicates, as games spawn enemies and
# bullets.
class_name SpawnedNode
extends Node2D

@export var hp := 10
var speed := 2.5


func hit(amount: int) -> int:
	hp -= amount
	return hp


# Small arithmetic leaf for the cross-script counterpart of typed_calls.
static func combine(a: int, b: int) -> int:
	return a + b
