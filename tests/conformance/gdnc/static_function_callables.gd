# `Callable(Script, &"function")` for a static function of a compiled
# script works where the engine calls it (sort_custom(), signals), as the
# interpreter's GDScript::callp() answers it, and is the same Callable as
# `Script.function` (gdnc::construct_call() in bridge/src/gdnc_runtime_types.cpp).
signal pinged(value: int)


class Inner:
	static func compare(a: int, b: int) -> bool:
		return a > b

	static func report(value: int) -> void:
		print("reported ", value)


class Derived extends Inner:
	pass


func test() -> void:
	var numbers: Array[int] = [3, 1, 2]
	numbers.sort_custom(Callable(Inner, &"compare"))
	print(numbers)
	numbers.sort_custom(Callable(Derived, "compare"))
	print(numbers)
	var by_name := Callable(Inner, &"compare")
	print(by_name.call(1, 2), " ", by_name.get_method(), " ", by_name == Inner.compare, " ", by_name.is_valid())
	pinged.connect(Callable(Inner, &"report"))
	pinged.emit(5)
	print([5, 9, 7].map(func(x): return x).filter(Callable(Inner, &"compare").bind(6)))
	var missing := Callable(Inner, &"nothing")
	print(missing.is_valid(), " ", missing.get_method())
