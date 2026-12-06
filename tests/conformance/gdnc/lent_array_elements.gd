# A member of an element of a typed Array read in place (`pieces[i].x`):
# instances of the class and a subclass, negative indexes, in a loop that
# skips some with `continue`, an element that is null and one past the
# end, which are reported.
class Piece:
	var value := 1
	var square := Vector2i(1, 2)


class King extends Piece:
	var crowned := true


func total(pieces: Array[Piece]) -> int:
	var sum := 0
	for i in pieces.size():
		if i == 1:
			continue
		sum += pieces[i].value
	return sum


func test():
	var pieces: Array[Piece] = [Piece.new(), King.new(), Piece.new()]
	pieces[1].value = 10
	print(total(pieces))
	print(pieces[-1].value, " ", pieces[-2].square)
	var refs := pieces[0].get_reference_count()
	var read := pieces[0].value + pieces[0].value
	print(read, " ", pieces[0].get_reference_count() == refs)
	var with_null: Array[Piece] = [Piece.new(), null]
	print(with_null[0].value)
	print(pieces[5].value)
	print("not reached")
