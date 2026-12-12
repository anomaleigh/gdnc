# A typed PackedStringArray variable given a temporary (a constructor's,
# a method's or an operator's result), moved into it: the values, copies
# made before each assignment left as they were, and assignments in a
# loop, where the temporary is reused.


func test():
	var names := PackedStringArray(["a", "b"])
	var kept := names
	names = PackedStringArray()
	print(names, " ", kept)
	names = PackedStringArray(kept)
	names.append("c")
	print(names, " ", kept)
	var before := names
	names = names + PackedStringArray(["d"])
	print(names, " ", before)
	names = names.slice(1)
	print(names, " ", before)
	var copies: Array[PackedStringArray] = []
	var row := PackedStringArray()
	for i in 4:
		row = row + PackedStringArray([str(i)])
		copies.append(row)
		row = PackedStringArray(row)
	print(copies, " ", row)
