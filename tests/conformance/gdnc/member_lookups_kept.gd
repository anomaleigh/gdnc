# The lookup of a compiled object's storage (self_cache) is kept across
# source lines, into both branches of an `if` and past it where both
# branches kept it, and past a member read into an empty temporary. Any
# branch that runs code forgets it: here a branch frees or replaces the
# object, and the reads after the `if` must see that, as GDScript does.
class Unit extends Node:
	var health := 10
	var armour := 2
	var def: Def


class Def:
	var move_range := 3


func lines(unit: Unit) -> int:
	var a := unit.health
	var b := unit.armour
	var c := unit.health + unit.armour
	return a + b + c


func branches(unit: Unit, flag: bool) -> int:
	var total := unit.health
	if flag:
		total += unit.armour
	else:
		total -= unit.armour
	total += unit.health
	if total > 100:
		total = 0
	return total + unit.armour


func chained(unit: Unit) -> int:
	return unit.health + unit.def.move_range + unit.armour


func frees(unit: Unit, flag: bool) -> int:
	var total := unit.health
	if flag:
		unit.free()
	if is_instance_valid(unit):
		total += unit.health
	return total


func replaces(holder: Array, flag: bool) -> int:
	var unit: Unit = holder[0]
	var total := unit.health
	if flag:
		unit = holder[1]
	else:
		total += 1
	return total + unit.health


func test():
	var unit := Unit.new()
	unit.def = Def.new()
	print(lines(unit))
	print(branches(unit, true), " ", branches(unit, false))
	print(chained(unit))
	var other := Unit.new()
	other.health = 50
	print(replaces([unit, other], true), " ", replaces([unit, other], false))
	print(frees(unit, false))
	other.free()
	print(frees(unit, true))
	print("done")
