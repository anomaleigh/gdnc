# Direct calls between compiled functions through their native entry points
# (has_native_entry() in compiler/modules/gdnc/gdnc_emitter.cpp): math
# types, Strings, containers and objects as arguments and results, default
# arguments, and the cases that keep the checked call: an argument of
# another type, and an object that was freed (the same error as the
# interpreter's). An object typed as the parameter's engine class or a
# subclass is only checked for being freed; one typed as a base class is
# checked for its class.
class Piece:
	var id := 0
	var square := Vector2i.ZERO


var kept := "member"
var kept_items: Array[int] = [1, 2]


func step(from: Vector2i, to: Vector2i) -> Vector2i:
	return from + (to - from).sign()


func moved(t: Transform3D, by: Vector3) -> Transform3D:
	return t.translated(by)


func tinted(c: Color) -> Color:
	return c.darkened(0.5)


func shout(text: String) -> String:
	text += "!"
	return text


func grow(values: PackedInt32Array, items: Array[int]) -> int:
	values.append(9)
	items.append(9)
	return values.size()


func first(pieces: Array[Piece]) -> Piece:
	return pieces[0] if not pieces.is_empty() else null


func square_of(p: Piece) -> Vector2i:
	return p.square if p != null else Vector2i(-1, -1)


func node_name(node: Node) -> String:
	return "null" if node == null else str(node.name)


func control_name(control: Control) -> String:
	return "null" if control == null else str(control.name)


# A call whose argument the callee's type refuses: the error ends the
# caller, so each is made in a function of its own.
func print_control_name(p_node: Node) -> void:
	print(control_name(p_node))
	print("not reached")


# Untyped: a freed object must reach node_name()'s check, not this one's.
func print_node_name(p_node) -> void:
	print(node_name(p_node))
	print("not reached")


func echo(value):
	return value


func with_defaults(a: int, b := Vector2(1, 2), c: String = "c", d = [a]) -> String:
	return "%d %s %s %s" % [a, b, c, d]


func half(x: float) -> float:
	return x / 2.0


func member_text() -> String:
	return kept


func member_items() -> Array[int]:
	return kept_items


func same_twice(a: String, b: String) -> String:
	a += "a"
	return a + b


func test() -> void:
	print(step(Vector2i(0, 0), Vector2i(5, -3)), " ", step(Vector2i.ONE, Vector2i(1, 1)))
	print(moved(Transform3D.IDENTITY, Vector3(1, 2, 3)).origin, " ", tinted(Color(0.5, 1, 0)))
	var text := "hey"
	print(shout(text), " ", text, " ", shout("literal"))
	var values := PackedInt32Array([1, 2])
	var items: Array[int] = [3]
	print(grow(values, items), " ", values, " ", items)

	var pieces: Array[Piece] = []
	print(first(pieces), " ", square_of(null))
	var p := Piece.new()
	p.square = Vector2i(4, 5)
	pieces.append(p)
	print(first(pieces).square, " ", square_of(first(pieces)))

	var node := Node.new()
	node.name = "N"
	print(node_name(node), " ", node_name(null))
	print(echo(Vector2i(5, 6)), " ", echo(Rect2(1, 2, 3, 4)), " ", echo(Vector2.UP), " ", echo(null), " ", echo(3), " ", echo("s"))

	print(with_defaults(1))
	print(with_defaults(2, Vector2.ZERO))
	print(with_defaults(3, Vector2.ONE, "x"))
	print(with_defaults(4, Vector2.ONE, "y", null))
	print(half(3), " ", half(3.0))

	# Results that are members are copies: the member keeps its value.
	print(member_text(), member_text(), " ", member_items(), " ", kept)
	member_items().append(3)
	print(kept_items)
	var t := "t"
	print(same_twice(t, t), " ", t)

	# An argument of another type takes the checked call, which converts it.
	var name := &"name"
	print(shout(name))

	var sprite := Node2D.new()
	sprite.name = "S"
	var no_sprite: Node2D = null
	print(node_name(sprite), " ", node_name(no_sprite))
	var as_node: Node = Control.new()
	as_node.name = "C"
	print(control_name(as_node))
	as_node.free()
	as_node = Node.new()
	print_control_name(as_node)
	as_node.free()

	# A freed object: the same error as interpreted.
	node.free()
	print_node_name(node)
	sprite.free()
	print_node_name(sprite)
