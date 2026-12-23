# Constants read from a preloaded resource with a script: GDScript folds them
# as it compiles, so the resource's own code runs first (its initialisers,
# _init() and setters, and the static variables those read, of another
# script too), and the constant is what that code left. It is folded as the
# game loads the script, where the game runs (not where it was compiled), and
# stays when the resource changes. The resource's script is
# res://gdnc/constant_resource_code_data.notest.gd, which reads
# res://gdnc/constant_resource_code_registry.notest.gd.
const DATA := preload("res://gdnc/constant_resource_code_data.notest.tres")
const FROM_INIT = DATA.from_init
const FROM_DEFAULT = DATA.from_default
const FROM_SETTER = DATA.doubled
const IN_GAME = DATA.in_game
const FROM_GETTER = DATA.from_getter
const NESTED = [DATA.from_init + 1, {"where": DATA.from_getter}]
const TYPED: float = DATA.from_init


class Inner:
	const HELD = DATA.from_init * 2


func late() -> int:
	return DATA.from_init


func by_default(value := DATA.from_init) -> int:
	return value


func test():
	print(FROM_INIT, " ", FROM_DEFAULT, " ", FROM_SETTER)
	print(DATA.from_init, " ", DATA.from_default, " ", DATA.doubled, " ", DATA.label)
	print(IN_GAME, " ", FROM_GETTER, " ", NESTED, " ", TYPED, " ", DATA.in_game, " ", DATA.from_getter)
	# The constants stay as folded; the resource itself changes.
	var data: Resource = DATA
	data.from_init = 1
	data.label = "changed"
	print(FROM_INIT, " ", DATA.from_init, " ", data.from_init, " ", DATA.label, " ", data.label)
	print(late(), " ", by_default(), " ", Inner.HELD, " ", Inner.new().get("HELD"), " ", get("FROM_INIT"))
	match 42:
		DATA.from_init:
			print("matched")
	for i in DATA.from_init - 40:
		print("pass ", i)
