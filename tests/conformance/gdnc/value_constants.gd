# Constants of value types (Vector2.ZERO, Color(0.9, 0.8, 0.7),
# Transform3D.IDENTITY...) are compiled as C++ values where a value of their
# type is wanted, and stay Variant constants elsewhere: each must read the
# same, to the bit, in every context. Bytes are printed, as print() rounds.

const PI_ISH := Vector2(0.1, -0.0)
const ANGLED := Transform2D(0.5, Vector2(1, 2))
const WIDE := Vector2i(-2147483648, 2147483647)

var member := Vector3(0.3, 0.2, 0.1)


func show(value: Variant) -> void:
	print(type_string(typeof(value)), " ", var_to_bytes(value).hex_encode())


func vector2(value: Vector2) -> Vector2:
	return value


func untyped(value):
	return value


func test() -> void:
	# Into typed variables.
	var v2 := Vector2(0.1, -0.0)
	var v2i := WIDE
	var v3 := Vector3(1e-40, 3.4e38, -0.7)
	var v3i := Vector3i(1, -2, 3)
	var v4 := Vector4(0.1, 0.2, 0.3, 0.4)
	var v4i := Vector4i(-1, 0, 1, 2)
	var r2 := Rect2(0.5, 0.25, -1.5, 2.0)
	var r2i := Rect2i(1, 2, 3, 4)
	var plane := Plane(0.6, 0.8, 0.0, -2.5)
	var quat := Quaternion(0.1, 0.2, 0.3, 0.9)
	var colour := Color(0.9, 0.8, 0.7)
	var t2 := ANGLED
	var t3 := Transform3D(Basis(Vector3(0.8, 0.1, 0), Vector3(-0.1, 0.9, 0.2), Vector3(0, -0.2, 1.1)), Vector3(1, 2, 3))
	var basis := Basis(Vector3(1, 2, 3), Vector3(4, 5, 6), Vector3(7, 8, 9))
	var box := AABB(Vector3(-1, -2, -3), Vector3(4, 5, 6))
	var projection := Projection(Vector4(1, 2, 3, 4), Vector4(5, 6, 7, 8), Vector4(9, 10, 11, 12), Vector4(13, 14, 15, 16))
	for value in [v2, v2i, v3, v3i, v4, v4i, r2, r2i, plane, quat, colour, t2, t3, basis, box, projection]:
		show(value)
	show(Transform3D.IDENTITY)
	show(Basis.FLIP_X)
	show(Projection.ZERO)
	# Infinities are C++ values too; a NaN component stays a Variant constant.
	var odd := Vector2(INF, -INF)
	show(odd)
	show(Vector3(NAN, 0, 1))
	show(Vector3.INF)
	# In expressions and calls.
	var position := Vector2.ZERO
	for i in 100:
		position += Vector2.RIGHT * 0.1
		if position == Vector2(0.5, 0.0):
			show(position)
	show(position)
	show(vector2(PI_ISH))
	var flag := position.x > 0.0
	var chosen := Transform2D.FLIP_X if flag else Transform2D.IDENTITY
	var bounds := AABB(Vector3.ONE, Vector3.ONE) if not flag else AABB(Vector3(1, 2, 3), Vector3.INF)
	show(chosen)
	show(bounds)
	show(untyped(Color.CORNFLOWER_BLUE))
	show(Vector2(3, 4).length())
	show(Vector2i(-3, 4).abs())
	show(Vector2(1, 1).lerp(Vector2.DOWN, 0.25))
	show(Vector3.UP.cross(Vector3.RIGHT))
	var node := Node3D.new()
	node.position = Vector3(1, 2, 3)
	node.look_at(Vector3(4, 5, 7))
	show(node.transform)
	node.transform = Transform3D.IDENTITY
	show(node.transform)
	node.free()
	# Into untyped variables, arrays, members and back.
	var anything = Vector2i(5, 5)
	show(anything)
	anything = Rect2(1, 2, 3, 4)
	show(anything)
	var list := [Vector2.ONE, Color.RED, Basis.IDENTITY]
	show(list)
	var typed: Array[Vector2] = [Vector2.LEFT, Vector2(0.5, 0.25)]
	show(typed)
	show(member)
	member = Vector3.BACK
	show(member)
	show({Vector2i.ONE: Vector2i.ZERO})
