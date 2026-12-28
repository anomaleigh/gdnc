# An object's variables are released in the order they are declared, those of
# its base class first (GDScriptInstance's `members`, a Vector), so what they
# held is freed in that order.
class Told:
	var name := ""

	func _init(p_name: String) -> void:
		name = p_name

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)


class Base:
	var a := Told.new("base typed")
	var b: Variant = Told.new("base untyped")
	var c: RefCounted = Told.new("base engine class")
	var number := 1
	var d := [Told.new("base array")]


class Middle extends Base:
	var text := "no objects"


class Derived extends Middle:
	var e = Told.new("derived untyped")
	var f := Told.new("derived typed")
	var g := { "key": Told.new("derived dictionary") }
	var h: Array[Told] = [Told.new("derived typed array")]
	var i := Told.new("derived bound").get_reference_count.bind(Told.new("derived argument"))
	var j := Told.new("derived last")


class Held extends Node:
	var first := Told.new("node first")
	var second: Told = null
	var third := Told.new("node third")


func test():
	var object := Derived.new()
	object = null
	print("---")
	var node := Held.new()
	node.second = Told.new("node second")
	node.free()
	print("---")
	var untyped: Variant = Base.new()
	untyped = 1
	print(untyped)
	# A script replaced: the instance goes, its owner stays.
	var owner := RefCounted.new()
	owner.set_script(Base)
	owner.set_script(null)
	print("---")
