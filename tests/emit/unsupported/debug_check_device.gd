# A rotation the engine's debug builds refuse (its axis is not normalized)
# about an axis whose value depends on the machine (sin()): debug and
# release builds differ, and the release value cannot be computed from the
# debug one, so emit must refuse it.
extends Node

const TILTED := Basis(Vector3(sin(1.0), 1, 0), 0.5)


func _ready() -> void:
	print(TILTED)
