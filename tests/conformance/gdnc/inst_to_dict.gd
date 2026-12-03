# inst_to_dict() and dict_to_inst(): an instance as a dictionary of its
# script path, inner-class subpath and stored members (base members first),
# and back, without running _init(), getters or setters.
class Base:
	var base_value := 1

class Item extends Base:
	var name := "sword"
	var count := 3

	func _init():
		print("Item _init")

class Guarded:
	var health := 10:
		get:
			print("getter")
			return health * 2
		set(value):
			print("setter ", value)
			health = clampi(value, 0, 100)


func test():
	var item := Item.new()
	item.count = 5
	var data: Dictionary = inst_to_dict(item)
	print(data)
	var copy = dict_to_inst(data)
	print(copy.name, " ", copy.count, " ", copy.base_value, " ", copy is Item)
	print(inst_to_dict(null))

	var guarded := Guarded.new()
	guarded.health = 150
	var saved: Dictionary = inst_to_dict(guarded)
	print(saved)
	saved[&"health"] = 500
	var restored = dict_to_inst(saved)
	print(inst_to_dict(restored)[&"health"])

	print(dict_to_inst({}))
