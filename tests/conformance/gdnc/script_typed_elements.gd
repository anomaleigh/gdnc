# A member inherited from a base class and typed with a project script
# (`Dictionary[Helper, String]`): this subclass's property table
# repeats the base's type checks, which refer to that script's class, so its
# header must be included though this script never names it.
extends "res://gdnc/element_type_base.notest.gd"


func test() -> void:
	# Through the member's setter, which checks the element types.
	set("by_helper", by_helper)
	print(by_helper.size(), " ", by_helper.is_typed())
