# A pure leaf may reuse an instance lookup. A helper that replaces the
# member must invalidate it, even though both helpers return an integer.
class Piece:
	var value := 3


var piece := Piece.new()


func double(value: int) -> int:
	return value * 2


func replace_piece() -> int:
	piece = Piece.new()
	piece.value = 7
	return 1


func test() -> void:
	print(piece.value + double(2) + piece.value)
	print(piece.value + replace_piece() + piece.value)
