# Object, script and typed-container members of a script-typed value set
# from outside: an engine object of the member's class or a subclass, an
# instance of the member's script or a subclass, null, and a typed array or
# dictionary of the member's own type are stored; a freed object is
# reported, as by the interpreter's set by name.
class Piece:
	var id := 0


class King extends Piece:
	pass


class Holder:
	var node: Node
	var item: Node2D
	var piece: Piece
	var pieces: Array[Piece] = []
	var counts: Dictionary[String, int] = {}


func test():
	var holder := Holder.new()
	var node := Node.new()
	var sprite := Sprite2D.new()
	var plain = Node2D.new()
	holder.node = node
	holder.item = sprite
	print(holder.node == node, " ", holder.item == sprite)
	holder.node = sprite
	holder.item = plain
	print(holder.node == sprite, " ", holder.item == plain)
	holder.node = null
	print(holder.node)
	var king := King.new()
	king.id = 7
	holder.piece = king
	print(holder.piece.id)
	var piece := Piece.new()
	piece.id = 3
	holder.piece = piece
	print(holder.piece.id)
	holder.piece = null
	print(holder.piece)
	var list: Array[Piece] = [piece, king]
	holder.pieces = list
	list.append(Piece.new())
	print(holder.pieces.size(), " ", holder.pieces[1].id)
	var counts: Dictionary[String, int] = {"a": 1}
	holder.counts = counts
	print(holder.counts)
	sprite.free()
	plain.free()
	node.free()
	var gone := Node.new()
	gone.free()
	holder.node = gone
	print("not reached")
