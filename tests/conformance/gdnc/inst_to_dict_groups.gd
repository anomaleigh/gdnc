# inst_to_dict() lists GDScript's member_indices: each class's own entries,
# base classes' first, group entries among them under their internal names
# with no value, and members whose names are not ASCII.
class Base:
	@export_group("Stats")
	@export var health := 10
	var größe := 2


class Derived extends Base:
	@export_category("Extra")
	@export var speed := 1.5
	var name_ := "d"


func test():
	var made := Derived.new()
	print(inst_to_dict(made))
	var copy = dict_to_inst(inst_to_dict(made))
	print(copy.health, " ", copy.größe, " ", copy.speed, " ", copy.name_)
