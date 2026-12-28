# A function that calls itself, and small ones with the same name that call
# nothing: only the first can run too deep.
extends Node


class Leaf:
	extends RefCounted
	var size := 3

	func total(depth: int) -> int:
		return size * 2 + depth


class Branch:
	extends RefCounted
	var leaf := Leaf.new()

	func total(depth: int) -> int:
		return leaf.total(depth) if depth == 0 else total(depth - 1) + 1


func test():
	print(Leaf.new().total(4))
	print(Branch.new().total(50))
	var sum := 0
	var leaf := Leaf.new()
	for i in 10:
		sum += leaf.total(i)
	print(sum)
