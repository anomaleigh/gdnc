# Two constants equal here that may differ on the device, read by one call
# in an order GDNC cannot be certain of (a method call's base is parsed
# after its arguments): emit must refuse rather than guess.
extends Node

const TURNED := Quaternion(Vector3(0, 2, 0), 0.5)


func _ready() -> void:
	var other := Quaternion(1, 0, 0, 0)
	print(TURNED.slerp(Quaternion(), other.x))
