# Calls on values of a script type (Phase 6c): a method no subclass
# overrides is called directly, an overridden one by name. The direct call
# must behave like the call by name, including for a null object and for an
# object whose script was replaced after it was stored. (A freed object is
# left out: the 4.8 interpreter itself crashes calling a method on one
# through a typed variable.)
class Base:
	var tag := "base"

	func hit(amount: int) -> int:
		return amount + 1

	func describe() -> String:
		return "I am " + tag


class Child extends Base:
	func describe() -> String:
		return "child " + tag


class Other:
	func hit(amount: int) -> int:
		return amount * 100


func test() -> void:
	var base: Base = Base.new()
	var child: Base = Child.new()
	print(base.hit(1), " ", child.hit(2))
	print(base.describe(), " ", child.describe())
	var total := 0
	for i in 1000:
		total += child.hit(i)
	print(total)

	var swapped: Base = Base.new()
	swapped.set_script(Other)
	print(swapped.hit(3))

	var none: Base = null
	print(none.hit(3))
