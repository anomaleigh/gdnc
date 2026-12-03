# Untyped operators follow OPCODE_OPERATOR's record of each place's first
# operand types: invalid operands on the first run stop the function in both
# builds; operands whose types differ from the first run's take
# Variant::evaluate(), whose failures stop a debug build, while a release
# build goes on with its value; int division and modulo by zero at a place
# whose first run divided ints give, in a release build, the validated
# evaluator's result.
func add(a, b):
	var result = a + b
	print("added")
	return result


func remainder(a, b):
	var result = a % b
	print("remainder")
	return result


func added_first_invalid(a, b):
	var result = a + b
	print("not reached")
	return result


func test():
	print(add(1, 2))
	print(add("x", 1))
	print(add(2.5, 1))
	print(added_first_invalid("y", 2))
	print(added_first_invalid(3, 4))
	print(remainder(7, 3))
	print(remainder(7, 0))
	print(remainder(Vector2i(5, 7), 0))
	print(remainder(9, 0))
	print("end")
