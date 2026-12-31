# A constant Array of classes used through a class that inherits it.
class Sword:
	var n := "sword"
	static func forge(): return "forged"
class Shield extends Sword:
	func _init(): n = "shield"
class Base:
	const ALL = [Shield]
	func go(l = ALL): return l[0].new().n
class Child extends Base:
	func twice(): return [go(), ALL[0].forge(), super.go([Sword])]
func test():
	print(Child.new().twice(), Child.ALL[0].new().n)
