# Containers nested in a constant are read-only too.
const NESTED = [[1], {"a": [2]}]


func test():
	var copy = NESTED
	copy[0].append(3)
	print(NESTED)
	copy[1]["a"].append(4)
	print(NESTED)
