# a * b + c rounds after the multiply, as the interpreter does: a fused
# multiply-add would print 5.55111512312578e-17 instead of 0.0.
func test():
	var a := 0.1
	var b := 10.0
	var c := -1.0
	print(a * b + c)
	var total := 0.0
	for i in 10:
		total = total * 0.1 + a * b
	print(total)
