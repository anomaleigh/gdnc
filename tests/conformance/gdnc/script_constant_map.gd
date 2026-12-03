# get_script_constant_map() as GDScript::get_constants() answers it: the
# script's own constants, enums and inner classes, not its base's.
class Base:
	const BASE_ONLY = 1
	enum Mode { OFF, ON }


class Derived extends Base:
	const OWN = 2
	enum Size { SMALL, LARGE }

	class Part:
		pass


func test():
	var base: Script = Base
	var derived: Script = Derived
	print(base.get_script_constant_map())
	var own := derived.get_script_constant_map()
	print(own.keys(), " ", own.OWN, " ", own.Size, " ", own.Part == Derived.Part)
