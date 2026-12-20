# Check direct calls and the Callable wrapper of a small cross-script leaf.
const Leaf := preload("res://gdnc/integer_leaf.notest.gd")


func test() -> void:
	var leaf := Leaf.new()
	print(Leaf.combine(9223372036854775807, 1))
	print(leaf.score(4))
	leaf.bonus = 7
	print(leaf.score.call(5))
