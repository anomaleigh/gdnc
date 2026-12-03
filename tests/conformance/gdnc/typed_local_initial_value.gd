# A typed local declared without a value starts as its type's empty value,
# on every pass through its block.
func test():
	for i in 2:
		var text: String
		var numbers: Array[int]
		var lookup: Dictionary[String, int]
		var point: Vector2
		var node: Node
		print(typeof(text), " ", numbers.is_typed(), " ", lookup.is_typed(), " ", point, " ", node)
		text += "x"
		numbers.append(i)
		lookup["k"] = i
		point.x += 1.0
