# `e.def.x`: the Variant member `def` is lent to the read of `x` through a
# pointer, not copied into a temporary (ScriptEmitter::lends_member()), when
# nothing that could run code comes before the temporary is cleared. Objects
# are still freed where GDScript frees them, and a read that goes by name
# (a null, an object of another class) copies the value first.
class Def:
	var move_range := 3
	var label := ""

	func _init(p_label: String) -> void:
		label = p_label

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", label)


class OtherDef:
	var move_range := 7


class Unit:
	var def: Def
	var any_def
	var health := 10


func total(units: Array[Unit]) -> int:
	var sum := 0
	for unit in units:
		sum += unit.health + unit.def.move_range
	return sum


func replaced(unit: Unit) -> int:
	var before := unit.def.move_range * 2
	unit.def = Def.new("second")
	print("replaced")
	var after := unit.def.move_range + 1
	unit.def = null
	print("cleared")
	return before + after


func untyped_member(unit: Unit) -> int:
	return unit.any_def.move_range + 1


func through_null(unit: Unit) -> int:
	var result := unit.def.move_range + 1
	return result


func test():
	var units: Array[Unit] = []
	for i in 3:
		var unit := Unit.new()
		unit.def = Def.new("def %d" % i)
		unit.def.move_range = i
		units.append(unit)
	print(total(units))
	var unit := Unit.new()
	unit.def = Def.new("first")
	print(replaced(unit))
	unit.any_def = OtherDef.new()
	print(untyped_member(unit))
	unit.any_def = Def.new("untyped")
	print(untyped_member(unit))
	unit.any_def = null
	print(through_null(unit))
	print("done")
