# Iterating a value that cannot be iterated: a runtime error in debug
# builds; release builds skip the loop and the function goes on, as the
# release interpreter's OPCODE_ITERATE_BEGIN does.
func iterate(value) -> int:
	var count := 0
	for element in value:
		count += 1
	print("after the loop ", count)
	return count


func test():
	print(iterate(Color(1, 2, 3)))
	print(iterate([1, 2]))
	print("end")
