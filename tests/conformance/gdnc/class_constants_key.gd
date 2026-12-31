# Constants of an inner class holding its siblings, as elements, values and keys.
class Sword:
	var n := "sword"
	static func forge(): return "forged"
class Shield extends Sword:
	func _init(): n = "shield"
class Items:
	const COST = {Sword: 3, Shield: 5}
	func go(c): return COST[c]
class Listed:
	const ALL = [Sword, Shield]
	static func names(): return ALL.map(func(c): return c.new().n)
class Named:
	const BY_NAME = {"sword": Sword}
	func make(k): return BY_NAME[k].new().n
func test():
	print(Listed.names(), Named.new().make("sword"))
	print(Items.new().go(Sword), Items.new().go(Shield))
