# Constants, variables and defaults holding classes, inside Arrays and
# Dictionaries too, in an inner class naming its siblings.
class Sword:
	var n := "sword"
	static func forge(): return "forged"
class Shield extends Sword:
	func _init(): n = "shield"
class InChain:
	const A = Sword
	const B = [A]
	const C = {"b": B}
	func go(): return C.b[0].new().n
class InInConst:
	const ALL = [Sword]
	func go(x): return [x in ALL, x in [Shield, Sword], ALL.has(x), ALL.find(x)]
class InLambda:
	func go():
		var f = func(c = Sword, l = [Shield]): return [c.new().n, l[0].new().n]
		return f.call()
	static func st(l := [Sword]): return l[0].forge()
class InMatch:
	const PAIR = [Sword, 1]
	func go(x):
		match x:
			Sword: return "S"
			PAIR: return "P"
			[Shield, var y]: return y
		return "-"
class InNested:
	const ALL = {"k": [Sword, {"d": Shield}]}
	func go(): return [ALL.k[0].new().n, ALL.k[1].d.new().n]
class InStatics:
	static var s = [Sword, Shield]
	static var d := {"k": Shield}
	var m = [Sword]
	func go(): return [s[1].new().n, d.k.new().n, m[0].forge()]
class InTyped:
	const T: Array[GDScript] = [Sword, Shield]
	const M: Dictionary[String, GDScript] = {"s": Sword}
	func go(): return [T[1].new().n, M.s.new().n, T.get_typed_builtin()]
const ALL = [Sword, {"s": Shield}]
const T: Dictionary[GDScript, int] = {Sword: 1}
class User:
	func go(): return [ALL[0].new().n, ALL[1].s.new().n, T[Sword]]
func test():
	print(InChain.new().go(), InChain.A.forge(), InChain.B[0].forge())
	print(InInConst.new().go(Sword), InInConst.new().go(Shield))
	print(InLambda.new().go(), InLambda.st())
	print(InMatch.new().go(Sword), InMatch.new().go([Sword, 1]), InMatch.new().go([Shield, 8]))
	print(InNested.new().go())
	print(InStatics.new().go())
	print(InTyped.new().go())
	print(User.new().go(), ALL[1].s.forge())
