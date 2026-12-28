extends RefCounted

const SELF = preload("res://gdnc/constant_signals_helper.notest.gd")


static func tell(value: int) -> void:
	Signal(SELF, "told").emit(value)
