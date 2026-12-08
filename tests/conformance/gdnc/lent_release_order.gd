# `holder.def.x` with the line's earlier temporary (here a Piece made and
# dropped on the same line) released into the temporary `def` is read into:
# the interpreter reads `def` first, then releases the earlier value, whose
# release can run script code (the Piece's predelete) that changes the
# member read. Compiled code lends `def` (ScriptEmitter::lends_member()), so
# it must not release the earlier value before the read either. The same
# for an Array's element.
class Def:
	var x := 3


class Holder:
	var def: Def


class Piece:
	var on_free: Callable

	func _notification(what):
		if what == NOTIFICATION_PREDELETE and on_free.is_valid():
			on_free.call()

	func count() -> int:
		return 1


func make_piece(on_free: Callable) -> Piece:
	var piece := Piece.new()
	piece.on_free = on_free
	return piece


func read_member(holder: Holder) -> int:
	var total := make_piece(func(): holder.def = null).count() + holder.def.x
	return total


func read_element(defs: Array[Def]) -> int:
	var total: int = make_piece(func(): defs.clear()).count() + defs[0].x
	return total


func test():
	var holder := Holder.new()
	holder.def = Def.new()
	print(read_member(holder))
	print(holder.def)
	var defs: Array[Def] = [Def.new()]
	print(read_element(defs))
	print(defs.size())
