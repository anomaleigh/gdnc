# The functions that take any number of arguments, given none: str() reports it
# when the line runs, the others print an empty line. (The parser refuses max()
# and min().)
func text() -> String:
	print("before")
	return "a" + str()


func dropped() -> void:
	str()
	print("after")


func length() -> int:
	return str().length()


func given(values: Array) -> String:
	var join: Callable = str
	return join.callv(values)


func held(function: Callable, values: Array) -> Variant:
	return function.callv(values)


func called(function: Callable) -> Variant:
	return function.call(3)


func test():
	print()
	printt()
	prints()
	print_rich()
	printerr()
	printraw()
	print_verbose()
	push_error()
	push_warning()
	print(given([1, "b"]))
	print(text())
	dropped()
	print(length())
	print(given([]))
	print(held(str, []))
	print(held(max, []))
	print(held(min, [1]))
	print(held(max, [1, 4]))
	print(held(print, []))
	print(called(max))
	print(called(min))
