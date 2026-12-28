# Code that works out a default value runs at the line of the function it
# belongs to: in get_stack(), and in the backtrace of an engine error.

func stack(what: String) -> String:
	for level in get_stack():
		print(what, " ", level.function, ":", level.line)
	return what


func one(first: String = stack("one")) -> void:
	print(first)


func two(
	first: String = stack("first"),
	second: String = stack("second")
) -> void:
	print(first, second)


func repeated(value: String = "a".repeat(-1)) -> void:
	print(value)


static func fixed(where: Array = get_stack()) -> void:
	print(where[0].function, ":", where[0].line)


func test() -> void:
	one()
	two()
	two("given")
	repeated()
	fixed()
	var lambda := func(value: String = stack("lambda")) -> void:
		print(value)
	lambda.call()
