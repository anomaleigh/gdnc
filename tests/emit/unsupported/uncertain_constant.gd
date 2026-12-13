# Two constants equal here that may differ on the device, read by one
# statement in an order GDNC cannot be certain of (a compound assignment to
# a key reads the key before the value parsed ahead of it): emit must refuse
# rather than guess.
extends Node

const TURNED := Quaternion(Vector3(0, 2, 0), 0.5)


func _ready() -> void:
	var turns := {Quaternion(): Quaternion()}
	turns[Quaternion()] *= TURNED
	print(turns)
