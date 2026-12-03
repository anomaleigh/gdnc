# A default argument's code runs only when the argument is not passed.
func side() -> int:
	print("side")
	return 5


func f(a := side(), b = a) -> void:
	print(a, " ", b)


func test():
	f(1)
	f(2, 3)
	f()
