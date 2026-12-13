# Untyped float maths divided by a float, an int or (vectors and Color)
# the same type: vectors, Color, Quaternion, transforms and Basis as
# `a / b` on the engine's types (gdnc::evaluate_vector()), the transforms
# written into targets of other types too (nil, the same type, an int, the
# last reference to an object, the dividend itself).
# Fractions that round in single precision, an int too wide for a float,
# zero divisors and components (infinities and NaN, no error in either
# build), and a place whose types change between runs. Each place keeps the
# types of its first run, so each type and divisor has its own.
func vector2_by_float(a, b):
	return a / b

func vector2_by_int(a, b):
	return a / b

func vector2_by_same(a, b):
	return a / b

func vector3_by_float(a, b):
	return a / b

func vector3_by_int(a, b):
	return a / b

func vector3_by_same(a, b):
	return a / b

func vector4_by_float(a, b):
	return a / b

func vector4_by_int(a, b):
	return a / b

func vector4_by_same(a, b):
	return a / b

func color_by_float(a, b):
	return a / b

func color_by_int(a, b):
	return a / b

func color_by_same(a, b):
	return a / b

func quaternion_by_float(a, b):
	return a / b

func quaternion_by_int(a, b):
	return a / b

func transform2d_by_float(a, b):
	return a / b

func transform2d_by_int(a, b):
	return a / b

func basis_by_float(a, b):
	return a / b

func basis_by_int(a, b):
	return a / b

func transform3d_by_float(a, b):
	return a / b

func transform3d_by_int(a, b):
	return a / b

func changing(a, b):
	return a / b

class Noisy:
	var name := ""
	func _init(p_name):
		name = p_name
	func _notification(what):
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)

func into_targets(a):
	var r = null
	for i in 3:
		r = a / 2.0
		print(r)
	var w = 7
	w = a / w
	print(w)
	w = w / 2.0
	print(w)
	var o = Noisy.new("o")
	print("before")
	o = a / 4
	print("after ", o)
	var kept = Noisy.new("kept")
	var k = kept
	k = a / -0.5
	print(k, " ", kept.name)

func run(f, i, wide):
	print(vector2_by_float(Vector2(1, -7), f), vector2_by_float(Vector2(1, -7), 3.0), vector2_by_float(Vector2(1, -7), 0.0), vector2_by_float(Vector2(1, -7), -0.0))
	print(vector2_by_int(Vector2(1, -7), i), vector2_by_int(Vector2(1, -7), 3), vector2_by_int(Vector2(1, -7), wide), vector2_by_int(Vector2(1, -7), 0))
	print(vector2_by_same(Vector2(1, -7), Vector2(3, 0.1)), vector2_by_same(Vector2(1, -7), Vector2(0, -0.0)))
	print(vector3_by_float(Vector3(1, -7, 0.3), f), vector3_by_float(Vector3(1, -7, 0.3), 3.0), vector3_by_float(Vector3(1, -7, 0.3), 0.0), vector3_by_float(Vector3(1, -7, 0.3), -0.0))
	print(vector3_by_int(Vector3(1, -7, 0.3), i), vector3_by_int(Vector3(1, -7, 0.3), 3), vector3_by_int(Vector3(1, -7, 0.3), wide), vector3_by_int(Vector3(1, -7, 0.3), 0))
	print(vector3_by_same(Vector3(1, -7, 0.3), Vector3(3, 0.1, -9)), vector3_by_same(Vector3(1, -7, 0.3), Vector3(0, 7, -0.0)))
	print(vector4_by_float(Vector4(1, -7, 0.3, 5), f), vector4_by_float(Vector4(1, -7, 0.3, 5), 3.0), vector4_by_float(Vector4(1, -7, 0.3, 5), 0.0), vector4_by_float(Vector4(1, -7, 0.3, 5), -0.0))
	print(vector4_by_int(Vector4(1, -7, 0.3, 5), i), vector4_by_int(Vector4(1, -7, 0.3, 5), 3), vector4_by_int(Vector4(1, -7, 0.3, 5), wide), vector4_by_int(Vector4(1, -7, 0.3, 5), 0))
	print(vector4_by_same(Vector4(1, -7, 0.3, 5), Vector4(3, 0.1, -9, 7)), vector4_by_same(Vector4(1, -7, 0.3, 5), Vector4(0, 0, 3, -0.0)))
	print(color_by_float(Color(0.1, 0.7, 1, 0.3), f), color_by_float(Color(0.1, 0.7, 1, 0.3), 3.0), color_by_float(Color(0.1, 0.7, 1, 0.3), 0.0), color_by_float(Color(0.1, 0.7, 1, 0.3), -0.0))
	print(color_by_int(Color(0.1, 0.7, 1, 0.3), i), color_by_int(Color(0.1, 0.7, 1, 0.3), 3), color_by_int(Color(0.1, 0.7, 1, 0.3), wide), color_by_int(Color(0.1, 0.7, 1, 0.3), 0))
	print(color_by_same(Color(0.1, 0.7, 1, 0.3), Color(3, 0.1, -9, 7)), color_by_same(Color(0.1, 0.7, 1, 0.3), Color(0, 1, -0.0, 2)))
	print(quaternion_by_float(Quaternion(0.1, -0.7, 0.3, 0.6), f), quaternion_by_float(Quaternion(0.1, -0.7, 0.3, 0.6), 3.0), quaternion_by_float(Quaternion(0.1, -0.7, 0.3, 0.6), 0.0), quaternion_by_float(Quaternion(0.1, -0.7, 0.3, 0.6), -0.0))
	print(quaternion_by_int(Quaternion(0.1, -0.7, 0.3, 0.6), i), quaternion_by_int(Quaternion(0.1, -0.7, 0.3, 0.6), 3), quaternion_by_int(Quaternion(0.1, -0.7, 0.3, 0.6), wide), quaternion_by_int(Quaternion(0.1, -0.7, 0.3, 0.6), 0))
	print(transform2d_by_float(Transform2D(0.3, Vector2(2, -7)), f), transform2d_by_float(Transform2D(0.3, Vector2(2, -7)), 3.0), transform2d_by_float(Transform2D(0.3, Vector2(2, -7)), 0.0), transform2d_by_float(Transform2D(0.3, Vector2(2, -7)), -0.0))
	print(transform2d_by_int(Transform2D(0.3, Vector2(2, -7)), i), transform2d_by_int(Transform2D(0.3, Vector2(2, -7)), 3), transform2d_by_int(Transform2D(0.3, Vector2(2, -7)), wide), transform2d_by_int(Transform2D(0.3, Vector2(2, -7)), 0))
	print(basis_by_float(Basis(Vector3(1, 0.3, 0), 0.7), f), basis_by_float(Basis(Vector3(1, 0.3, 0), 0.7), 3.0), basis_by_float(Basis(Vector3(1, 0.3, 0), 0.7), 0.0), basis_by_float(Basis(Vector3(1, 0.3, 0), 0.7), -0.0))
	print(basis_by_int(Basis(Vector3(1, 0.3, 0), 0.7), i), basis_by_int(Basis(Vector3(1, 0.3, 0), 0.7), 3), basis_by_int(Basis(Vector3(1, 0.3, 0), 0.7), wide), basis_by_int(Basis(Vector3(1, 0.3, 0), 0.7), 0))
	print(transform3d_by_float(Transform3D(Basis(Vector3(0, 1, 0), 0.7), Vector3(1, -7, 0.3)), f), transform3d_by_float(Transform3D(Basis(Vector3(0, 1, 0), 0.7), Vector3(1, -7, 0.3)), 3.0), transform3d_by_float(Transform3D(Basis(Vector3(0, 1, 0), 0.7), Vector3(1, -7, 0.3)), 0.0), transform3d_by_float(Transform3D(Basis(Vector3(0, 1, 0), 0.7), Vector3(1, -7, 0.3)), -0.0))
	print(transform3d_by_int(Transform3D(Basis(Vector3(0, 1, 0), 0.7), Vector3(1, -7, 0.3)), i), transform3d_by_int(Transform3D(Basis(Vector3(0, 1, 0), 0.7), Vector3(1, -7, 0.3)), 3), transform3d_by_int(Transform3D(Basis(Vector3(0, 1, 0), 0.7), Vector3(1, -7, 0.3)), wide), transform3d_by_int(Transform3D(Basis(Vector3(0, 1, 0), 0.7), Vector3(1, -7, 0.3)), 0))

func test():
	# Twice: each place records its types on its first run.
	run(0.7, 3, 16777217)
	run(-2.5, -7, -9007199254740993)
	# A place first on float vectors, then on other types.
	into_targets(Transform2D(0.3, Vector2(2, -7)))
	into_targets(Basis(Vector3(1, 0.3, 0), 0.7))
	into_targets(Transform3D(Basis(Vector3(0, 1, 0), 0.7), Vector3(1, -7, 0.3)))
	print(changing(Vector2(7, 9), 2.0), changing(7, 2), changing(Vector2i(7, 9), 2), changing(Vector2(7, 9), 2), changing(7.5, 2), changing(Color(1, 1, 1), 2.0))
