# Constants Godot folds through a check that only debug builds make: a
# rotation about an axis that is not normalized, a quaternion that is not
# normalized. Debug builds print an error when the script loads and refuse
# the value (an identity); release builds compute it. Compiled code must do
# the same in each.
const TILTED := Basis(Vector3(1, 1, 0), 0.5)
const TURNED := Quaternion(Vector3(0, 2, 0), 0.5)
const MOVED := Quaternion(1, 2, 3, 4) * Vector3(1, 0, 0)
const BLENDED = lerp(Quaternion(1, 2, 3, 4), Quaternion(0, 0, 0, 1), 0.5)
const PLACED := Transform3D(Basis(Vector3(0, 0, 3), 0.25), Vector3(1, 2, 3))
const PICKED := Basis(Vector3(1, 1, 0), 0.5).x.y


func test() -> void:
	# TURNED and BLENDED are the same refused value in a debug build, which
	# shares one constant between them; a release build keeps both.
	for value: Variant in [TILTED, TURNED, MOVED, BLENDED, PLACED, PICKED]:
		print(var_to_bytes(value).hex_encode())
	# Plain values equal to a refused one, after it.
	print(var_to_bytes(Quaternion()).hex_encode(), " ", var_to_bytes(TURNED).hex_encode())
	const LOCAL := Basis(Vector3(2, 0, 0), 1.0)
	print(var_to_bytes(LOCAL).hex_encode(), " ", var_to_bytes(Basis()).hex_encode(), " ", var_to_bytes(LOCAL).hex_encode())
	plain_first()
	in_statements()


# Plain values equal to a refused one, before it.
func plain_first() -> void:
	print(var_to_bytes(0.0).hex_encode(), " ", var_to_bytes(PICKED).hex_encode())
	print(var_to_bytes(Basis()).hex_encode(), " ", var_to_bytes(TILTED).hex_encode(), " ", var_to_bytes(Basis()).hex_encode())


# A refused value and a plain value equal to it, in statements that read
# constants more than once: a variable, `match`, `for`.
func in_statements() -> void:
	var turned := TURNED
	print(var_to_bytes(turned.dot(Quaternion())).hex_encode())
	match TURNED:
		Quaternion():
			print("identity")
		_:
			print("turned")
	for value: Variant in [Quaternion(), TURNED]:
		print(value == TURNED)
	for i in range(PICKED, 1.0):
		print(i)
