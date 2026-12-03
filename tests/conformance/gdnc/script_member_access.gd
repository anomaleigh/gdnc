# Member variables of values of a script type (`e.square` with `var e:
# Piece`): read and set in the instance's storage when the object is an
# instance of the script or a subclass, by name otherwise. Both ways must
# behave like the interpreter's GET_NAMED/SET_NAMED: conversions on set,
# setters and getters, a replaced script, containers shared by reference,
# and a null object.
class Piece:
	var square := Vector2i(1, 2)
	var health := 10
	var worth := 1.5
	var note = "untyped"
	var tags: Array[String] = ["a"]
	var guarded := 0:
		set(value):
			guarded = value * 2
		get:
			return guarded + 1


class Knight extends Piece:
	var reach := 3


# Same member types as Piece: a typed temporary is native in compiled code,
# so a replacement script whose members have other types is not tested here.
class Other:
	var health := 99
	var square := Vector2i(7, 8)


func total(pieces: Array[Piece]) -> int:
	var sum := 0
	for p: Piece in pieces:
		sum += p.health + p.square.x + p.square.y
	return sum


func test() -> void:
	var piece: Piece = Piece.new()
	var knight: Piece = Knight.new()
	print(piece.square, " ", piece.health, " ", piece.worth, " ", piece.note)
	print(knight.square, " ", knight.health, " ", (knight as Knight).reach)

	# Sets: exact types directly, conversions by name.
	piece.health = 42
	piece.worth = 2.25
	piece.square = Vector2i(5, 6)
	piece.note = 7
	print(piece.health, " ", piece.worth, " ", piece.square, " ", piece.note)
	var as_float: Variant = 3.9
	piece.health = as_float
	var as_int := 4
	piece.worth = as_int
	print(piece.health, " ", piece.worth, " ", typeof(piece.worth))

	# Setters and getters still run.
	piece.guarded = 5
	print(piece.guarded)

	# Containers are shared, as by name.
	var tags := piece.tags
	tags.append("b")
	print(piece.tags)

	# A loop over many instances.
	var pieces: Array[Piece] = []
	for i in 100:
		var p: Piece = Knight.new() if i % 2 else Piece.new()
		p.health = i
		pieces.append(p)
	print(total(pieces))

	# An object whose script was replaced after it was stored.
	var swapped: Piece = Piece.new()
	swapped.set_script(Other)
	print(swapped.square, " ", swapped.health)
	swapped.health = 100
	print(swapped.health)

	var none: Piece = null
	print(none.health)
