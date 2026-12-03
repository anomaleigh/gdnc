# A script whose static state script_reload.gd reloads, with an error
# Godot prints while it compiles the script (a folded posmod() by zero),
# printed again at each reload.
static var count := 1


static func _static_init() -> void:
	print("static init, count ", count)


static func folded() -> int:
	return posmod(5, 0)


class Inner:
	static var names: Array[String] = ["first"]
