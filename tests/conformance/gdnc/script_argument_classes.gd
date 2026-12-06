# A script-typed parameter checked inline by the argument's class before the
# full check (gdnc::is_class_in()): an instance of the class or a subclass
# passes, read from a kept lookup when the caller has one; null still passes
# and an object of another script still gets the full check and its error
# (a runtime error ends the test, so it comes last).
class Unit:
	var health := 10

	func strength() -> int:
		return health


class Knight extends Unit:
	func strength() -> int:
		return health * 2


class Rock:
	var health := 1


func power(unit: Unit) -> int:
	return -1 if unit == null else unit.strength()


func kept(unit: Unit) -> int:
	var before := unit.health
	return before + power(unit)


func test():
	print(power(Unit.new()), " ", power(Knight.new()), " ", power(null))
	print(kept(Knight.new()))
	var units: Array = [Unit.new(), Knight.new()]
	for value in units:
		print(power(value))
	var untyped = Rock.new()
	print(power(untyped))
	print("not reached")
