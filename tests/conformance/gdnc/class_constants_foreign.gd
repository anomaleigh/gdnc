# Constants holding another file's inner classes.
# Helper: script_questions_other.notest.gd.
const Other = preload("res://gdnc/script_questions_other.notest.gd")
class Sword:
	var n := "sword"
	static func forge(): return "forged"
class Shield extends Sword:
	func _init(): n = "shield"
class Items:
	const O = [Other.Deep, {"x": Other.Deep.Deeper}, Other]
	const Q = {Other.Kid: "kid"}
	const P = [preload("res://gdnc/script_questions_other.notest.gd").Kid]
	func go(): return [O[0].new().v, O[1].x.hit(), O[2].make(), P[0].make(4), Q[Other.Kid]]
func test():
	print(Items.new().go())
