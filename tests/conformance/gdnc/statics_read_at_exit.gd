# An object a static variable holds until the game quits reads static variables
# as it is freed: its own script's are being released, another's may be gone.
# GDScript reports them gone (their order at exit is arbitrary, it says); a
# compiled script reads empty ones. Neither may crash.
class_name StaticsReadAtExit


class Told:
	static var made := 0
	static var names: Array[String] = []
	var name := ""

	func _init(p_name: String) -> void:
		name = p_name
		made += 1

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			names.append(name + str(made, StaticsReadAtExit.table.size()))


static var first := Told.new("first")
static var table: Dictionary = { "x": Told.new("in dictionary") }
static var nested: Array = [[Told.new("nested")], first]


func test() -> void:
	print(first.name, table.x.name, nested.size(), Told.made)
