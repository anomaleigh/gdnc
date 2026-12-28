# A default value of another type than its parameter's is converted to it when
# the argument is left out, as any assignment is.

var numbers := [3, 4]


func packed_ints(p: PackedInt32Array = [1, 2]) -> void:
	p.append(5)
	print(p, " ", type_string(typeof(p)), " ", p.size(), " ", 2 in p)


func packed_ints_empty(p: PackedInt32Array = []) -> void:
	for k in 3:
		if not k in p:
			p.append(2 - k)
	p.sort()
	print(p, " ", type_string(typeof(p)))


func packed_from_member(p: PackedInt64Array = numbers) -> void:
	p.append(5)
	print(p, " ", type_string(typeof(p)), " ", numbers)


func packed_strings(p: PackedStringArray = ["a", "b"]) -> void:
	print("-".join(p), " ", type_string(typeof(p)))


func packed_vectors(p: PackedVector2Array = [Vector2(1, 2)]) -> void:
	print(p, " ", p[0].x, " ", type_string(typeof(p)))


func to_array(p: Array = PackedInt32Array([1, 2])) -> void:
	p.append("x")
	print(p, " ", type_string(typeof(p)))


func name_of(p: StringName = "name") -> void:
	print(p, " ", type_string(typeof(p)), " ", p == &"name", " ", p.length())


func text(p: String = &"text") -> void:
	print(p + "!", " ", type_string(typeof(p)))


func path(p: NodePath = "a/b:c") -> void:
	print(p, " ", type_string(typeof(p)), " ", p.get_name_count())


func number(p: float = 1) -> void:
	print(p, " ", type_string(typeof(p)), " ", p / 2)


func whole(p: int = 2.0) -> void:
	print(p, " ", type_string(typeof(p)), " ", p / 4)


func vector(p: Vector2 = Vector2i(1, 3)) -> void:
	print(p, " ", type_string(typeof(p)), " ", p / 2)


func rect(p: Rect2 = Rect2i(1, 2, 3, 4)) -> void:
	print(p, " ", type_string(typeof(p)), " ", p.get_center())


func rotation(p: Quaternion = Basis.IDENTITY) -> void:
	print(p, " ", type_string(typeof(p)), " ", p.w)


func several(a: int, b: PackedInt32Array = [a], c: StringName = str("n", a), d: PackedByteArray = [b.size(), 7]) -> void:
	print(a, b, c, d, " ", type_string(typeof(b)), " ", type_string(typeof(c)), " ", type_string(typeof(d)))


static func shared(p: PackedFloat32Array = [1, 2.5]) -> float:
	return p[0] + p[1]


class Inner:
	var kept: PackedInt32Array

	func _init(p: PackedInt32Array = [8, 9]) -> void:
		kept = p


func test() -> void:
	packed_ints()
	packed_ints([7])
	packed_ints()
	packed_ints_empty()
	packed_from_member()
	packed_strings()
	packed_vectors()
	to_array()
	name_of()
	text()
	path()
	number()
	whole()
	vector()
	rect()
	rotation()
	several(1)
	several(2, [4, 5])
	several(3, [4, 5], &"c")
	print(shared())
	print(Inner.new().kept)
	var untyped: Variant = self
	untyped.packed_ints()
	untyped.name_of()
	call(&"packed_strings")
	packed_ints.call()
	var lambda := func(p: PackedInt32Array = [6]) -> int: return p[0] + p.size()
	print(lambda.call())
