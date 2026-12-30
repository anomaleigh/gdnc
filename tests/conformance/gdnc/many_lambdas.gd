# More lambdas in one script than the compiler's graph of calls holds at first:
# rc7 wrote to freed memory when the graph grew, and could crash.
extends RefCounted


func test():
	var lambdas: Array[Callable] = [
		func(): return 0, func(): return 1, func(): return 2, func(): return 3, func(): return 4, func(): return 5,
		func(): return 6, func(): return 7, func(): return 8, func(): return 9, func(): return 10, func(): return 11,
		func(): return 12, func(): return 13, func(): return 14, func(): return 15, func(): return 16, func(): return 17,
		func(): return 18, func(): return 19, func(): return 20, func(): return 21, func(): return 22, func(): return 23,
		func(): return 24, func(): return 25, func(): return 26, func(): return 27, func(): return 28, func(): return 29,
		func(): return 30, func(): return 31, func(): return 32, func(): return 33, func(): return 34, func(): return 35,
		func(): return 36, func(): return 37, func(): return 38, func(): return 39, func(): return 40, func(): return 41,
		func(): return 42, func(): return 43, func(): return 44, func(): return 45, func(): return 46, func(): return 47,
		func(): return 48, func(): return 49, func(): return 50, func(): return 51, func(): return 52, func(): return 53,
		func(): return 54, func(): return 55, func(): return 56, func(): return 57, func(): return 58, func(): return 59,
		func(): return 60, func(): return 61, func(): return 62, func(): return 63, func(): return 64, func(): return 65,
		func(): return 66, func(): return 67, func(): return 68, func(): return 69, func(): return 70, func(): return 71,
		func(): return 72, func(): return 73, func(): return 74, func(): return 75, func(): return 76, func(): return 77,
		func(): return 78, func(): return 79, func(): return 80, func(): return 81, func(): return 82, func(): return 83,
		func(): return 84, func(): return 85, func(): return 86, func(): return 87, func(): return 88, func(): return 89,
		func(): return 90, func(): return 91, func(): return 92, func(): return 93, func(): return 94, func(): return 95,
		func(): return 96, func(): return 97, func(): return 98, func(): return 99, func(): return 100, func(): return 101,
		func(): return 102, func(): return 103, func(): return 104, func(): return 105, func(): return 106, func(): return 107,
		func(): return 108, func(): return 109, func(): return 110, func(): return 111, func(): return 112, func(): return 113,
		func(): return 114, func(): return 115, func(): return 116, func(): return 117, func(): return 118, func(): return 119,
		func(): return 120, func(): return 121, func(): return 122, func(): return 123, func(): return 124, func(): return 125,
		func(): return 126, func(): return 127, func(): return 128, func(): return 129, func(): return 130, func(): return 131,
		func(): return 132, func(): return 133, func(): return 134, func(): return 135, func(): return 136, func(): return 137,
		func(): return 138, func(): return 139, func(): return 140, func(): return 141, func(): return 142, func(): return 143,
		func(): return 144, func(): return 145, func(): return 146, func(): return 147, func(): return 148, func(): return 149,
	]
	var sum := 0
	for lambda in lambdas:
		sum += lambda.call()
	print(lambdas.size(), " ", sum)
