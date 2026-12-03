# Script inheritance (Phase 4b): inherited members and methods, an override
# reached from base code, super calls, constructors at every level, `is`/`as`
# across the chain, base-typed parameters, base statics through the derived
# name, a base signal, notifications at every level, inner classes extending
# each other and a three-level chain.
extends InheritanceBase

var armor := 2


func _init():
	super(20)
	log_lines.append("derived _init")


func describe() -> int:
	return hp + armor + super.describe()


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE:
		print("derived predelete")


class Animal:
	var legs := 4

	func speak() -> String:
		return "..."

	func intro() -> String:
		return "I say " + speak()


class Bird extends Animal:
	func _init():
		legs = 2

	func speak() -> String:
		return "tweet"


class Parrot extends Bird:
	func speak() -> String:
		return super.speak() + " hello"


func check(base: InheritanceBase) -> String:
	return base.kind() + " " + str(base.describe())


func on_hurt(amount: int) -> void:
	print("hurt ", amount)


func test():
	print(log_lines)
	hurt.connect(on_hurt)
	print(damage(3))
	print(describe(), " ", kind(), " ", armor, " ", hp)
	var me = self
	print(me is InheritanceBase, " ", (me as InheritanceBase) != null, " ", check(self))
	print(InheritanceBase.created)
	var base := InheritanceBase.new(5)
	print(base is InheritanceBase, " ", check(base), " ", InheritanceBase.created)
	var animals: Array[Animal] = [Animal.new(), Bird.new(), Parrot.new()]
	for animal in animals:
		print(animal.legs, " ", animal.intro(), " ", animal is Bird)
	var parrot = Parrot.new()
	print(parrot is Animal, " ", parrot is Bird, " ", parrot as Bird != null)
