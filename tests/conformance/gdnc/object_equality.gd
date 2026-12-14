# `==` and `!=` between two objects compare the objects they hold
# (OperatorEvaluatorEqualObject: get_validated_object() of each), so that
# a freed object equals another freed one, and equals no live object.
# Typed and untyped operands, reference-counted and script objects, self.
class Piece extends Node:
	var worth := 3


func pairs(a, b) -> String:
	return "%s %s" % [a == b, a != b]


func test():
	var first := Node.new()
	var second := Node.new()
	var piece := Piece.new()
	var same: Node = first
	print("same ", pairs(first, same), " ", first == same, " ", first != same)
	print("different ", pairs(first, second), " ", first == second, " ", first != second)
	print("script ", pairs(piece, piece), " ", pairs(piece, first))

	var resource := Resource.new()
	var other := Resource.new()
	var held: Resource = resource
	print("counted ", pairs(resource, held), " ", pairs(resource, other), " ", resource == held, " ", resource != other)

	var holder := Node.new()
	holder.add_child(first)
	print("self ", first.get_parent() == holder, " ", first.get_parent() != holder, " ", holder.get_child(0) == second)

	var freed := Node.new()
	var freed_too := Node.new()
	var kept_freed: Node = freed
	freed.free()
	freed_too.free()
	print("freed ", pairs(freed, kept_freed), " ", pairs(freed, freed_too), " ", pairs(freed, second), " ", pairs(second, freed))
	print("freed typed ", freed == kept_freed, " ", freed == freed_too, " ", freed != freed_too, " ", freed == second, " ", second != freed)

	var total := 0
	for i in 5:
		if holder.get_child(0) == first:
			total += 1
		if piece != first:
			total += 10
	print("loop ", total)
	holder.free()
	second.free()
	piece.free()
