# Constants holding classes, in classes nested three deep.
class Sword:
	var n := "sword"
	static func forge(): return "forged"
class Shield extends Sword:
	func _init(): n = "shield"
class Outer:
	class Mid:
		class Low:
			const L = [Sword]
			func go(): return L[0].new().n
		const M = [Low, Shield]
	const K = {"m": Mid, "l": Mid.Low}
func test():
	print(Outer.K.l.new().go(), Outer.Mid.M[0].new().go(), Outer.Mid.M[1].new().n)
