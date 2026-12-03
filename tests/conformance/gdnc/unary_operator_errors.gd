# Unary operators on values that have none, as OPCODE_OPERATOR reports them:
# "Invalid operands 'String' and 'Nil' in operator 'unary-'.", the function
# left with null.
func negated(value):
	return -value


func positive(value):
	return +value


func inverted(value):
	return ~value


func negation(value):
	return not value


func test():
	print(negated("a"), " ", negated(2))
	print(positive([1]), " ", positive(1.5))
	print(inverted(1.5), " ", inverted(4))
	print(negation(Callable()), " ", negation(0))
