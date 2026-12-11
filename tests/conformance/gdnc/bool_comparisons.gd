# Comparisons of two typed bools (OperatorEvaluatorLess... <bool, bool>:
# C++'s comparison, false before true), into a typed bool, an untyped
# variable and an expression, for every pair of operands.
func compare(a: bool, b: bool) -> Array:
	var less: bool = a < b
	var less_equal: bool = a <= b
	var greater: bool = a > b
	var greater_equal: bool = a >= b
	var equal: bool = a == b
	var not_equal: bool = a != b
	var any = a < b
	return [less, less_equal, greater, greater_equal, equal, not_equal, any, typeof(any), a >= b and not (a > b)]


func test():
	for a: bool in [false, true]:
		for b: bool in [false, true]:
			print(a, " ", b, " ", compare(a, b))
